#include "newcoze.h"

#include <ctype.h>
#include <curl/curl.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"

#if defined(_MSC_VER)
#define NEWCOZE_THREAD_LOCAL __declspec(thread)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define NEWCOZE_THREAD_LOCAL _Thread_local
#else
#define NEWCOZE_THREAD_LOCAL __thread
#endif

static NEWCOZE_THREAD_LOCAL char g_last_error[1024];

const char *newcoze_last_error(void) {
    return g_last_error;
}

static void set_last_error(const char *msg) {
    if (!msg || msg == g_last_error) {
        if (!msg) g_last_error[0] = '\0';
        return;
    }
    char tmp[sizeof(g_last_error)];
    snprintf(tmp, sizeof(tmp), "%s", msg);
    memcpy(g_last_error, tmp, strlen(tmp) + 1);
}

static char *newcoze_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n + 1);
    return copy;
}

static void replace_str(const char **slot, const char *value) {
    char *copy = newcoze_strdup(value ? value : "");
    free((void *)*slot);
    *slot = copy;
}

static void set_hdr_code_msg(newcoze_response_t *hdr, int code, const char *msg) {
    if (!hdr) return;
    hdr->code = code;
    replace_str(&hdr->msg, msg ? msg : "");
}

static char *newcoze_url_encode(const char *s) {
    if (!s) return NULL;
    static const char hex[] = "0123456789ABCDEF";
    size_t len = strlen(s);
    char *out = (char *)malloc(len * 3 + 1);
    if (!out) return NULL;
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[j++] = (char)c;
        } else {
            out[j++] = '%';
            out[j++] = hex[(c >> 4) & 0x0F];
            out[j++] = hex[c & 0x0F];
        }
    }
    out[j] = '\0';
    return out;
}

static char *build_url(const char *api_base, const char *path) {
    /* The SDK does not embed any endpoint: the caller has to set api_base. */
    if (!api_base || api_base[0] == '\0' || !path) return NULL;
    const char *base = api_base;
    size_t base_len = strlen(base);
    while (base_len > 0 && base[base_len - 1] == '/') {
        base_len--;
    }
    size_t path_len = path ? strlen(path) : 0;
    char *url = (char *)malloc(base_len + path_len + 1);
    if (!url) return NULL;
    memcpy(url, base, base_len);
    if (path_len > 0) {
        memcpy(url + base_len, path, path_len);
    }
    url[base_len + path_len] = '\0';
    return url;
}

void newcoze_free_response_header(newcoze_response_t *resp) {
    if (!resp) return;
    free((void *)resp->logid);
    resp->logid = NULL;
    free((void *)resp->msg);
    resp->msg = NULL;
    resp->code = 0;
}

void newcoze_free_json_response(newcoze_json_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->raw_data_json);
    newcoze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

void newcoze_free_workflows_runs_create_response(newcoze_workflows_runs_create_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->data);
    free((void *)resp->execute_id);
    free((void *)resp->debug_url);
    free((void *)resp->interrupt_data.event_id);
    free((void *)resp->interrupt_data.data);
    newcoze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

void newcoze_free_workflows_chat_clear_response(newcoze_workflows_chat_clear_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->id);
    free((void *)resp->conversation_id);
    free((void *)resp->workflow_id);
    newcoze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

static void sync_json_code_msg(newcoze_json_response_t *resp) {
    if (!resp) return;
    resp->response.code = resp->code;
    replace_str(&resp->response.msg, resp->msg ? resp->msg : "");
}

static newcoze_error_t fail_json_resp(newcoze_json_response_t *resp, newcoze_error_t err, int code, const char *msg) {
    set_last_error(msg);
    if (resp) {
        resp->code = code;
        replace_str(&resp->msg, msg ? msg : "");
        sync_json_code_msg(resp);
    }
    return err;
}

static newcoze_error_t fail_run_resp(newcoze_workflows_runs_create_response_t *resp, newcoze_error_t err, int code, const char *msg) {
    set_last_error(msg);
    if (resp) {
        resp->code = code;
        replace_str(&resp->msg, msg ? msg : "");
        set_hdr_code_msg(&resp->response, code, msg);
    }
    return err;
}

static newcoze_error_t fail_clear_resp(newcoze_workflows_chat_clear_response_t *resp, newcoze_error_t err, int code, const char *msg) {
    set_last_error(msg);
    if (resp) {
        resp->code = code;
        replace_str(&resp->msg, msg ? msg : "");
        set_hdr_code_msg(&resp->response, code, msg);
    }
    return err;
}

static newcoze_error_t fail_stream_resp(newcoze_response_t *resp, newcoze_error_t err, int code, const char *msg) {
    set_last_error(msg);
    if (resp) {
        set_hdr_code_msg(resp, code, msg);
    }
    return err;
}

static int is_http_success(long http_status) {
    return http_status >= 200 && http_status < 300;
}

static newcoze_error_t check_base_auth(const char *api_base, const char *api_token, const char **out_msg) {
    if (out_msg) *out_msg = "";
    if (!api_base || api_base[0] == '\0') {
        const char *m = "api_base must not be NULL or empty";
        set_last_error(m);
        if (out_msg) *out_msg = m;
        return NEWCOZE_ERROR_INVALID_PARAM;
    }
    if (!api_token || api_token[0] == '\0') {
        const char *m = "api_token must not be NULL or empty";
        set_last_error(m);
        if (out_msg) *out_msg = m;
        return NEWCOZE_ERROR_INVALID_PARAM;
    }
    set_last_error("");
    return NEWCOZE_OK;
}

