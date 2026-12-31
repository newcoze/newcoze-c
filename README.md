# Newcoze C SDK

C SDK aligned 1:1 with the Newcoze OpenAPI v1 specification (`newcoze/docs/openapi.md`).

## Build

The SDK needs `libcurl` and [cJSON](https://github.com/DaveGamble/cJSON) (a git submodule
under `external/cJSON`).

```bash
git submodule update --init --recursive
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Authentication

Only space-bound API Key authentication is supported. The SDK does not embed any endpoint:
every request struct carries an `api_base` field which is required. When it is `NULL` or
empty the call fails with `NEWCOZE_ERROR_INVALID_PARAM`.

```c
#include "newcoze.h"

newcoze_workflows_runs_create_request_t req = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base  = getenv("NEWCOZE_API_BASE"),
    .workflow_id = getenv("NEWCOZE_WORKFLOW_ID"),
    .parameters_json = "{\"input\":\"hello\"}",
};
```

## Supported Endpoints (12)

| Endpoint | Function |
|---|---|
| `GET /v1/workflows` | `newcoze_workflows_list` |
| `GET /v1/workflows/:workflow_id` | `newcoze_workflows_retrieve` |
| `POST /v1/workflows/run` | `newcoze_workflows_runs_create` |
| `POST /v1/workflows/stream_run` | `newcoze_workflows_runs_stream` |
| `POST /v1/workflows/resume` | `newcoze_workflows_runs_resume` |
| `POST /v1/workflows/stream_resume` | `newcoze_workflows_runs_stream_resume` |
| `GET /v1/workflows/:workflow_id/run_histories/:execute_id` | `newcoze_workflows_runs_history` |
| `POST /v1/workflows/chat` | `newcoze_workflows_chat_stream` |
| `POST /v1/workflows/chat/clear` | `newcoze_workflows_chat_clear` |
| `GET /v1/datasets` | `newcoze_datasets_list` |
| `POST /v1/datasets/retrieval` | `newcoze_datasets_retrieve` |
| `GET /v1/datasets/:dataset_id/versions` | `newcoze_datasets_versions` |

External CMake projects embedding this SDK only need:

```cmake
add_subdirectory(path/to/newcoze-c)
target_link_libraries(your_app PRIVATE newcoze_api)
```

`newcoze_api` publicly links `cjson` and `CURL::libcurl`, so consumers do not need to declare
extra cJSON libraries or link directories.

## Streaming

Streaming endpoints take a callback that receives one `newcoze_sse_event_t` per SSE block.
A non-`NEWCOZE_OK` return value always means failure, **including in-stream node errors**:
when the stream carries an SSE `Error` event (`event: Error` for workflows or `event: error`
for chat), the SDK first invokes your callback with that event (nothing is lost), then aborts
the remaining stream and returns `NEWCOZE_ERR_STREAM_FAILED`. `resp->code` and `resp->msg` are
filled with `error_code`/`error_message` (or `code`/`msg` for chat) and `resp->logid` holds the log ID.
If the request fails **before** the stream starts (non-2xx HTTP status), the function returns
`NEWCOZE_ERROR_API` and fills `resp->code`, `resp->msg` and `resp->logid` from the JSON error body.

```c
static void on_event(const newcoze_sse_event_t *ev, void *user_data) {
    printf("[SSE] id=%s event=%s data=%s\n", ev->id, ev->event, ev->data_json);
}

newcoze_response_t resp;
newcoze_error_t err = newcoze_workflows_runs_stream(&req, on_event, NULL, &resp);
newcoze_free_response_header(&resp);
```

## Error Handling

`newcoze_error_t` reports failures (`NEWCOZE_OK` = 0 means success; anything else is a failure):
`NEWCOZE_ERROR_INVALID_PARAM` (local parameter validation), `NEWCOZE_ERROR_NETWORK` (transport),
`NEWCOZE_ERROR_API` (HTTP / business error envelope), `NEWCOZE_ERROR_MEMORY`, and
`NEWCOZE_ERR_STREAM_FAILED` (in-stream SSE Error event).

When the server answers with a JSON error envelope, the `code` / `msg` fields of the response struct
are filled in — for `newcoze_json_response_t` both the outer `code`/`msg` and the nested
`response.code`/`response.msg` are populated consistently and each is released by
`newcoze_free_json_response`.

Local parameter validation failures also populate `resp->msg` (and `resp->response.msg` where
present) with a clear message such as `"workflow_id must not be NULL or empty"` and set
`newcoze_last_error()` (always non-NULL), so callers can inspect either the response `msg` or
`newcoze_last_error()` to learn why the call failed.

```c
if (err != NEWCOZE_OK) {
    fprintf(stderr, "failed: err=%d code=%d msg=%s\n", err, resp.code, resp.msg);
}
```

## Memory

Every response owns heap allocations; release them with the matching helper:

| Response | Helper |
|---|---|
| `newcoze_response_t` | `newcoze_free_response_header` |
| `newcoze_json_response_t` | `newcoze_free_json_response` |
| `newcoze_workflows_runs_create_response_t` | `newcoze_free_workflows_runs_create_response` |
| `newcoze_workflows_chat_clear_response_t` | `newcoze_free_workflows_chat_clear_response` |

## Examples

Runnable examples live under [`newcoze_api/examples/`](./newcoze_api/examples); they read
`NEWCOZE_API_BASE` and `NEWCOZE_API_TOKEN` from the environment.

## Knowledge Retrieval Example

`version` is optional (`"latest"` by default, or a released `"vX.Y.Z"` selector; `"draft"` is rejected by OpenAPI):

```c
newcoze_datasets_retrieve_request_t req = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base  = getenv("NEWCOZE_API_BASE"),
    .knowledge_id = "1000001",
    .version = "latest",
    .query = "hello",
    .search_type = "hybrid",
    .top_k = 5,
    .score_threshold = -1, /* omit -> server default 0 */
};
newcoze_json_response_t resp = {0};
newcoze_datasets_retrieve(&req, &resp);
newcoze_free_json_response(&resp);

newcoze_datasets_versions_request_t vreq = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base  = getenv("NEWCOZE_API_BASE"),
    .dataset_id = "1000001",
    .page_num = 1,
    .page_size = 20,
};
newcoze_json_response_t vresp = {0};
newcoze_datasets_versions(&vreq, &vresp);
newcoze_free_json_response(&vresp);
```
