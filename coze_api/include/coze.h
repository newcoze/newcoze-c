#ifndef COZE_H
#define COZE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    COZE_OK = 0,
    COZE_ERROR_INVALID_PARAM,
    COZE_ERROR_NETWORK,
    COZE_ERROR_API,
    COZE_ERROR_MEMORY
} coze_error_t;

typedef struct {
    const char *logid;
} coze_response_t;

typedef struct {
    int input_count;
    int output_count;
    int token_count;
} coze_usage_t;

typedef struct {
    const char *event_id;
    int type;
    const char *data;
} coze_interrupt_data_t;

/* Workflow SSE event types */
#define COZE_WORKFLOW_EVENT_TYPE_MESSAGE "Message"
#define COZE_WORKFLOW_EVENT_TYPE_ERROR "Error"
#define COZE_WORKFLOW_EVENT_TYPE_DONE "Done"
#define COZE_WORKFLOW_EVENT_TYPE_INTERRUPT "Interrupt"

/* ChatFlow SSE event types */
#define COZE_CHAT_EVENT_CREATED "conversation.chat.created"
#define COZE_CHAT_EVENT_IN_PROGRESS "conversation.chat.in_progress"
#define COZE_CHAT_EVENT_MESSAGE_DELTA "conversation.message.delta"
#define COZE_CHAT_EVENT_MESSAGE_COMPLETED "conversation.message.completed"
#define COZE_CHAT_EVENT_REQUIRES_ACTION "conversation.chat.requires_action"
#define COZE_CHAT_EVENT_COMPLETED "conversation.chat.completed"
#define COZE_CHAT_EVENT_FAILED "conversation.chat.failed"
#define COZE_CHAT_EVENT_ERROR "error"
#define COZE_CHAT_EVENT_DONE "done"

/* Generic JSON response for discovery / retrieval endpoints */
typedef struct {
    int code;
    const char *msg;
    const char *raw_data_json;
    coze_response_t response;
} coze_json_response_t;

/* 1. GET /v1/workflows */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_mode;  /* optional: "workflow" | "chatflow" */
    const char *publish_status; /* optional: "published_online" | "unpublished_draft" | "all" */
    int page_num;               /* optional, default 1 */
    int page_size;              /* optional, default 20 */
} coze_workflows_list_request_t;

/* 2. GET /v1/workflows/:workflow_id */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_id;
    bool include_input_output;
    bool is_debug;
} coze_workflows_retrieve_request_t;

/* 3. POST /v1/workflows/run & 4. POST /v1/workflows/stream_run */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_id;
    const char *parameters_json;  /* optional JSON object string */
    bool is_async;
    const char *workflow_version; /* optional */
} coze_workflows_runs_create_request_t;

typedef struct {
    int code;
    const char *msg;
    const char *data;
    const char *execute_id;
    const char *debug_url;
    coze_usage_t usage;
    coze_interrupt_data_t interrupt_data;
    coze_response_t response;
} coze_workflows_runs_create_response_t;

typedef struct {
    const char *id;
    const char *event;
    const char *data_json;
} coze_sse_event_t;

typedef void (*coze_sse_callback_t)(const coze_sse_event_t *event, void *user_data);

/* 5. POST /v1/workflows/resume & 6. POST /v1/workflows/stream_resume */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_id;
    const char *event_id;
    const char *resume_data;
    int interrupt_type;
} coze_workflows_runs_resume_request_t;

/* 7. GET /v1/workflows/:workflow_id/run_histories/:execute_id */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_id;
    const char *execute_id;
} coze_workflows_runs_history_request_t;

/* 8. POST /v1/workflows/chat */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *workflow_id;
    const char *message_content;      /* required */
    const char *message_content_type; /* optional, default "text" */
    const char *conversation_id;      /* optional */
    const char *parameters_json;      /* optional JSON object string */
    const char *workflow_version;     /* optional */
} coze_workflows_chat_stream_request_t;

/* 9. POST /v1/workflows/chat/clear */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *conversation_id;
    const char *workflow_id; /* optional */
} coze_workflows_chat_clear_request_t;

typedef struct {
    int code;
    const char *msg;
    const char *id; /* new section_id */
    const char *conversation_id;
    const char *workflow_id;
    coze_response_t response;
} coze_workflows_chat_clear_response_t;

/* 10. GET /v1/datasets */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char *name; /* optional */
    int format_type;  /* -1 to omit; 0=text, 1=table, 2=image */
    int page_num;     /* optional, default 1 */
    int page_size;    /* optional, default 20 */
} coze_datasets_list_request_t;

/* 11. POST /v1/datasets/retrieve */
typedef struct {
    const char *api_token;
    const char *api_base;
    const char **dataset_ids;
    size_t dataset_id_count;
    const char *query;
    const char *search_type; /* optional: "semantic" | "full_text" | "hybrid" */
    int top_k;               /* <= 0 to omit */
    double min_score;        /* < 0 to omit */
    bool enable_rerank;
    const char **document_ids;
    size_t document_id_count;
} coze_datasets_retrieve_request_t;

/* API Functions (11 endpoints) */
coze_error_t coze_workflows_list(
    const coze_workflows_list_request_t *req,
    coze_json_response_t *resp);

coze_error_t coze_workflows_retrieve(
    const coze_workflows_retrieve_request_t *req,
    coze_json_response_t *resp);

coze_error_t coze_workflows_runs_create(
    const coze_workflows_runs_create_request_t *req,
    coze_workflows_runs_create_response_t *resp);

coze_error_t coze_workflows_runs_stream(
    const coze_workflows_runs_create_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp);

coze_error_t coze_workflows_runs_resume(
    const coze_workflows_runs_resume_request_t *req,
    coze_workflows_runs_create_response_t *resp);

coze_error_t coze_workflows_runs_stream_resume(
    const coze_workflows_runs_resume_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp);

coze_error_t coze_workflows_runs_history(
    const coze_workflows_runs_history_request_t *req,
    coze_json_response_t *resp);

coze_error_t coze_workflows_chat_stream(
    const coze_workflows_chat_stream_request_t *req,
    coze_sse_callback_t callback,
    void *user_data,
    coze_response_t *resp);

coze_error_t coze_workflows_chat_clear(
    const coze_workflows_chat_clear_request_t *req,
    coze_workflows_chat_clear_response_t *resp);

coze_error_t coze_datasets_list(
    const coze_datasets_list_request_t *req,
    coze_json_response_t *resp);

coze_error_t coze_datasets_retrieve(
    const coze_datasets_retrieve_request_t *req,
    coze_json_response_t *resp);

/* Memory cleanup helpers */
void coze_free_response_header(coze_response_t *resp);
void coze_free_json_response(coze_json_response_t *resp);
void coze_free_workflows_runs_create_response(coze_workflows_runs_create_response_t *resp);
void coze_free_workflows_chat_clear_response(coze_workflows_chat_clear_response_t *resp);

#ifdef __cplusplus
}
#endif

#endif /* COZE_H */
