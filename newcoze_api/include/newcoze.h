#ifndef NEWCOZE_H
#define NEWCOZE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NEWCOZE_SDK_VERSION "1.0.0"

/*
 * The SDK does not embed any endpoint: every request struct carries an
 * `api_base` field which is required. When it is NULL or empty the call fails
 * with NEWCOZE_ERROR_INVALID_PARAM.
 */

typedef enum {
    NEWCOZE_OK = 0,
    NEWCOZE_ERROR_INVALID_PARAM,  /* 1: local parameter validation failed; response msg is filled */
    NEWCOZE_ERROR_NETWORK,        /* 2: network / transport failure */
    NEWCOZE_ERROR_API,            /* 3: pre-stream non-2xx HTTP status or API business error envelope */
    NEWCOZE_ERROR_MEMORY,         /* 4: allocation failure */
    /* Returned by streaming functions when an SSE "Error" (workflows) or "error" (chat) event is
     * received during a stream. The user callback has already been invoked for the event before the
     * stream is aborted; response code/msg carry error_code/error_message (or code/msg for chat). */
    NEWCOZE_ERR_STREAM_FAILED     /* 5: in-stream SSE Error event */
} newcoze_error_t;

typedef struct {
    const char *logid;
    /* Non-zero on failure: business/HTTP code for API envelopes, HTTP-like 400 code for local
     * parameter errors, or the event error_code (falling back to NEWCOZE_ERR_STREAM_FAILED)
     * for NEWCOZE_ERR_STREAM_FAILED. 0 on success. */
    int code;
    /* Error description, non-NULL and non-empty whenever the call fails locally with
     * NEWCOZE_ERROR_INVALID_PARAM or with an API / stream error message. */
    const char *msg;
} newcoze_response_t;

typedef struct {
    int input_count;
    int output_count;
    int token_count;
} newcoze_usage_t;

typedef struct {
    const char *event_id;
    int type;
    const char *data;
} newcoze_interrupt_data_t;

/* Workflow SSE event types */
#define NEWCOZE_WORKFLOW_EVENT_TYPE_MESSAGE "Message"
#define NEWCOZE_WORKFLOW_EVENT_TYPE_ERROR "Error"
#define NEWCOZE_WORKFLOW_EVENT_TYPE_DONE "Done"
#define NEWCOZE_WORKFLOW_EVENT_TYPE_INTERRUPT "Interrupt"

/* ChatFlow SSE event types */
#define NEWCOZE_CHAT_EVENT_CREATED "conversation.chat.created"
#define NEWCOZE_CHAT_EVENT_IN_PROGRESS "conversation.chat.in_progress"
#define NEWCOZE_CHAT_EVENT_MESSAGE_DELTA "conversation.message.delta"
#define NEWCOZE_CHAT_EVENT_MESSAGE_COMPLETED "conversation.message.completed"
#define NEWCOZE_CHAT_EVENT_REQUIRES_ACTION "conversation.chat.requires_action"
#define NEWCOZE_CHAT_EVENT_COMPLETED "conversation.chat.completed"
#define NEWCOZE_CHAT_EVENT_FAILED "conversation.chat.failed"
#define NEWCOZE_CHAT_EVENT_ERROR "error"
#define NEWCOZE_CHAT_EVENT_DONE "done"

/* Generic JSON response for discovery / retrieval endpoints.
 * Outer code/msg and inner response.code/response.msg are kept synchronized (both deep-allocated
 * separately and released by newcoze_free_json_response). */
typedef struct {
    int code;
    const char *msg;
    const char *raw_data_json;
    newcoze_response_t response;
} newcoze_json_response_t;

/* 1. GET /v1/workflows */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_mode;  /* optional: "workflow" | "chatflow" */
    int page_num;               /* optional, default 1 */
    int page_size;              /* optional, default 20 */
} newcoze_workflows_list_request_t;

/* 2. GET /v1/workflows/:workflow_id */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_id;
    bool include_input_output;
    bool is_debug;
} newcoze_workflows_retrieve_request_t;

/* 3. POST /v1/workflows/run & 4. POST /v1/workflows/stream_run */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_id;
    const char *parameters_json;  /* optional JSON object string */
    bool is_async;
    const char *workflow_version; /* optional */
} newcoze_workflows_runs_create_request_t;

typedef struct {
    int code;
    const char *msg;
    const char *data;
    const char *execute_id;
    const char *debug_url;
    newcoze_usage_t usage;
    newcoze_interrupt_data_t interrupt_data;
    newcoze_response_t response;
} newcoze_workflows_runs_create_response_t;

typedef struct {
    const char *id;
    const char *event;
    const char *data_json;
} newcoze_sse_event_t;

typedef void (*newcoze_sse_callback_t)(const newcoze_sse_event_t *event, void *user_data);

/* 5. POST /v1/workflows/resume & 6. POST /v1/workflows/stream_resume */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_id;
    const char *event_id;
    const char *resume_data;
    int interrupt_type;
} newcoze_workflows_runs_resume_request_t;

/* 7. GET /v1/workflows/:workflow_id/run_histories/:execute_id */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_id;
    const char *execute_id;
} newcoze_workflows_runs_history_request_t;