struct memory_buf {
    char *data;
    size_t size;
    long http_status;
    int oom;
};

static size_t write_memory_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct memory_buf *mem = (struct memory_buf *)userp;
    char *ptr = (char *)realloc(mem->data, mem->size + realsize + 1);
    if (!ptr) {
        mem->oom = 1;
        return 0;
    }
    mem->data = ptr;
    memcpy(mem->data + mem->size, contents, realsize);
    mem->size += realsize;
    mem->data[mem->size] = '\0';
    return realsize;
}

static void set_logid_if_empty(newcoze_response_t *hdr, const char *logid) {
    if (!hdr || !logid || !logid[0]) return;
    if (!hdr->logid || hdr->logid[0] == '\0') {
        replace_str(&hdr->logid, logid);
    }
}

static size_t header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
    size_t total = size * nitems;
    newcoze_response_t *resp = (newcoze_response_t *)userdata;
    if (!resp || total == 0) return total;

    char line[1024];
    size_t copy_len = total < sizeof(line) - 1 ? total : sizeof(line) - 1;
    memcpy(line, buffer, copy_len);
    line[copy_len] = '\0';

    if (strncasecmp(line, "x-log-id:", 9) == 0) {
        char *val = line + 9;
        while (*val == ' ' || *val == '\t') val++;
        char *end = val;
        while (*end && *end != '\r' && *end != '\n') end++;
        *end = '\0';
        replace_str(&resp->logid, val);
    }
    return total;
}

static int parse_json_int_item(const cJSON *item, int *out_val) {
    if (!item || !out_val) return 0;
    if (cJSON_IsNumber(item)) {
        *out_val = item->valueint;
        return 1;
    }
    if (cJSON_IsString(item) && item->valuestring) {
        const char *s = item->valuestring;
        while (*s && isspace((unsigned char)*s)) s++;
        if (*s == '\0') return 0;
        errno = 0;
        char *end = NULL;
        long val = strtol(s, &end, 10);
        if (end == s || errno == ERANGE || val < INT_MIN || val > INT_MAX) {
            return 0;
        }
        while (*end && isspace((unsigned char)*end)) end++;
        if (*end != '\0') return 0;
        *out_val = (int)val;
        return 1;
    }
    return 0;
}

static void extract_json_code_msg(cJSON *root, int *out_code, const char **out_msg) {
    int code = 0;
    const char *msg = "";
    if (cJSON_IsObject(root)) {
        int has_code = parse_json_int_item(cJSON_GetObjectItemCaseSensitive(root, "code"), &code);
        if (!has_code || code == 0) {
            int alt = 0;
            if (parse_json_int_item(cJSON_GetObjectItemCaseSensitive(root, "error_code"), &alt) &&
                (alt != 0 || !has_code)) {
                code = alt;
            }
        }
        static const char *const msg_keys[] = {"msg", "error_msg", "error_message", "message"};
        for (size_t i = 0; i < sizeof(msg_keys) / sizeof(msg_keys[0]); i++) {
            cJSON *m = cJSON_GetObjectItemCaseSensitive(root, msg_keys[i]);
            if (cJSON_IsString(m) && m->valuestring && m->valuestring[0] != '\0') {
                msg = m->valuestring;
                break;
            }
        }
    }
    if (out_code) *out_code = code;
    if (out_msg) *out_msg = msg;
}

static void extract_detail_logid(cJSON *root, newcoze_response_t *hdr) {
    if (!root || !hdr) return;
    cJSON *detail = cJSON_GetObjectItemCaseSensitive(root, "detail");
    if (cJSON_IsObject(detail)) {
        cJSON *logid = cJSON_GetObjectItemCaseSensitive(detail, "logid");
        if (cJSON_IsString(logid) && logid->valuestring) {
            set_logid_if_empty(hdr, logid->valuestring);
        }
    }
    cJSON *top_logid = cJSON_GetObjectItemCaseSensitive(root, "logid");
    if (cJSON_IsString(top_logid) && top_logid->valuestring) {
        set_logid_if_empty(hdr, top_logid->valuestring);
    }
}

