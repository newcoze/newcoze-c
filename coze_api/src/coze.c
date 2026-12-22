#include "coze.h"

#include <ctype.h>
#include <curl/curl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"

#define COZE_DEFAULT_API_BASE "https://api.coze.cn"

static char *coze_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n + 1);
    return copy;
}

static char *build_url(const char *api_base, const char *path) {
    const char *base = (api_base && api_base[0] != '\0') ? api_base : COZE_DEFAULT_API_BASE;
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

void coze_free_response_header(coze_response_t *resp) {
    if (!resp) return;
    free((void *)resp->logid);
    resp->logid = NULL;
}

void coze_free_json_response(coze_json_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->raw_data_json);
    coze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

void coze_free_workflows_runs_create_response(coze_workflows_runs_create_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->data);
    free((void *)resp->execute_id);
    free((void *)resp->debug_url);
    free((void *)resp->interrupt_data.event_id);
    free((void *)resp->interrupt_data.data);
    coze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

void coze_free_workflows_chat_clear_response(coze_workflows_chat_clear_response_t *resp) {
    if (!resp) return;
    free((void *)resp->msg);
    free((void *)resp->id);
    free((void *)resp->conversation_id);
    free((void *)resp->workflow_id);
    coze_free_response_header(&resp->response);
    memset(resp, 0, sizeof(*resp));
}

struct memory_buf {
    char *data;
    size_t size;
};

static size_t write_memory_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct memory_buf *mem = (struct memory_buf *)userp;
    char *ptr = (char *)realloc(mem->data, mem->size + realsize + 1);
    if (!ptr) return 0;
    mem->data = ptr;
    memcpy(mem->data + mem->size, contents, realsize);
    mem->size += realsize;
    mem->data[mem->size] = '\0';
    return realsize;
}

static size_t header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
    size_t total = size * nitems;
    coze_response_t *resp = (coze_response_t *)userdata;
    if (!resp || total == 0) return total;

    char line[1024];
    size_t copy_len = total < sizeof(line) - 1 ? total : sizeof(line) - 1;
    memcpy(line, buffer, copy_len);
    line[copy_len] = '\0';

    if (strncasecmp(line, "x-tt-logid:", 11) == 0) {
        char *val = line + 11;
        while (*val == ' ' || *val == '\t') val++;
        char *end = val;
        while (*end && *end != '\r' && *end != '\n') end++;
        *end = '\0';
        free((void *)resp->logid);
        resp->logid = coze_strdup(val);
    }
    return total;
}

static coze_error_t make_http_request(
    const char *api_base,
    const char *api_token,
    const char *path,
    const char *method,
    const char *json_body,
    struct memory_buf *out,
    coze_response_t *coze_resp) {
    if (!api_token || !path) return COZE_ERROR_INVALID_PARAM;
    CURL *curl = curl_easy_init();
    if (!curl) return COZE_ERROR_NETWORK;

    char *url = build_url(api_base, path);
    if (!url) {
        curl_easy_cleanup(curl);
        return COZE_ERROR_MEMORY;
    }

    size_t auth_len = strlen(api_token) + 32;
    char *auth_header = (char *)malloc(auth_len);
    if (!auth_header) {
        free(url);
        curl_easy_cleanup(curl);
        return COZE_ERROR_MEMORY;
    }
    snprintf(auth_header, auth_len, "Authorization: Bearer %s", api_token);

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, auth_header);
    if (json_body) {
        headers = curl_slist_append(headers, "Content-Type: application/json");
    }

    out->data = (char *)malloc(1);
    out->size = 0;
    if (!out->data) {
        free(auth_header);
        free(url);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return COZE_ERROR_MEMORY;
    }
    out->data[0] = '\0';

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_memory_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)out);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, (void *)coze_resp);

    if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        if (json_body) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
        }
    }

    CURLcode res = curl_easy_perform(curl);
    free(auth_header);
    free(url);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        free(out->data);
        out->data = NULL;
        out->size = 0;
        return COZE_ERROR_NETWORK;
    }
    return COZE_OK;
}

struct sse_state {
    char *buf;
    size_t cap;
    size_t len;
    coze_sse_callback_t cb;
    void *user_data;
};

static void dispatch_sse_block(const struct sse_state *st, char *block) {
    if (!st->cb || !block || block[0] == '\0') return;
    const char *id = NULL;
    const char *event = NULL;
    const char *data = NULL;

    char *saveptr = NULL;
    char *line = strtok_r(block, "\n", &saveptr);
    while (line) {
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
        line = strtok_r(NULL, "\n", &saveptr);
    }

    if (event || data) {
        coze_sse_event_t ev;
        ev.id = id ? id : "";
        ev.event = event ? event : "";
        ev.data_json = data ? data : "";
        st->cb(&ev, st->user_data);
    }
}

