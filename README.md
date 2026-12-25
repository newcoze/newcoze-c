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
| `POST /v1/datasets/retrieve` | `newcoze_datasets_retrieve` |
| `GET /v1/datasets/:dataset_id/versions` | `newcoze_datasets_versions` |

## Streaming

Streaming endpoints take a callback that receives one `newcoze_sse_event_t` per SSE block:

```c
static void on_event(const newcoze_sse_event_t *ev, void *user_data) {
    printf("[SSE] id=%s event=%s data=%s\n", ev->id, ev->event, ev->data_json);
}

newcoze_response_t resp;
newcoze_error_t err = newcoze_workflows_runs_stream(&req, on_event, NULL, &resp);
newcoze_free_response_header(&resp);
```

## Error Handling

`newcoze_error_t` reports transport level failures. When the server answers with a JSON
error envelope, the `code` / `msg` fields of the response struct are filled in as well.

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
newcoze_dataset_ref_t refs[] = {
    {.dataset_id = "1000001", .version = "latest"},
};
newcoze_datasets_retrieve_request_t req = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base  = getenv("NEWCOZE_API_BASE"),
    .datasets = refs,
    .dataset_count = 1,
    .query = "hello",
    .search_type = "hybrid",
    .top_k = 5,
    .min_score = -1, /* omit -> server default 0 */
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