static newcoze_error_t detect_json_error_body(const char *body, newcoze_response_t *resp, long http_status) {
    int http_err = !is_http_success(http_status);
    int fallback_http_code = (http_status > 0) ? (int)http_status : (int)NEWCOZE_ERROR_API;
    if (!body) {
        if (http_err) {
            fail_stream_resp(resp, NEWCOZE_ERROR_API, fallback_http_code, "http error");
        }
        return http_err ? NEWCOZE_ERROR_API : NEWCOZE_OK;
    }
    const char *p = body;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '{') {
        if (http_err) {
            char snippet[512];
            size_t n = strlen(body);
            if (n > sizeof(snippet) - 1) n = sizeof(snippet) - 1;
            memcpy(snippet, body, n);
            snippet[n] = '\0';
            fail_stream_resp(resp, NEWCOZE_ERROR_API, fallback_http_code, snippet[0] ? snippet : "http error");
        }
        return http_err ? NEWCOZE_ERROR_API : NEWCOZE_OK;
    }
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        if (http_err) {
            fail_stream_resp(resp, NEWCOZE_ERROR_API, fallback_http_code, "invalid JSON error body");
            return NEWCOZE_ERROR_API;
        }
        return NEWCOZE_OK;
    }
    int code_value = 0;
    const char *msg_str = "";
    extract_json_code_msg(root, &code_value, &msg_str);
    if (code_value == 0 && http_err) code_value = fallback_http_code;
    if (resp) {
        const char *final_msg = (msg_str && msg_str[0]) ? msg_str : (code_value != 0 ? "request failed" : "");
        set_hdr_code_msg(resp, code_value, final_msg);
        extract_detail_logid(root, resp);
    }
    cJSON_Delete(root);
    if (code_value != 0 || http_err) {
        set_last_error(resp && resp->msg && resp->msg[0] ? resp->msg : "http error");
        return NEWCOZE_ERROR_API;
    }
    return NEWCOZE_OK;
}

static newcoze_error_t make_http_request(
    const char *api_base,
    const char *api_token,
    const char *path,
    const char *method,
    const char *json_body,
    struct memory_buf *out,
    newcoze_response_t *newcoze_resp) {
    const char *auth_err = NULL;
    newcoze_error_t v = check_base_auth(api_base, api_token, &auth_err);
    if (v != NEWCOZE_OK) {
        set_hdr_code_msg(newcoze_resp, 400, auth_err);
        return v;
    }
    if (!path) {
        set_hdr_code_msg(newcoze_resp, 400, "request path must not be NULL");
        set_last_error("request path must not be NULL");
        return NEWCOZE_ERROR_INVALID_PARAM;
    }
    memset(out, 0, sizeof(*out));
    CURL *curl = curl_easy_init();
    if (!curl) {
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_NETWORK, (int)NEWCOZE_ERROR_NETWORK, "curl_easy_init failed");
    }

    char *url = build_url(api_base, path);
    if (!url) {
        curl_easy_cleanup(curl);
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }

    size_t auth_len = strlen(api_token) + 32;
    char *auth_header = (char *)malloc(auth_len);
    if (!auth_header) {
        free(url);
        curl_easy_cleanup(curl);
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }
    snprintf(auth_header, auth_len, "Authorization: Bearer %s", api_token);

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, auth_header);
    if (json_body) {
        headers = curl_slist_append(headers, "Content-Type: application/json");
    }

    out->data = (char *)malloc(1);
    out->size = 0;
    out->http_status = 0;
    out->oom = 0;
    if (!out->data) {
        free(auth_header);
        free(url);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }
    out->data[0] = '\0';

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_memory_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)out);
    if (newcoze_resp) {
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, (void *)newcoze_resp);
    }

    if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        if (json_body) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
        }
    }

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    out->http_status = http_code;
    free(auth_header);
    free(url);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (out->oom) {
        free(out->data);
        out->data = NULL;
        out->size = 0;
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }

    if (res != CURLE_OK) {
        free(out->data);
        out->data = NULL;
        out->size = 0;
        fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_NETWORK,
                         (http_code > 0 && !is_http_success(http_code)) ? (int)http_code : (int)NEWCOZE_ERROR_NETWORK,
                         curl_easy_strerror(res));
        return NEWCOZE_ERROR_NETWORK;
    }
    return NEWCOZE_OK;
}

struct sse_state {
    CURL *curl;
    char *buf;
    size_t cap;
    size_t len;
    newcoze_sse_callback_t cb;
    void *user_data;
    int stop;
    int oom;
    int biz_code;
    char err_msg[1024];
    char err_logid[256];
};

static int is_error_event_name(const char *event) {
    if (!event) return 0;
    return strcmp(event, "Error") == 0 || strcmp(event, "error") == 0;
}

/*
 * Invokes the user callback for a block; if the block is an Error/error event, records the
 * stream failure and returns 1 to signal that the stream must be aborted.
 */