static size_t sse_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct sse_state *st = (struct sse_state *)userp;

    if (st->len + realsize + 1 > st->cap) {
        size_t new_cap = st->len + realsize + 4096;
        char *nb = (char *)realloc(st->buf, new_cap);
        if (!nb) return 0;
        st->buf = nb;
        st->cap = new_cap;
    }
    memcpy(st->buf + st->len, contents, realsize);
    st->len += realsize;
    st->buf[st->len] = '\0';

    char *sep;
    while ((sep = strstr(st->buf, "\n\n")) != NULL) {
        *sep = '\0';
        dispatch_sse_block(st, st->buf);
        char *rest = sep + 2;
        size_t rem = st->len - (size_t)(rest - st->buf);
        memmove(st->buf, rest, rem);
        st->len = rem;
        st->buf[st->len] = '\0';
    }
    return realsize;
}

static coze_error_t make_http_sse_request(
    const char *api_base,
    const char *api_token,
    const char *path,
    const char *json_body,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *coze_resp) {
    if (!api_token || !path || !callback) return COZE_ERROR_INVALID_PARAM;
    CURL *curl = curl_easy_init();
    if (!curl) return COZE_ERROR_NETWORK;

    char *url = build_url(api_base, path);
    if (!url) {
        curl_easy_cleanup(curl);
        return COZE_ERROR_MEMORY;
    }

    size_t auth_len = strlen(api_token) + 32;
    char *auth_header = (char *)malloc(auth_len);
    if (!auth_header) {
        free(url);
        curl_easy_cleanup(curl);
        return COZE_ERROR_MEMORY;
    }
    snprintf(auth_header, auth_len, "Authorization: Bearer %s", api_token);

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, auth_header);
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: text/event-stream");

    struct sse_state st;
    memset(&st, 0, sizeof(st));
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
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, (void *)coze_resp);

    CURLcode res = curl_easy_perform(curl);
    if (st.buf && st.len > 0) {
        dispatch_sse_block(&st, st.buf);
    }
    free(st.buf);
    free(auth_header);
    free(url);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return res == CURLE_OK ? COZE_OK : COZE_ERROR_NETWORK;
}

static coze_error_t parse_generic_json_response(const char *raw, coze_json_response_t *resp) {
    cJSON *root = cJSON_Parse(raw);
    if (!root) return COZE_ERROR_API;
    cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "msg");
    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");

    resp->code = cJSON_IsNumber(code) ? code->valueint : 0;
    resp->msg = cJSON_IsString(msg) ? coze_strdup(msg->valuestring) : coze_strdup("");
    if (data) {
        resp->raw_data_json = cJSON_PrintUnformatted(data);
    }
    cJSON_Delete(root);
    return resp->code == 0 ? COZE_OK : COZE_ERROR_API;
}

static coze_error_t parse_run_response(const char *raw, coze_workflows_runs_create_response_t *resp) {
    cJSON *root = cJSON_Parse(raw);
    if (!root) return COZE_ERROR_API;

    cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "msg");
    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    cJSON *execute_id = cJSON_GetObjectItemCaseSensitive(root, "execute_id");
    cJSON *debug_url = cJSON_GetObjectItemCaseSensitive(root, "debug_url");
    cJSON *usage = cJSON_GetObjectItemCaseSensitive(root, "usage");
    cJSON *interrupt = cJSON_GetObjectItemCaseSensitive(root, "interrupt_data");

    resp->code = cJSON_IsNumber(code) ? code->valueint : 0;
    resp->msg = cJSON_IsString(msg) ? coze_strdup(msg->valuestring) : coze_strdup("");
    if (cJSON_IsString(data)) resp->data = coze_strdup(data->valuestring);
    if (cJSON_IsString(execute_id)) resp->execute_id = coze_strdup(execute_id->valuestring);
    if (cJSON_IsString(debug_url)) resp->debug_url = coze_strdup(debug_url->valuestring);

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
        if (cJSON_IsString(ev_id)) resp->interrupt_data.event_id = coze_strdup(ev_id->valuestring);
        if (cJSON_IsNumber(ev_type)) resp->interrupt_data.type = ev_type->valueint;
        if (cJSON_IsString(ev_data)) resp->interrupt_data.data = coze_strdup(ev_data->valuestring);
    }

    cJSON_Delete(root);
    return resp->code == 0 ? COZE_OK : COZE_ERROR_API;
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