/* 8. POST /v1/workflows/chat */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *workflow_id;
    const char *message_content;         /* required */
    const char *message_content_type;    /* optional, default "text" */
    const char *conversation_id;         /* optional */
    const char *parameters_json;         /* optional JSON object string */
    const char *workflow_version;        /* optional */
    const char *suggest_reply_info_json; /* optional JSON object string */
    const char *meta_data_json;          /* optional JSON object string (message.meta_data) */
} newcoze_workflows_chat_stream_request_t;

/* 9. POST /v1/workflows/chat/clear */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *conversation_id;
    const char *workflow_id; /* optional */
} newcoze_workflows_chat_clear_request_t;

typedef struct {
    int code;
    const char *msg;
    const char *id; /* new section_id */
    const char *conversation_id;
    const char *workflow_id;
    newcoze_response_t response;
} newcoze_workflows_chat_clear_response_t;

/* 10. GET /v1/datasets */
typedef struct {
    const char *api_token;
    const char *api_base; /* required: the SDK embeds no endpoint */
    const char *name; /* optional */
    int page_num;     /* optional, default 1 */
    int page_size;    /* optional, default 20 */
} newcoze_datasets_list_request_t;

/* 11. POST /v1/datasets/retrieval (Dify External Knowledge API + Version) */
typedef struct {
    const char *api_token;
    const char *api_base;       /* required: the SDK embeds no endpoint */
    const char *knowledge_id;   /* required: numeric ID or "<id>@<version>" */
    const char *version;        /* optional: NULL or "" (defaults to latest); "latest", "vX.Y.Z", or "external" */
    const char *query;          /* required */
    const char *search_type;    /* optional: "hybrid" | "semantic" | "full_text" */
    int top_k;                  /* <= 0 to omit (server default 5, max 50) */
    double score_threshold;     /* < 0 to omit (server default 0.0) */
    bool enable_rerank;
} newcoze_datasets_retrieve_request_t;

/* 12. GET /v1/datasets/{dataset_id}/versions */
typedef struct {
    const char *api_token;
    const char *api_base;    /* required */
    const char *dataset_id;  /* required, digits only */
    int page_num;            /* optional, default 1 */
    int page_size;           /* optional, default 20 */
} newcoze_datasets_versions_request_t;

/*
 * Return-value contract for all API functions below:
 * - Return NEWCOZE_OK (0) only on success.
 * - Any non-NEWCOZE_OK return value means failure, including:
 *     - NEWCOZE_ERROR_INVALID_PARAM for local parameter validation failures: both the response
 *       out struct's msg (and inner response.msg where present) and newcoze_last_error() contain
 *       a clear non-empty explanation such as "workflow_id must not be NULL or empty".
 *     - NEWCOZE_ERROR_API / NEWCOZE_ERROR_NETWORK for pre-stream HTTP or transport failures:
 *       streaming functions also parse JSON error envelopes into response code/msg/logid.
 *     - NEWCOZE_ERR_STREAM_FAILED for in-stream SSE Error/error events after user callback dispatch.
 * - Always release response allocations with the matching newcoze_free_* helper; streaming
 *   newcoze_response_t uses newcoze_free_response_header.
 */

/* Last error message of the most recent call (never returns NULL). */
const char *newcoze_last_error(void);

/* API Functions (12 endpoints) */
newcoze_error_t newcoze_workflows_list(
    const newcoze_workflows_list_request_t *req,
    newcoze_json_response_t *resp);

newcoze_error_t newcoze_workflows_retrieve(
    const newcoze_workflows_retrieve_request_t *req,
    newcoze_json_response_t *resp);

newcoze_error_t newcoze_workflows_runs_create(
    const newcoze_workflows_runs_create_request_t *req,
    newcoze_workflows_runs_create_response_t *resp);

newcoze_error_t newcoze_workflows_runs_stream(
    const newcoze_workflows_runs_create_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp);

newcoze_error_t newcoze_workflows_runs_resume(
    const newcoze_workflows_runs_resume_request_t *req,
    newcoze_workflows_runs_create_response_t *resp);

newcoze_error_t newcoze_workflows_runs_stream_resume(
    const newcoze_workflows_runs_resume_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp);

newcoze_error_t newcoze_workflows_runs_history(
    const newcoze_workflows_runs_history_request_t *req,
    newcoze_json_response_t *resp);

newcoze_error_t newcoze_workflows_chat_stream(
    const newcoze_workflows_chat_stream_request_t *req,
    newcoze_sse_callback_t callback,
    void *user_data,
    newcoze_response_t *resp);

newcoze_error_t newcoze_workflows_chat_clear(
    const newcoze_workflows_chat_clear_request_t *req,
    newcoze_workflows_chat_clear_response_t *resp);

newcoze_error_t newcoze_datasets_list(
    const newcoze_datasets_list_request_t *req,
    newcoze_json_response_t *resp);

newcoze_error_t newcoze_datasets_retrieve(
    const newcoze_datasets_retrieve_request_t *req,
    newcoze_json_response_t *resp);

newcoze_error_t newcoze_datasets_versions(
    const newcoze_datasets_versions_request_t *req,
    newcoze_json_response_t *resp);

/* Memory cleanup helpers */
void newcoze_free_response_header(newcoze_response_t *resp);
void newcoze_free_json_response(newcoze_json_response_t *resp);
void newcoze_free_workflows_runs_create_response(newcoze_workflows_runs_create_response_t *resp);
void newcoze_free_workflows_chat_clear_response(newcoze_workflows_chat_clear_response_t *resp);

#ifdef __cplusplus
}
#endif

#endif /* NEWCOZE_H */