static int dispatch_sse_block(struct sse_state *st, char *block) {
    if (!st || !block || block[0] == '\0' || st->stop) return 0;
    const char *id = NULL;
    const char *event = NULL;
    const char *data = NULL;

    char *cursor = block;
    while (cursor != NULL && *cursor != '\0') {
        char *line = cursor;
        char *line_end = strchr(cursor, '\n');
        if (line_end != NULL) {
            *line_end = '\0';
            cursor = line_end + 1;
        } else {
            cursor = NULL;
        }

        size_t l = strlen(line);
        if (l > 0 && line[l - 1] == '\r') line[l - 1] = '\0';

        if (strncmp(line, "id:", 3) == 0) {
            char *v = line + 3;
            while (*v == ' ') v++;
            id = v;
        } else if (strncmp(line, "event:", 6) == 0) {
            char *v = line + 6;
            while (*v == ' ') v++;
            event = v;
        } else if (strncmp(line, "data:", 5) == 0) {
            char *v = line + 5;
            while (*v == ' ') v++;
            data = v;
        }
    }

    if (event || data) {
        newcoze_sse_event_t ev;
        ev.id = id ? id : "";
        ev.event = event ? event : "";
        ev.data_json = data ? data : "";
        if (st->cb) {
            st->cb(&ev, st->user_data);
        }
    }

    if (is_error_event_name(event)) {
        int biz = 0;
        char emsg[1024];
        emsg[0] = '\0';
        if (data && data[0] != '\0') {
            cJSON *root = cJSON_Parse(data);
            if (root) {
                const char *em = "";
                extract_json_code_msg(root, &biz, &em);
                if (em && em[0] != '\0') {
                    snprintf(emsg, sizeof(emsg), "%s", em);
                }
                cJSON *lg = cJSON_GetObjectItemCaseSensitive(root, "logid");
                if (cJSON_IsString(lg) && lg->valuestring && lg->valuestring[0] != '\0') {
                    snprintf(st->err_logid, sizeof(st->err_logid), "%s", lg->valuestring);
                } else {
                    cJSON *detail = cJSON_GetObjectItemCaseSensitive(root, "detail");
                    if (cJSON_IsObject(detail)) {
                        cJSON *dlg = cJSON_GetObjectItemCaseSensitive(detail, "logid");
                        if (cJSON_IsString(dlg) && dlg->valuestring && dlg->valuestring[0] != '\0') {
                            snprintf(st->err_logid, sizeof(st->err_logid), "%s", dlg->valuestring);
                        }
                    }
                }
                cJSON_Delete(root);
            } else {
                snprintf(emsg, sizeof(emsg), "%s", data);
            }
        }
        if (emsg[0] == '\0') {
            snprintf(emsg, sizeof(emsg), "stream failed with Error event");
        }
        st->biz_code = biz != 0 ? biz : (int)NEWCOZE_ERR_STREAM_FAILED;
        snprintf(st->err_msg, sizeof(st->err_msg), "%s", emsg);
        st->stop = 1;
        return 1;
    }
    return 0;
}

static size_t sse_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct sse_state *st = (struct sse_state *)userp;

    if (st->stop) return 0;

    if (st->len + realsize + 1 > st->cap) {
        size_t new_cap = st->len + realsize + 4096;
        char *nb = (char *)realloc(st->buf, new_cap);
        if (!nb) {
            st->oom = 1;
            return 0;
        }
        st->buf = nb;
        st->cap = new_cap;
    }
    memcpy(st->buf + st->len, contents, realsize);
    st->len += realsize;
    st->buf[st->len] = '\0';

    long http_status = 0;
    if (st->curl) {
        curl_easy_getinfo(st->curl, CURLINFO_RESPONSE_CODE, &http_status);
    }
    if (!is_http_success(http_status)) {
        return realsize;
    }

    for (;;) {
        char *sep_lf = strstr(st->buf, "\n\n");
        char *sep_crlf = strstr(st->buf, "\r\n\r\n");
        char *sep = NULL;
        size_t sep_len = 0;
        if (sep_lf && (!sep_crlf || sep_lf <= sep_crlf)) {
            sep = sep_lf;
            sep_len = 2;
        } else if (sep_crlf) {
            sep = sep_crlf;
            sep_len = 4;
        }
        if (!sep) break;

        *sep = '\0';
        dispatch_sse_block(st, st->buf);
        char *rest = sep + sep_len;
        size_t rem = st->len - (size_t)(rest - st->buf);
        memmove(st->buf, rest, rem);
        st->len = rem;
        st->buf[st->len] = '\0';
        if (st->stop) {
            /* Returning short causes libcurl to abort the transfer promptly. */
            return 0;
        }
    }
    return realsize;
}

static int buffer_has_non_ws(const char *s, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (!isspace((unsigned char)s[i])) return 1;
    }
    return 0;
}