/* 1. GET /v1/workflows */
coze_error_t coze_workflows_list(
    const coze_workflows_list_request_t *req,
    coze_json_response_t *resp) {
    if (!req || !resp || !req->api_token) return COZE_ERROR_INVALID_PARAM;
    memset(resp, 0, sizeof(*resp));

    char path[512];
    int page_num = req->page_num > 0 ? req->page_num : 1;
    int page_size = req->page_size > 0 ? req->page_size : 20;
    int n = snprintf(path, sizeof(path), "/v1/workflows?page_num=%d&page_size=%d", page_num, page_size);
    if (req->workflow_mode && req->workflow_mode[0] != '\0') {
        n += snprintf(path + n, sizeof(path) - (size_t)n, "&workflow_mode=%s", req->workflow_mode);
    }
    if (req->publish_status && req->publish_status[0] != '\0') {
        snprintf(path + n, sizeof(path) - (size_t)n, "&publish_status=%s", req->publish_status);
    }

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != COZE_OK) return err;
    err = parse_generic_json_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 2. GET /v1/workflows/:workflow_id */
coze_error_t coze_workflows_retrieve(
    const coze_workflows_retrieve_request_t *req,
    coze_json_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->workflow_id) return COZE_ERROR_INVALID_PARAM;
    memset(resp, 0, sizeof(*resp));

    char path[512];
    snprintf(
        path,
        sizeof(path),
        "/v1/workflows/%s?include_input_output=%s&is_debug=%s",
        req->workflow_id,
        req->include_input_output ? "true" : "false",
        req->is_debug ? "true" : "false");

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != COZE_OK) return err;
    err = parse_generic_json_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 3. POST /v1/workflows/run */
coze_error_t coze_workflows_runs_create(
    const coze_workflows_runs_create_request_t *req,
    coze_workflows_runs_create_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->workflow_id) return COZE_ERROR_INVALID_PARAM;
    memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    add_parameters_field(body, req->parameters_json);
    if (req->is_async) cJSON_AddBoolToObject(body, "is_async", true);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/run", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != COZE_OK) return err;

    err = parse_run_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 4. POST /v1/workflows/stream_run */
coze_error_t coze_workflows_runs_stream(
    const coze_workflows_runs_create_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp) {
    if (!req || !req->api_token || !req->workflow_id || !callback) return COZE_ERROR_INVALID_PARAM;
    if (resp) memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    add_parameters_field(body, req->parameters_json);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    coze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/stream_run", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 5. POST /v1/workflows/resume */
coze_error_t coze_workflows_runs_resume(
    const coze_workflows_runs_resume_request_t *req,
    coze_workflows_runs_create_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->workflow_id || !req->event_id || !req->resume_data) {
        return COZE_ERROR_INVALID_PARAM;
    }
    memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    cJSON_AddStringToObject(body, "event_id", req->event_id);
    cJSON_AddStringToObject(body, "resume_data", req->resume_data);
    cJSON_AddNumberToObject(body, "interrupt_type", req->interrupt_type);
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/resume", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != COZE_OK) return err;

    err = parse_run_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 6. POST /v1/workflows/stream_resume */
coze_error_t coze_workflows_runs_stream_resume(
    const coze_workflows_runs_resume_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp) {
    if (!req || !req->api_token || !req->workflow_id || !req->event_id || !req->resume_data || !callback) {
        return COZE_ERROR_INVALID_PARAM;
    }
    if (resp) memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    cJSON_AddStringToObject(body, "event_id", req->event_id);
    cJSON_AddStringToObject(body, "resume_data", req->resume_data);
    cJSON_AddNumberToObject(body, "interrupt_type", req->interrupt_type);
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    coze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/stream_resume", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 7. GET /v1/workflows/:workflow_id/run_histories/:execute_id */
coze_error_t coze_workflows_runs_history(
    const coze_workflows_runs_history_request_t *req,
    coze_json_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->workflow_id || !req->execute_id) {
        return COZE_ERROR_INVALID_PARAM;
    }
    memset(resp, 0, sizeof(*resp));

    char path[512];
    snprintf(path, sizeof(path), "/v1/workflows/%s/run_histories/%s", req->workflow_id, req->execute_id);

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != COZE_OK) return err;
    err = parse_generic_json_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 8. POST /v1/workflows/chat */
coze_error_t coze_workflows_chat_stream(
    const coze_workflows_chat_stream_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp) {
    if (!req || !req->api_token || !req->workflow_id || !req->message_content || !callback) {
        return COZE_ERROR_INVALID_PARAM;
    }
    if (resp) memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "content", req->message_content);
    cJSON_AddStringToObject(
        msg,
        "content_type",
        (req->message_content_type && req->message_content_type[0] != '\0') ? req->message_content_type : "text");
    cJSON_AddItemToObject(body, "message", msg);

    if (req->conversation_id && req->conversation_id[0] != '\0') {
        cJSON_AddStringToObject(body, "conversation_id", req->conversation_id);
    }
    add_parameters_field(body, req->parameters_json);
    if (req->workflow_version && req->workflow_version[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_version", req->workflow_version);
    }

    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    coze_error_t err = make_http_sse_request(req->api_base, req->api_token, "/v1/workflows/chat", json_str, callback, user_data, resp);
    free(json_str);
    return err;
}

/* 9. POST /v1/workflows/chat/clear */
coze_error_t coze_workflows_chat_clear(
    const coze_workflows_chat_clear_request_t *req,
    coze_workflows_chat_clear_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->conversation_id) return COZE_ERROR_INVALID_PARAM;
    memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "conversation_id", req->conversation_id);
    if (req->workflow_id && req->workflow_id[0] != '\0') {
        cJSON_AddStringToObject(body, "workflow_id", req->workflow_id);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/workflows/chat/clear", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != COZE_OK) return err;

    cJSON *root = cJSON_Parse(buf.data);
    free(buf.data);
    if (!root) return COZE_ERROR_API;

    cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "msg");
    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    resp->code = cJSON_IsNumber(code) ? code->valueint : 0;
    resp->msg = cJSON_IsString(msg) ? coze_strdup(msg->valuestring) : coze_strdup("");
    if (cJSON_IsObject(data)) {
        cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "id");
        cJSON *cid = cJSON_GetObjectItemCaseSensitive(data, "conversation_id");
        cJSON *wid = cJSON_GetObjectItemCaseSensitive(data, "workflow_id");
        if (cJSON_IsString(id)) resp->id = coze_strdup(id->valuestring);
        if (cJSON_IsString(cid)) resp->conversation_id = coze_strdup(cid->valuestring);
        if (cJSON_IsString(wid)) resp->workflow_id = coze_strdup(wid->valuestring);
    }
    cJSON_Delete(root);
    return resp->code == 0 ? COZE_OK : COZE_ERROR_API;
}