static newcoze_error_t make_http_sse_request(
    const char *api_base,
    const char *api_token,
    const char *path,
    const char *json_body,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *newcoze_resp) {
    const char *auth_err = NULL;
    newcoze_error_t v = check_base_auth(api_base, api_token, &auth_err);
    if (v != NEWCOZE_OK) {
        return fail_stream_resp(newcoze_resp, v, 400, auth_err);
    }
    if (!callback || !path) {
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                                !callback ? "callback must not be NULL" : "request path must not be NULL");
    }
    CURL *curl = curl_easy_init();
    if (!curl) return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_NETWORK, (int)NEWCOZE_ERROR_NETWORK, "curl_easy_init failed");

    char *url = build_url(api_base, path);
    if (!url) {
        curl_easy_cleanup(curl);
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }

    size_t auth_len = strlen(api_token) + 32;
    char *auth_header = (char *)malloc(auth_len);
    if (!auth_header) {
        free(url);
        curl_easy_cleanup(curl);
        return fail_stream_resp(newcoze_resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }
    snprintf(auth_header, auth_len, "Authorization: Bearer %s", api_token);

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, auth_header);
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: text/event-stream");

    struct sse_state st;
    memset(&st, 0, sizeof(st));
    st.curl = curl;
    st.cb = callback;
    st.user_data = user_data;

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    if (json_body) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, sse_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&st);
    if (newcoze_resp) {
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, (void *)newcoze_resp);
    }

    CURLcode res = curl_easy_perform(curl);
    long http_status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_status);

    newcoze_error_t ret = NEWCOZE_OK;

    if (st.oom) {
        ret = NEWCOZE_ERROR_MEMORY;
    } else if (!st.stop && st.buf && st.len > 0) {
        newcoze_error_t json_err = detect_json_error_body(st.buf, newcoze_resp, http_status);
        if (json_err != NEWCOZE_OK) {
            ret = json_err;
        } else if (res == CURLE_OK && is_http_success(http_status) && buffer_has_non_ws(st.buf, st.len)) {
            dispatch_sse_block(&st, st.buf);
        }
    }

    if (ret == NEWCOZE_OK && st.stop) {
        ret = NEWCOZE_ERR_STREAM_FAILED;
    } else if (ret == NEWCOZE_OK && res != CURLE_OK) {
        ret = NEWCOZE_ERROR_NETWORK;
    } else if (ret == NEWCOZE_OK && !is_http_success(http_status)) {
        ret = NEWCOZE_ERROR_API;
    }

    free(st.buf);
    free(auth_header);
    free(url);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (ret == NEWCOZE_ERROR_MEMORY) {
        return fail_stream_resp(newcoze_resp, ret, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }

    if (ret == NEWCOZE_ERR_STREAM_FAILED) {
        newcoze_error_t out_err = fail_stream_resp(newcoze_resp, ret, st.biz_code != 0 ? st.biz_code : (int)NEWCOZE_ERR_STREAM_FAILED, st.err_msg);
        if (st.err_logid[0] != '\0') {
            set_logid_if_empty(newcoze_resp, st.err_logid);
        }
        return out_err;
    }
    if (ret == NEWCOZE_ERROR_NETWORK) {
        int net_code = (http_status > 0 && !is_http_success(http_status)) ? (int)http_status : (int)NEWCOZE_ERROR_NETWORK;
        return fail_stream_resp(newcoze_resp, ret, net_code, curl_easy_strerror(res));
    }
    if (ret == NEWCOZE_ERROR_API) {
        int api_code = (newcoze_resp && newcoze_resp->code != 0)
                           ? newcoze_resp->code
                           : (http_status > 0 ? (int)http_status : (int)NEWCOZE_ERROR_API);
        if (newcoze_resp && newcoze_resp->msg && newcoze_resp->msg[0]) {
            if (newcoze_resp->code == 0) newcoze_resp->code = api_code;
            set_last_error(newcoze_resp->msg);
            return ret;
        }
        char m[128];
        snprintf(m, sizeof(m), "HTTP request failed with status %ld", http_status);
        return fail_stream_resp(newcoze_resp, ret, api_code, m);
    }
    set_last_error("");
    return NEWCOZE_OK;
}

static newcoze_error_t parse_generic_json_response(const char *raw, newcoze_json_response_t *resp, long http_status) {
    int http_err = !is_http_success(http_status);
    int fallback_http_code = (http_status > 0) ? (int)http_status : (int)NEWCOZE_ERROR_API;
    cJSON *root = cJSON_Parse(raw ? raw : "");
    if (!root) {
        char msgbuf[512];
        if (http_err) {
            snprintf(msgbuf, sizeof(msgbuf), "HTTP %ld: non-JSON error response", http_status);
        } else {
            snprintf(msgbuf, sizeof(msgbuf), "invalid JSON response");
        }
        fail_json_resp(resp, NEWCOZE_ERROR_API, http_err ? fallback_http_code : (int)NEWCOZE_ERROR_API, msgbuf);
        return NEWCOZE_ERROR_API;
    }
    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");

    int code_val = 0;
    const char *msg_str = "";
    extract_json_code_msg(root, &code_val, &msg_str);
    if (code_val == 0 && http_err) code_val = fallback_http_code;

    resp->code = code_val;
    replace_str(&resp->msg, msg_str);
    if (data) {
        resp->raw_data_json = cJSON_PrintUnformatted(data);
    } else {
        resp->raw_data_json = cJSON_PrintUnformatted(root);
    }
    extract_detail_logid(root, &resp->response);
    cJSON_Delete(root);
    if (!resp->raw_data_json && code_val == 0 && !http_err) {
        return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }
    sync_json_code_msg(resp);

    newcoze_error_t err = (code_val == 0 && !http_err) ? NEWCOZE_OK : NEWCOZE_ERROR_API;
    if (err != NEWCOZE_OK) set_last_error(resp->msg);
    else set_last_error("");
    return err;
}

static newcoze_error_t parse_run_response(const char *raw, newcoze_workflows_runs_create_response_t *resp, long http_status) {
    int http_err = !is_http_success(http_status);
    int fallback_http_code = (http_status > 0) ? (int)http_status : (int)NEWCOZE_ERROR_API;
    cJSON *root = cJSON_Parse(raw ? raw : "");
    if (!root) {
        char msgbuf[512];
        if (http_err) {
            snprintf(msgbuf, sizeof(msgbuf), "HTTP %ld: non-JSON error response", http_status);
        } else {
            snprintf(msgbuf, sizeof(msgbuf), "invalid JSON response");
        }
        fail_run_resp(resp, NEWCOZE_ERROR_API, http_err ? fallback_http_code : (int)NEWCOZE_ERROR_API, msgbuf);
        return NEWCOZE_ERROR_API;
    }

    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    cJSON *execute_id = cJSON_GetObjectItemCaseSensitive(root, "execute_id");
    cJSON *debug_url = cJSON_GetObjectItemCaseSensitive(root, "debug_url");
    cJSON *usage = cJSON_GetObjectItemCaseSensitive(root, "usage");
    cJSON *interrupt = cJSON_GetObjectItemCaseSensitive(root, "interrupt_data");

    int code_val = 0;
    const char *msg_str = "";
    extract_json_code_msg(root, &code_val, &msg_str);
    if (code_val == 0 && http_err) code_val = fallback_http_code;

    resp->code = code_val;
    replace_str(&resp->msg, msg_str);
    if (cJSON_IsString(data)) resp->data = newcoze_strdup(data->valuestring);
    if (cJSON_IsString(execute_id)) resp->execute_id = newcoze_strdup(execute_id->valuestring);
    if (cJSON_IsString(debug_url)) resp->debug_url = newcoze_strdup(debug_url->valuestring);

    if (cJSON_IsObject(usage)) {
        cJSON *ic = cJSON_GetObjectItemCaseSensitive(usage, "input_count");
        cJSON *oc = cJSON_GetObjectItemCaseSensitive(usage, "output_count");
        cJSON *tc = cJSON_GetObjectItemCaseSensitive(usage, "token_count");
        if (cJSON_IsNumber(ic)) resp->usage.input_count = ic->valueint;
        if (cJSON_IsNumber(oc)) resp->usage.output_count = oc->valueint;
        if (cJSON_IsNumber(tc)) resp->usage.token_count = tc->valueint;
    }
    if (cJSON_IsObject(interrupt)) {
        cJSON *ev_id = cJSON_GetObjectItemCaseSensitive(interrupt, "event_id");
        cJSON *ev_type = cJSON_GetObjectItemCaseSensitive(interrupt, "type");
        cJSON *ev_data = cJSON_GetObjectItemCaseSensitive(interrupt, "data");
        if (cJSON_IsString(ev_id)) resp->interrupt_data.event_id = newcoze_strdup(ev_id->valuestring);
        if (cJSON_IsNumber(ev_type)) resp->interrupt_data.type = ev_type->valueint;
        if (cJSON_IsString(ev_data)) resp->interrupt_data.data = newcoze_strdup(ev_data->valuestring);
    }

    extract_detail_logid(root, &resp->response);
    set_hdr_code_msg(&resp->response, resp->code, resp->msg);
    cJSON_Delete(root);
    newcoze_error_t err = (resp->code == 0 && !http_err) ? NEWCOZE_OK : NEWCOZE_ERROR_API;
    set_last_error(err == NEWCOZE_OK ? "" : (resp->msg ? resp->msg : ""));
    return err;
}

static void add_parameters_field(cJSON *root, const char *parameters_json) {
    if (!parameters_json || parameters_json[0] == '\0') return;
    cJSON *parsed = cJSON_Parse(parameters_json);
    if (parsed) {
        cJSON_AddItemToObject(root, "parameters", parsed);
    } else {
        cJSON_AddStringToObject(root, "parameters", parameters_json);
    }
}

static void add_json_object_field(cJSON *root, const char *key, const char *json_str) {
    if (!json_str || json_str[0] == '\0') return;
    cJSON *parsed = cJSON_Parse(json_str);
    if (parsed) {
        cJSON_AddItemToObject(root, key, parsed);
    }
}

/* 1. GET /v1/workflows */
newcoze_error_t newcoze_workflows_list(
    const newcoze_workflows_list_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);

    char path[1024];
    int page_num = req->page_num > 0 ? req->page_num : 1;
    int page_size = req->page_size > 0 ? req->page_size : 20;
    int n = snprintf(path, sizeof(path), "/v1/workflows?page_num=%d&page_size=%d", page_num, page_size);
    if (req->workflow_mode && req->workflow_mode[0] != '\0') {
        char *enc_mode = newcoze_url_encode(req->workflow_mode);
        if (!enc_mode) return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
        int m = snprintf(path + n, sizeof(path) - (size_t)n, "&workflow_mode=%s", enc_mode);
        free(enc_mode);
        if (m < 0 || (size_t)(n + m) >= sizeof(path)) {
            return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "request path is too long");
        }
    }

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 2. GET /v1/workflows/:workflow_id */
newcoze_error_t newcoze_workflows_retrieve(
    const newcoze_workflows_retrieve_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }

    char *enc_wf = newcoze_url_encode(req->workflow_id);
    if (!enc_wf) return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    char path[1024];
    int n = snprintf(
        path,
        sizeof(path),
        "/v1/workflows/%s?include_input_output=%s&is_debug=%s",
        enc_wf,
        req->include_input_output ? "true" : "false",
        req->is_debug ? "true" : "false");
    free(enc_wf);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "request path is too long");
    }

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 3. POST /v1/workflows/run */
newcoze_error_t newcoze_workflows_runs_create(
    const newcoze_workflows_runs_create_request_t *req,
    newcoze_workflows_runs_create_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                             !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_run_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_run_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    add_parameters_field(body, req->parameters_json);
    if (req->is_async) cJSON_AddBoolToObject(body, "is_async", true);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_run_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/run", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_run_resp(resp, err, err_code,
                             resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }

    err = parse_run_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 4. POST /v1/workflows/stream_run */
newcoze_error_t newcoze_workflows_runs_stream(
    const newcoze_workflows_runs_create_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req) return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "req must not be NULL");
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_stream_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }
    if (!callback) {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "callback must not be NULL");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    add_parameters_field(body, req->parameters_json);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    newcoze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/stream_run", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 5. POST /v1/workflows/resume */