/* 10. GET /v1/datasets */
coze_error_t coze_datasets_list(
    const coze_datasets_list_request_t *req,
    coze_json_response_t *resp) {
    if (!req || !resp || !req->api_token) return COZE_ERROR_INVALID_PARAM;
    memset(resp, 0, sizeof(*resp));

    char path[512];
    int page_num = req->page_num > 0 ? req->page_num : 1;
    int page_size = req->page_size > 0 ? req->page_size : 20;
    int n = snprintf(path, sizeof(path), "/v1/datasets?page_num=%d&page_size=%d", page_num, page_size);
    if (req->name && req->name[0] != '\0') {
        n += snprintf(path + n, sizeof(path) - (size_t)n, "&name=%s", req->name);
    }
    if (req->format_type >= 0) {
        snprintf(path + n, sizeof(path) - (size_t)n, "&format_type=%d", req->format_type);
    }

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, path, "GET", NULL, &buf, &resp->response);
    if (err != COZE_OK) return err;
    err = parse_generic_json_response(buf.data, resp);
    free(buf.data);
    return err;
}

/* 11. POST /v1/datasets/retrieve */
coze_error_t coze_datasets_retrieve(
    const coze_datasets_retrieve_request_t *req,
    coze_json_response_t *resp) {
    if (!req || !resp || !req->api_token || !req->dataset_ids || req->dataset_id_count == 0 || !req->query) {
        return COZE_ERROR_INVALID_PARAM;
    }
    memset(resp, 0, sizeof(*resp));

    cJSON *body = cJSON_CreateObject();
    cJSON *ds_arr = cJSON_CreateArray();
    for (size_t i = 0; i < req->dataset_id_count; i++) {
        cJSON_AddItemToArray(ds_arr, cJSON_CreateString(req->dataset_ids[i]));
    }
    cJSON_AddItemToObject(body, "dataset_ids", ds_arr);
    cJSON_AddStringToObject(body, "query", req->query);
    if (req->search_type && req->search_type[0] != '\0') {
        cJSON_AddStringToObject(body, "search_type", req->search_type);
    }
    if (req->top_k > 0) cJSON_AddNumberToObject(body, "top_k", req->top_k);
    if (req->min_score >= 0.0) cJSON_AddNumberToObject(body, "min_score", req->min_score);
    if (req->enable_rerank) cJSON_AddBoolToObject(body, "enable_rerank", true);
    if (req->document_ids && req->document_id_count > 0) {
        cJSON *doc_arr = cJSON_CreateArray();
        for (size_t i = 0; i < req->document_id_count; i++) {
            cJSON_AddItemToArray(doc_arr, cJSON_CreateString(req->document_ids[i]));
        }
        cJSON_AddItemToObject(body, "document_ids", doc_arr);
    }
    char *json_str = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    struct memory_buf buf;
    coze_error_t err = make_http_request(req->api_base, req->api_token, "/v1/datasets/retrieve", "POST", json_str, &buf, &resp->response);
    free(json_str);
    if (err != COZE_OK) return err;
    err = parse_generic_json_response(buf.data, resp);
    free(buf.data);
    return err;
}