newcoze_error_t newcoze_workflows_runs_resume(
    const newcoze_workflows_runs_resume_request_t *req,
    newcoze_workflows_runs_create_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                             !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_run_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }
    if (!req->event_id || req->event_id[0] == '\0') {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "event_id must not be NULL or empty");
    }
    if (!req->resume_data) {
        return fail_run_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "resume_data must not be NULL");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_run_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    cJSON_AddStringToObject(body, "event_id", req->event_id);
    cJSON_AddStringToObject(body, "resume_data", req->resume_data);
    cJSON_AddNumberToObject(body, "interrupt_type", req->interrupt_type);
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_run_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/resume", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_run_resp(resp, err, err_code,
                             resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }

    err = parse_run_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 6. POST /v1/workflows/stream_resume */
newcoze_error_t newcoze_workflows_runs_stream_resume(
    const newcoze_workflows_runs_resume_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req) return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "req must not be NULL");
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_stream_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }
    if (!req->event_id || req->event_id[0] == '\0') {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "event_id must not be NULL or empty");
    }
    if (!req->resume_data) {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "resume_data must not be NULL");
    }
    if (!callback) {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "callback must not be NULL");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    cJSON_AddStringToObject(body, "event_id", req->event_id);
    cJSON_AddStringToObject(body, "resume_data", req->resume_data);
    cJSON_AddNumberToObject(body, "interrupt_type", req->interrupt_type);
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    newcoze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/stream_resume", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 7. GET /v1/workflows/:workflow_id/run_histories/:execute_id */
newcoze_error_t newcoze_workflows_runs_history(
    const newcoze_workflows_runs_history_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }
    if (!req->execute_id || req->execute_id[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "execute_id must not be NULL or empty");
    }

    char *enc_wf = newcoze_url_encode(req->workflow_id);
    char *enc_exec = newcoze_url_encode(req->execute_id);
    if (!enc_wf || !enc_exec) {
        free(enc_wf);
        free(enc_exec);
        return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }

    char path[1024];
    int n = snprintf(path, sizeof(path), "/v1/workflows/%s/run_histories/%s", enc_wf, enc_exec);
    free(enc_wf);
    free(enc_exec);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "request path is too long");
    }

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 8. POST /v1/workflows/chat */
newcoze_error_t newcoze_workflows_chat_stream(
    const newcoze_workflows_chat_stream_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req) return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "req must not be NULL");
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_stream_resp(resp, berr, 400, auth_err);
    if (!req->workflow_id || req->workflow_id[0] == '\0') {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "workflow_id must not be NULL or empty");
    }
    if (!req->message_content || req->message_content[0] == '\0') {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "message_content must not be NULL or empty");
    }
    if (!callback) {
        return fail_stream_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "callback must not be NULL");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);

    cJSON *msg = cJSON_CreateObject();
    if (!msg) {
        cJSON_Delete(body);
        return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    }
    cJSON_AddStringToObject(msg, "content", req->message_content);
    cJSON_AddStringToObject(
        msg,
        "content_type",
        (req->message_content_type && req->message_content_type[0] != '\0') ? req->message_content_type : "text");
    add_json_object_field(msg, "meta_data", req->meta_data_json);
    cJSON_AddItemToObject(body, "message", msg);

    if (req->conversation_id && req->conversation_id[0] != '\0') {
        cJSON_AddStringToObject(body, "conversation_id", req->conversation_id);
    }
    add_parameters_field(body, req->parameters_json);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }
    add_json_object_field(body, "suggest_reply_info", req->suggest_reply_info_json);

    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_stream_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    newcoze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/chat", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 9. POST /v1/workflows/chat/clear */
newcoze_error_t newcoze_workflows_chat_clear(
    const newcoze_workflows_chat_clear_request_t *req,
    newcoze_workflows_chat_clear_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_clear_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                               !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_clear_resp(resp, berr, 400, auth_err);
    if (!req->conversation_id || req->conversation_id[0] == '\0') {
        return fail_clear_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "conversation_id must not be NULL or empty");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_clear_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "conversation_id", req->conversation_id);
    if (req->workflow_id && req->workflow_id[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_clear_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/chat/clear", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_clear_resp(resp, err, err_code,
                               resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }

    int http_err = !is_http_success(buf.http_status);
    int fallback_http_code = (buf.http_status > 0) ? (int)buf.http_status : (int)NEWCOZE_ERROR_API;
    cJSON *root = cJSON_Parse(buf.data ? buf.data : "");
    free(buf.data);
    if (!root) {
        return fail_clear_resp(resp, NEWCOZE_ERROR_API, http_err ? fallback_http_code : (int)NEWCOZE_ERROR_API, "invalid JSON response");
    }

    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    int code_val = 0;
    const char *msg_str = "";
    extract_json_code_msg(root, &code_val, &msg_str);
    if (code_val == 0 && http_err) code_val = fallback_http_code;
    resp->code = code_val;
    replace_str(&resp->msg, msg_str);
    if (cJSON_IsObject(data)) {
        cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "id");
        cJSON *cid = cJSON_GetObjectItemCaseSensitive(data, "conversation_id");
        cJSON *wid = cJSON_GetObjectItemCaseSensitive(data, "workflow_id");
        if (cJSON_IsString(id)) resp->id = newcoze_strdup(id->valuestring);
        if (cJSON_IsString(cid)) resp->conversation_id = newcoze_strdup(cid->valuestring);
        if (cJSON_IsString(wid)) resp->workflow_id = newcoze_strdup(wid->valuestring);
    }
    extract_detail_logid(root, &resp->response);
    set_hdr_code_msg(&resp->response, resp->code, resp->msg);
    cJSON_Delete(root);
    newcoze_error_t rerr = (resp->code == 0 && !http_err) ? NEWCOZE_OK : NEWCOZE_ERROR_API;
    set_last_error(rerr == NEWCOZE_OK ? "" : (resp->msg ? resp->msg : ""));
    return rerr;
}

/* 10. GET /v1/datasets */
newcoze_error_t newcoze_datasets_list(
    const newcoze_datasets_list_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);

    char path[1024];
    int page_num = req->page_num > 0 ? req->page_num : 1;
    int page_size = req->page_size > 0 ? req->page_size : 20;
    int n = snprintf(path, sizeof(path), "/v1/datasets?page_num=%d&page_size=%d", page_num, page_size);
    if (req->name && req->name[0] != '\0') {
        char *enc_name = newcoze_url_encode(req->name);
        if (!enc_name) return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
        int m = snprintf(path + n, sizeof(path) - (size_t)n, "&name=%s", enc_name);
        free(enc_name);
        if (m < 0 || (size_t)(n + m) >= sizeof(path)) {
            return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "request path is too long");
        }
    }

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 11. POST /v1/datasets/retrieval (Dify External Knowledge API + Version) */
newcoze_error_t newcoze_datasets_retrieve(
    const newcoze_datasets_retrieve_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);
    if (!req->knowledge_id || req->knowledge_id[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "knowledge_id must not be NULL or empty");
    }
    if (!req->query || req->query[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "query must not be NULL or empty");
    }
    if (req->version && strcmp(req->version, "draft") == 0) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              "version 'draft' is not allowed in OpenAPI retrieval; omit version or use a released version");
    }

    cJSON *body = cJSON_CreateObject();
    if (!body) return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
    cJSON_AddStringToObject(body, "knowledge_id", req->knowledge_id);
    if (req->version && req->version[0] != '\0') {
        cJSON_AddStringToObject(body, "version", req->version);
    }
    cJSON_AddStringToObject(body, "query", req->query);
    if (req->top_k > 0 || req->score_threshold >= 0.0) {
        cJSON *rs = cJSON_CreateObject();
        if (!rs) {
            cJSON_Delete(body);
            return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");
        }
        if (req->top_k > 0) cJSON_AddNumberToObject(rs, "top_k", req->top_k);
        if (req->score_threshold >= 0.0) cJSON_AddNumberToObject(rs, "score_threshold", req->score_threshold);
        cJSON_AddItemToObject(body, "retrieval_setting", rs);
    }
    if (req->search_type && req->search_type[0] != '\0') {
        cJSON_AddStringToObject(body, "search_type", req->search_type);
    }
    if (req->enable_rerank) cJSON_AddBoolToObject(body, "enable_rerank", true);
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (!json_str) return fail_json_resp(resp, NEWCOZE_ERROR_MEMORY, (int)NEWCOZE_ERROR_MEMORY, "out of memory");

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/datasets/retrieval", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}

/* 12. GET /v1/datasets/{dataset_id}/versions */
newcoze_error_t newcoze_datasets_versions(
    const newcoze_datasets_versions_request_t *req,
    newcoze_json_response_t *resp) {
    if (resp) memset(resp, 0, sizeof(*resp));
    if (!req || !resp) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400,
                              !req ? "req must not be NULL" : "resp must not be NULL");
    }
    const char *auth_err = NULL;
    newcoze_error_t berr = check_base_auth(req->api_base, req->api_token, &auth_err);
    if (berr != NEWCOZE_OK) return fail_json_resp(resp, berr, 400, auth_err);
    if (!req->dataset_id || req->dataset_id[0] == '\0') {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "dataset_id must not be NULL or empty");
    }
    /* 纯数字校验，防止 path 注入或越界遍历其他资源路径 */
    for (const char *p = req->dataset_id; *p; p++) {
        if (*p < '0' || *p > '9') {
            return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "dataset_id must contain only digits");
        }
    }

    char path[512];
    int page_num = req->page_num > 0 ? req->page_num : 1;
    int page_size = req->page_size > 0 ? req->page_size : 20;
    int n = snprintf(path, sizeof(path), "/v1/datasets/%s/versions?page_num=%d&page_size=%d",
                     req->dataset_id, page_num, page_size);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        return fail_json_resp(resp, NEWCOZE_ERROR_INVALID_PARAM, 400, "request path is too long");
    }

    struct memory_buf buf = {0};
    newcoze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != NEWCOZE_OK) {
        int err_code = resp->response.code != 0 ? resp->response.code : (int)err;
        return fail_json_resp(resp, err, err_code,
                              resp->response.msg && resp->response.msg[0] ? resp->response.msg : newcoze_last_error());
    }
    err = parse_generic_json_response(buf.data, resp, buf.http_status);
    free(buf.data);
    return err;
}
