# Newcoze C SDK

Official C client for the **Newcoze OpenAPI v1** (`/v1/*`): workflows, chatflows, and knowledge datasets.

- Language standard: **C99** (uses POSIX `<strings.h>` / `strncasecmp` — target Linux/Unix-like platforms with GCC or Clang)
- Build system: **CMake >= 3.29** (`cmake_minimum_required(VERSION 3.29)`)
- HTTP / SSE: **libcurl** (`find_package(CURL REQUIRED)`)
- JSON: **cJSON**, included as a **Git submodule** under `external/cJSON` (`https://github.com/DaveGamble/cJSON`)
- Output artifact: static library **`libnewcoze_api.a`** · Version macro: **`NEWCOZE_SDK_VERSION` = `"1.0.0"`**
- License: **MIT**

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

- Repository: <https://github.com/newcoze/newcoze-c> (default branch `main`, no Git tags, **not in any package registry** — no official vcpkg/Conan package)
- Official documentation (planned domain `docs.newcoze.com`, hosted on Cloudflare Pages once deployed — **not live yet**):
  - Quickstart: [English](https://docs.newcoze.com/en/sdk/c/quickstart) | [中文](https://docs.newcoze.com/sdk/c/quickstart)
  - SDK overview: [English](https://docs.newcoze.com/en/sdk/c/) | [中文](https://docs.newcoze.com/sdk/c/)
  - Topics (English — drop `/en` for Chinese): [Workflows](https://docs.newcoze.com/en/sdk/c/workflows) · [Chatflows](https://docs.newcoze.com/en/sdk/c/chatflows) · [Datasets](https://docs.newcoze.com/en/sdk/c/datasets) · [Errors](https://docs.newcoze.com/en/sdk/c/errors)
  - Server deployment: [Installation (English)](https://docs.newcoze.com/en/guide/installation) | [安装部署 (中文)](https://docs.newcoze.com/guide/installation)

All C snippets below have been compiled on Linux with GCC 14, CMake 3.31, and libcurl 8.14 under `-Wall -Wextra -Werror` and verified against a live Newcoze server (also tested clean under AddressSanitizer).

## Dependencies

| Dependency | Requirement / install commands |
| --- | --- |
| C compiler | C99 support — GCC / Clang on Linux or Unix-like systems |
| CMake | **>= 3.29** |
| libcurl dev package | Debian/Ubuntu: `sudo apt install libcurl4-openssl-dev` (or `libcurl4-gnutls-dev`); Fedora/RHEL: `sudo dnf install libcurl-devel`; macOS: `brew install curl` |
| Git | Required to fetch the `external/cJSON` submodule |

## Clone and Initialize the cJSON Submodule

> **`external/cJSON` is a Git submodule, and CMake does NOT download it for you.** CMake compiles `external/cJSON/cJSON.c` directly into a static `cjson` target (no FetchContent, no configure-time network download). If you clone without submodules, `external/cJSON/cJSON.c` and `cJSON.h` will be missing and the build will fail.

Use a recursive clone (or init submodules after a plain clone):

```bash
# Recommended: clone including submodules in one step
git clone --recursive https://github.com/newcoze/newcoze-c.git
cd newcoze-c

# If you already did a plain `git clone`, run this inside the repo:
# git submodule update --init --recursive
```

Verify that `external/cJSON/cJSON.c` and `external/cJSON/cJSON.h` exist before building.

## Build and Integrate

Header to include in your code: `#include "newcoze.h"` (located in `newcoze_api/include/newcoze.h`). When linking the SDK target, `newcoze_api/include` and `external/cJSON` are added to your include path automatically (and on install, `<prefix>/include` contains both `newcoze.h` and `cJSON.h`).

### Option A: `add_subdirectory` (Recommended for Source Integration)

In your application's `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.29)
project(my_newcoze_app C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Optional but recommended when embedding as a subproject:
# SDK option NEWCOZE_BUILD_EXAMPLES defaults to ON; turn it OFF to skip building bundled examples.
set(NEWCOZE_BUILD_EXAMPLES OFF CACHE BOOL "Build Newcoze examples" FORCE)

# Point this to the cloned newcoze-c repository root
add_subdirectory(path/to/newcoze-c)

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE newcoze_api)
```

Facts about the `newcoze_api` target:
- It is a `STATIC` library target built with `POSITION_INDEPENDENT_CODE`.
- It links **`cjson` and `CURL::libcurl` as `PUBLIC` dependencies** — linking `newcoze_api` alone gives your executable both libraries and both include directories automatically.
- If your super-project already defines a target named `cjson`, the SDK reuses it instead of creating a duplicate target.

### Option B: Install Then `find_package`

Build and install the SDK:

```bash
cmake -S path/to/newcoze-c -B build -DCMAKE_BUILD_TYPE=Release \
  -DNEWCOZE_BUILD_EXAMPLES=OFF \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local/newcoze-c"
cmake --build build -j
cmake --install build
```

Default installed layout (when the SDK builds its own `cjson`):

- `lib/libnewcoze_api.a` and `lib/libcjson.a`
- `include/newcoze.h` and `include/cJSON.h`
- `lib/cmake/newcoze_api/newcoze_apiConfig.cmake` and `newcoze_apiTargets.cmake`

In your consumer project's `CMakeLists.txt`, use `find_package` and link the exported target **`newcoze::newcoze_api`** (note the `newcoze::` namespace — bare `newcoze_api` is the in-tree target name for `add_subdirectory`, while `newcoze::newcoze_api` is the installed export):

```cmake
cmake_minimum_required(VERSION 3.29)
project(my_newcoze_app C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(newcoze_api CONFIG REQUIRED)

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE newcoze::newcoze_api)
```

Configure with `CMAKE_PREFIX_PATH` pointing to your install prefix:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH="$HOME/.local/newcoze-c"
cmake --build build -j
```

`newcoze_apiConfig.cmake` runs `find_dependency(CURL)` automatically and includes `newcoze_apiTargets.cmake`, so you do not need to call `find_package(CURL)` yourself.

## Scope, API Keys, and Common Conventions

### OpenAPI Scope (12 endpoints only)

- Covers **all 12 `/v1/*` OpenAPI endpoints** via `Authorization: Bearer sk-...`. Does **not** cover Studio's internal `/api/*` session-cookie endpoints (creating/publishing workflows, uploading documents, workspace admin, MCP/Skills admin). Use the console for those.
- Only **published** workflows/chatflows (unpublished drafts return HTTP 400) and **enabled, published** datasets can be accessed (`version` `"draft"` is rejected locally).

| Scope | C functions covered |
| --- | --- |
| `workflows:read` | `newcoze_workflows_list`, `newcoze_workflows_retrieve`, `newcoze_workflows_runs_history` |
| `workflows:run` | `newcoze_workflows_runs_create`, `newcoze_workflows_runs_stream`, `newcoze_workflows_runs_resume`, `newcoze_workflows_runs_stream_resume`, `newcoze_workflows_chat_stream`, `newcoze_workflows_chat_clear` |
| `datasets:read` | `newcoze_datasets_list`, `newcoze_datasets_versions` (**does NOT include retrieval**) |
| `datasets:retrieve` | `newcoze_datasets_retrieve` (**separate scope** — a key with only `datasets:read` returns `NEWCOZE_ERROR_API` (`3`) with `code = 403`) |
| `"*"` | All of the above |

> Note: The current Admin Console create-key dialog omits a scope selector, so keys created there default to `["*"]`. For restricted least-privilege keys, create them through the admin API with explicit `scopes`.

### Environment Variables

```bash
export NEWCOZE_API_TOKEN="sk-your-api-key"
export NEWCOZE_API_BASE="http://localhost:8888"   # Root URL — do NOT append /v1; trailing "/" is stripped
```

SDK never reads env vars internally — pass them via `.api_token` and `.api_base` (reading `getenv(...)` in your code is the common pattern). Production `sk-` keys must keep `.is_debug = false` (debug mode with `sk-` returns HTTP 403).

### Client Model: Stateless Functions, Explicit Memory Ownership

- **No client object, no global init/cleanup needed**: There is no `newcoze_client` handle and no `newcoze_init()` / `newcoze_cleanup()`. Each API call performs `curl_easy_init()` and `curl_easy_cleanup()` internally.
  - Single-threaded programs: call functions directly (libcurl initializes itself on first `curl_easy_init()`).
  - **Multithreaded programs**: call libcurl global init once on the main thread **before** spawning worker threads, and clean up after all threads finish:

    ```c
    #include <curl/curl.h>

    int main(void) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        /* spawn threads and call newcoze_* functions */
        curl_global_cleanup();
        return 0;
    }
    ```

- **Every request struct requires `.api_token` and `.api_base`**: If either is `NULL` or `""`, the call makes **no network request** and returns `NEWCOZE_ERROR_INVALID_PARAM` (`1`), filling `resp.code = 400` and `resp.msg` (e.g. `"api_token must not be NULL or empty"`). Both `req` and `resp` pointers must be non-NULL too.
- **Always use the matching `newcoze_free_*` function**: Response strings are heap-allocated and owned by the response struct. Never call `free()` directly on struct fields. Call the matching free helper on **both success and error paths** (it is safe on local-validation failures too, and zeroes the struct). Separately, call `cJSON_Delete()` on `cJSON *` trees you create via `cJSON_Parse`.
- **Check `err == NEWCOZE_OK`, not HTTP status**: `newcoze_error_t` return value is the authoritative result (`NEWCOZE_OK` = `0` is the only success). Always print messages safely with `resp.msg ? resp.msg : ""` (successful stream responses have `resp.msg == NULL`).
- **`newcoze_last_error()`**: Returns the most recent call's thread-local error string (`const char *`, **never returns NULL** — `""` on success/initial state).

### Where `code`, `msg`, and `logid` Live by Response Type

| Response struct | Used by | `code` / `msg` | `logid` location |
| --- | --- | --- | --- |
| `newcoze_response_t` | 3 stream functions (`runs_stream`, `runs_stream_resume`, `chat_stream`) | `resp.code`, `resp.msg` | `resp.logid` |
| `newcoze_json_response_t` | `workflows_list`, `workflows_retrieve`, `runs_history`, `datasets_list`, `datasets_retrieve`, `datasets_versions` | `resp.code`, `resp.msg` (synced with inner `response`) | **`resp.response.logid`** (no outer `logid` field!) |
| `newcoze_workflows_runs_create_response_t` | `runs_create`, `runs_resume` | `resp.code`, `resp.msg` (synced with `response`) | **`resp.response.logid`** |
| `newcoze_workflows_chat_clear_response_t` | `chat_clear` | `resp.code`, `resp.msg` (synced with `response`) | `resp.response.logid` |

## Quickstart — List Workflows

Save as `main.c` in an `add_subdirectory` project (with `target_link_libraries(my_app PRIVATE newcoze_api)`):

```c
#include <stdio.h>
#include <stdlib.h>

#include "newcoze.h"
#include "cJSON.h"

int main(void) {
    const char *token = getenv("NEWCOZE_API_TOKEN");
    const char *base = getenv("NEWCOZE_API_BASE");
    if (!token || !base) {
        fprintf(stderr, "Please set NEWCOZE_API_TOKEN and NEWCOZE_API_BASE\n");
        return 1;
    }

    newcoze_workflows_list_request_t req = {
        .api_token = token,
        .api_base = base,
        .workflow_mode = "workflow", /* "workflow", "chatflow", or NULL/"" for all */
        .page_num = 1,
        .page_size = 20,
    };
    newcoze_json_response_t resp;
    newcoze_error_t err = newcoze_workflows_list(&req, &resp);

    if (err != NEWCOZE_OK) {
        fprintf(stderr, "list failed: err=%d code=%d msg=%s\n",
                (int)err, resp.code, resp.msg ? resp.msg : "");
        newcoze_free_json_response(&resp);
        return 1;
    }

    /* For newcoze_json_response_t, raw_data_json holds the inner `data` JSON (here an object with "items"). */
    cJSON *root = cJSON_Parse(resp.raw_data_json);
    if (root) {
        cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "items"); /* key is "items", not "workflows" */
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, items) {
            cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "workflow_id");
            cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "workflow_name");
            if (cJSON_IsString(id) && cJSON_IsString(name)) {
                printf("id=%s name=%s\n", id->valuestring, name->valuestring);
            }
        }
        cJSON_Delete(root); /* free the cJSON tree you parsed */
    }

    newcoze_free_json_response(&resp); /* always release SDK response memory */
    return 0;
}
```

Build and run:

```bash
export NEWCOZE_API_TOKEN="sk-your-api-key"
export NEWCOZE_API_BASE="http://localhost:8888"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/my_app
```

### Two Response Parsing Styles

1. **`newcoze_json_response_t` functions** (`workflows_list`, `workflows_retrieve`, `runs_history`, `datasets_list`, `datasets_retrieve`, `datasets_versions`): return a generic struct whose `raw_data_json` string holds the JSON payload, which you parse with `cJSON_Parse`.
   - For list/detail/history endpoints, `raw_data_json` is the unwrapped inner **`data`** content: an object containing `"items"` for `workflows_list`, the detail object for `workflows_retrieve`, and **a JSON array** for `runs_history` (always an array, even for one `execute_id`).
   - For `datasets_retrieve`, `raw_data_json` is the **entire flat body** (`{"records": [...], "knowledge_id": ..., "version": ...}`) since retrieval has no `data` wrapper.
2. **Structured run/chat-clear/stream responses**: `runs_create` / `runs_resume` return `newcoze_workflows_runs_create_response_t` (with `resp.data` as a JSON *string* plus `execute_id`, `debug_url`, `usage`, `interrupt_data`), `chat_clear` returns `newcoze_workflows_chat_clear_response_t`, and the 3 stream functions deliver events via callback and write HTTP metadata to `newcoze_response_t`.

## All 12 Functions, Response Structs, and Free Helpers

| HTTP endpoint | C function | Response struct | Free helper | Scope |
| --- | --- | --- | --- | --- |
| `GET /v1/workflows` | `newcoze_workflows_list` | `newcoze_json_response_t` | `newcoze_free_json_response` | `workflows:read` |
| `GET /v1/workflows/{workflow_id}` | `newcoze_workflows_retrieve` | `newcoze_json_response_t` | `newcoze_free_json_response` | `workflows:read` |
| `POST /v1/workflows/run` | `newcoze_workflows_runs_create` | `newcoze_workflows_runs_create_response_t` | `newcoze_free_workflows_runs_create_response` | `workflows:run` |
| `POST /v1/workflows/stream_run` | `newcoze_workflows_runs_stream` | `newcoze_response_t` (+ callback) | `newcoze_free_response_header` | `workflows:run` |
| `POST /v1/workflows/resume` | `newcoze_workflows_runs_resume` | `newcoze_workflows_runs_create_response_t` | `newcoze_free_workflows_runs_create_response` | `workflows:run` |
| `POST /v1/workflows/stream_resume` | `newcoze_workflows_runs_stream_resume` | `newcoze_response_t` (+ callback) | `newcoze_free_response_header` | `workflows:run` |
| `GET /v1/workflows/{workflow_id}/run_histories/{execute_id}` | `newcoze_workflows_runs_history` | `newcoze_json_response_t` | `newcoze_free_json_response` | `workflows:read` |
| `POST /v1/workflows/chat` (SSE) | `newcoze_workflows_chat_stream` | `newcoze_response_t` (+ callback) | `newcoze_free_response_header` | `workflows:run` |
| `POST /v1/workflows/chat/clear` | `newcoze_workflows_chat_clear` | `newcoze_workflows_chat_clear_response_t` | `newcoze_free_workflows_chat_clear_response` | `workflows:run` |
| `GET /v1/datasets` | `newcoze_datasets_list` | `newcoze_json_response_t` | `newcoze_free_json_response` | `datasets:read` |
| `POST /v1/datasets/retrieval` | `newcoze_datasets_retrieve` | `newcoze_json_response_t` | `newcoze_free_json_response` | `datasets:retrieve` |
| `GET /v1/datasets/{dataset_id}/versions` | `newcoze_datasets_versions` | `newcoze_json_response_t` | `newcoze_free_json_response` | `datasets:read` |

All three stream functions take `(const <req_type> *req, newcoze_sse_callback_t callback, void *user_data, newcoze_response_t *resp)`, with `typedef void (*newcoze_sse_callback_t)(const newcoze_sse_event_t *event, void *user_data);` and `newcoze_sse_event_t` fields `id`, `event`, `data_json` (`const char *`, all non-NULL in delivery). Free the output `newcoze_response_t` with `newcoze_free_response_header(&resp)` on both success and failure paths.

## Workflows: Run, Stream, History, and Resume

### Synchronous / Async Run (`newcoze_workflows_runs_create`)

`newcoze_workflows_runs_create_request_t` fields (also used by `runs_stream`, which ignores `is_async`):
- `.api_token`, `.api_base` (required)
- `.workflow_id` (required, non-empty)
- `.parameters_json` (optional JSON object string, e.g. `"{\"query\":\"hello\"}"`; `NULL`/`""` omits `parameters`)
- `.is_async` (`bool`, `runs_create` only: `true` submits background job and returns `execute_id` immediately with `resp.data == NULL`)
- `.workflow_version` (`const char *`, `NULL`/`""` = latest published version)

```c
#include <stdio.h>
#include <stdlib.h>
#include "newcoze.h"
#include "cJSON.h"

int run_workflow_sync(const char *workflow_id, const char *parameters_json) {
    newcoze_workflows_runs_create_request_t req = {
        .api_token = getenv("NEWCOZE_API_TOKEN"),
        .api_base = getenv("NEWCOZE_API_BASE"),
        .workflow_id = workflow_id,
        .parameters_json = parameters_json,
        .is_async = false,
        .workflow_version = NULL,
    };
    newcoze_workflows_runs_create_response_t resp;
    newcoze_error_t err = newcoze_workflows_runs_create(&req, &resp);

    if (err != NEWCOZE_OK) {
        fprintf(stderr, "run failed: err=%d code=%d msg=%s\n",
                (int)err, resp.code, resp.msg ? resp.msg : "");
        newcoze_free_workflows_runs_create_response(&resp);
        return -1;
    }

    /* resp.data is a JSON *string* of End node outputs — parse it again with cJSON_Parse. */
    printf("execute_id=%s data=%s\n", resp.execute_id ? resp.execute_id : "", resp.data ? resp.data : "(null)");
    cJSON *outputs = resp.data ? cJSON_Parse(resp.data) : NULL;
    if (cJSON_IsObject(outputs)) {
        cJSON *tag = cJSON_GetObjectItemCaseSensitive(outputs, "tag");
        if (cJSON_IsString(tag)) {
            printf("tag=%s\n", tag->valuestring);
        }
    }
    cJSON_Delete(outputs); /* cJSON_Delete(NULL) is safe */

    /* resp.interrupt_data is an embedded struct (NOT a pointer): check event_id to detect interruption. */
    if (resp.interrupt_data.event_id != NULL) {
        printf("interrupted! event_id=%s type=%d\n", resp.interrupt_data.event_id, resp.interrupt_data.type);
    }

    newcoze_free_workflows_runs_create_response(&resp);
    return 0;
}
```

### Streaming Run (`newcoze_workflows_runs_stream`)

Event name macros in `newcoze.h` — compare `event->event` with `strcmp`:

| Macro | Value | Notes |
| --- | --- | --- |
| `NEWCOZE_WORKFLOW_EVENT_TYPE_MESSAGE` | `"Message"` | Intermediate or final node output (`content`, `node_title`, `node_is_finish`, etc. in `data_json`) |
| `NEWCOZE_WORKFLOW_EVENT_TYPE_INTERRUPT` | `"Interrupt"` | Execution paused for input (`interrupt_data` in `data_json`) |
| `NEWCOZE_WORKFLOW_EVENT_TYPE_DONE` | `"Done"` | Normal completion — **C callback DOES receive `Done`** (unlike Python SDK) |
| `NEWCOZE_WORKFLOW_EVENT_TYPE_ERROR` | `"Error"` | Stream failure: **callback is invoked first, then SDK aborts and returns `NEWCOZE_ERR_STREAM_FAILED` (5)** (no `Done` after it) |

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "newcoze.h"

static void on_workflow_event(const newcoze_sse_event_t *event, void *user_data) {
    int *message_count = (int *)user_data;

    if (strcmp(event->event, NEWCOZE_WORKFLOW_EVENT_TYPE_MESSAGE) == 0) {
        (*message_count)++;
        printf("Message: %s\n", event->data_json);
    } else if (strcmp(event->event, NEWCOZE_WORKFLOW_EVENT_TYPE_INTERRUPT) == 0) {
        printf("Interrupt: %s\n", event->data_json);
    } else if (strcmp(event->event, NEWCOZE_WORKFLOW_EVENT_TYPE_DONE) == 0) {
        printf("Done: %s\n", event->data_json);
    } else if (strcmp(event->event, NEWCOZE_WORKFLOW_EVENT_TYPE_ERROR) == 0) {
        printf("Stream Error event: %s\n", event->data_json);
    }
}

int run_workflow_stream(const char *workflow_id) {
    newcoze_workflows_runs_create_request_t req = {
        .api_token = getenv("NEWCOZE_API_TOKEN"),
        .api_base = getenv("NEWCOZE_API_BASE"),
        .workflow_id = workflow_id,
        .parameters_json = "{\"query\":\"hello\"}",
        .is_async = false,
        .workflow_version = NULL,
    };
    newcoze_response_t resp;
    int message_count = 0;
    newcoze_error_t err = newcoze_workflows_runs_stream(&req, on_workflow_event, &message_count, &resp);

    if (err != NEWCOZE_OK) {
        fprintf(stderr, "stream failed: err=%d code=%d msg=%s\n",
                (int)err, resp.code, resp.msg ? resp.msg : "");
    }
    newcoze_free_response_header(&resp); /* use newcoze_free_response_header for stream responses */
    return err == NEWCOZE_OK ? 0 : -1;
}
```

### Run History and Resume

- **Run history**: `newcoze_workflows_runs_history(&req, &resp)` takes `newcoze_workflows_runs_history_request_t` (`.api_token`, `.api_base`, `.workflow_id`, `.execute_id` — all required non-empty; URL path includes `{workflow_id}`). Returns `newcoze_json_response_t`; `raw_data_json` is a **JSON array** of records (`execute_status`: `"Running"`/`"Success"`/`"Fail"`/`"Interrupted"`, `input`/`output` JSON strings). Free with `newcoze_free_json_response`.
- **Resume (`resume_data` must be non-NULL string)**: `newcoze_workflows_runs_resume_request_t` has `.api_token`, `.api_base`, `.workflow_id`, `.event_id`, `.resume_data` (pointer must not be NULL — pass a JSON object string such as `"{\"reason\":\"device not charging\"}"` for input nodes, or plain text for question nodes), `.interrupt_type` (`int`, e.g. `5` input node, `2` question node).

```c
/* Synchronous resume */
newcoze_workflows_runs_resume_request_t req = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base = getenv("NEWCOZE_API_BASE"),
    .workflow_id = workflow_id,
    .event_id = interrupt_event_id,         /* from interrupt_data.event_id — copy verbatim */
    .resume_data = "{\"reason\":\"device not charging\"}", /* non-NULL string */
    .interrupt_type = 5,
};
newcoze_workflows_runs_create_response_t resp; /* same response type as runs_create */
newcoze_error_t err = newcoze_workflows_runs_resume(&req, &resp);
/* parse resp.data when err == NEWCOZE_OK ... */
newcoze_free_workflows_runs_create_response(&resp);

/* Streaming resume: same req struct, returns newcoze_response_t */
newcoze_response_t sresp;
err = newcoze_workflows_runs_stream_resume(&req, on_workflow_event, NULL, &sresp);
newcoze_free_response_header(&sresp);
```

## Chatflows (Streaming Only)

`/v1/workflows/chat` is SSE-only, so C exports **only `newcoze_workflows_chat_stream`** (no non-stream chat function). Pass a **published chatflow ID** (`workflow_id`) — a regular workflow ID fails pre-stream with HTTP 400 (`err = NEWCOZE_ERROR_API`, callback never called). Scope required: `workflows:run`.

`newcoze_workflows_chat_stream_request_t` key fields:
- `.api_token`, `.api_base`, `.workflow_id` (chatflow ID, required)
- `.message_content` (required non-empty user text — or JSON array string when `message_content_type` is `"object_string"`)
- `.message_content_type` (`NULL`/`""` defaults to `"text"`)
- `.conversation_id` (`NULL`/`""` on first turn to auto-create; pass previous conversation_id on later turns)
- `.parameters_json` (optional extra Start variables besides auto-injected `USER_INPUT`/`CONVERSATION_ID`), `.workflow_version`, `.suggest_reply_info_json`, `.meta_data_json` (JSON string of string->string pairs, e.g. `"{\"source\":\"c-sdk\"}"`)

Aggregate `conversation.message.delta` (`type == "answer"`) `content` pieces in your callback to build a full answer, and capture `conversation_id` on `NEWCOZE_CHAT_EVENT_CREATED`:

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "newcoze.h"
#include "cJSON.h"

typedef struct {
    char conversation_id[128];
    char answer[8192];
    size_t answer_len;
} chat_state_t;

static void on_chat_event(const newcoze_sse_event_t *event, void *user_data) {
    chat_state_t *st = (chat_state_t *)user_data;

    if (strcmp(event->event, NEWCOZE_CHAT_EVENT_CREATED) == 0) {
        cJSON *root = cJSON_Parse(event->data_json);
        if (root) {
            cJSON *cid = cJSON_GetObjectItemCaseSensitive(root, "conversation_id");
            if (cJSON_IsString(cid)) {
                snprintf(st->conversation_id, sizeof(st->conversation_id), "%s", cid->valuestring);
            }
            cJSON_Delete(root);
        }
    } else if (strcmp(event->event, NEWCOZE_CHAT_EVENT_MESSAGE_DELTA) == 0) {
        cJSON *root = cJSON_Parse(event->data_json);
        if (root) {
            cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
            cJSON *content = cJSON_GetObjectItemCaseSensitive(root, "content");
            if (cJSON_IsString(type) && strcmp(type->valuestring, "answer") == 0 &&
                cJSON_IsString(content)) {
                size_t n = strlen(content->valuestring);
                if (st->answer_len + n < sizeof(st->answer)) {
                    memcpy(st->answer + st->answer_len, content->valuestring, n + 1);
                    st->answer_len += n;
                }
            }
            cJSON_Delete(root);
        }
    }
}

int chat_turn(const char *chatflow_id, const char *text, chat_state_t *st) {
    st->answer[0] = '\0';
    st->answer_len = 0;

    newcoze_workflows_chat_stream_request_t req = {
        .api_token = getenv("NEWCOZE_API_TOKEN"),
        .api_base = getenv("NEWCOZE_API_BASE"),
        .workflow_id = chatflow_id,
        .message_content = text,
        .message_content_type = "text",
        .conversation_id = st->conversation_id[0] ? st->conversation_id : NULL,
    };
    newcoze_response_t resp;
    newcoze_error_t err = newcoze_workflows_chat_stream(&req, on_chat_event, st, &resp);
    if (err != NEWCOZE_OK) {
        fprintf(stderr, "chat failed: err=%d code=%d msg=%s\n",
                (int)err, resp.code, resp.msg ? resp.msg : "");
    }
    newcoze_free_response_header(&resp);
    return err == NEWCOZE_OK ? 0 : -1;
}
```

Call `chat_turn(chatflow_id, "Hello! My name is Lin.", &st)` for turn 1 and `chat_turn(chatflow_id, "What is my name?", &st)` for turn 2 (pass a `chat_state_t st = {0};` to start). Multi-turn memory requires conversation history enabled on the chatflow's LLM node. Chat stream events use lowercase `NEWCOZE_CHAT_EVENT_ERROR` (`"error"`) and `NEWCOZE_CHAT_EVENT_DONE` (`"done"`).

Clear context with `newcoze_workflows_chat_clear` — keeps `conversation_id`, returns a new `section_id` in `resp.id`:

```c
newcoze_workflows_chat_clear_request_t req = {
    .api_token = getenv("NEWCOZE_API_TOKEN"),
    .api_base = getenv("NEWCOZE_API_BASE"),
    .conversation_id = st.conversation_id, /* required */
    .workflow_id = chatflow_id,            /* optional */
};
newcoze_workflows_chat_clear_response_t resp;
newcoze_error_t err = newcoze_workflows_chat_clear(&req, &resp);
if (err == NEWCOZE_OK) {
    printf("new section_id=%s (old conversation_id=%s)\n", resp.id, resp.conversation_id);
}
newcoze_free_workflows_chat_clear_response(&resp);
```

## Knowledge Datasets

- `newcoze_datasets_list` (`newcoze_datasets_list_request_t`: `.name` optional, `.page_num`, `.page_size`) and `newcoze_datasets_versions` (`newcoze_datasets_versions_request_t`: `.dataset_id` digits-only string, `.page_num`, `.page_size`) need `datasets:read`. Both return `newcoze_json_response_t` (`raw_data_json` inner `data` has `dataset_list` for list, and `versions` for versions — free with `newcoze_free_json_response`).
- `newcoze_datasets_retrieve` needs **`datasets:retrieve`**. The C SDK automatically wraps `top_k` and `score_threshold` into a nested `retrieval_setting` object for you (you never build that JSON manually):

| `newcoze_datasets_retrieve_request_t` field | Rules (verified) |
| --- | --- |
| `.api_token`, `.api_base` | Required non-empty |
| `.knowledge_id` | Required: dataset ID string (or `"<id>@<version>"` shorthand — prefer passing `.version` separately for clarity) |
| `.query` | Required non-empty query text |
| `.version` | `NULL`/`""` = latest; `"latest"`, `"vX.Y.Z"`, or `"external"`. **`"draft"` is rejected locally** (`NEWCOZE_ERROR_INVALID_PARAM`, code `400`) |
| `.search_type` | `NULL`/`""` = omit (server default); `"hybrid"` / `"semantic"` / `"full_text"` |
| `.top_k` (`int`) | Range `1..50`. Sent only when `> 0`; `<= 0` omits (server default `5`) |
| `.score_threshold` (`double`) | Range `0..1`. **Sent whenever `>= 0.0` (including `0.0`)**; pass `< 0` (e.g. `-1`) to omit |
| `.enable_rerank` (`bool`) | Sent as `true` only when `true`; `false` omits the field |

```c
int retrieve_dataset(const char *dataset_id) {
    newcoze_datasets_retrieve_request_t req = {
        .api_token = getenv("NEWCOZE_API_TOKEN"),
        .api_base = getenv("NEWCOZE_API_BASE"),
        .knowledge_id = dataset_id, /* dataset_id from newcoze_datasets_list */
        .version = "latest",        /* NULL/"" -> latest; also "vX.Y.Z" or "external" */
        .query = "headphone warranty",
        .search_type = "hybrid",    /* "hybrid" | "semantic" | "full_text" */
        .top_k = 3,                 /* <= 0 omits top_k */
        .score_threshold = 0.0,     /* < 0 omits score_threshold */
        .enable_rerank = false,
    };
    newcoze_json_response_t resp;
    newcoze_error_t err = newcoze_datasets_retrieve(&req, &resp);
    if (err != NEWCOZE_OK) {
        fprintf(stderr, "retrieve failed: err=%d code=%d msg=%s\n",
                (int)err, resp.code, resp.msg ? resp.msg : "");
        newcoze_free_json_response(&resp);
        return -1;
    }

    /* For retrieval, raw_data_json is the entire FLAT JSON body (records, knowledge_id, version...). */
    cJSON *root = cJSON_Parse(resp.raw_data_json);
    cJSON *records = root ? cJSON_GetObjectItemCaseSensitive(root, "records") : NULL;
    cJSON *rec = NULL;
    cJSON_ArrayForEach(rec, records) {
        cJSON *content = cJSON_GetObjectItemCaseSensitive(rec, "content");
        cJSON *score = cJSON_GetObjectItemCaseSensitive(rec, "score");
        if (cJSON_IsString(content) && cJSON_IsNumber(score)) {
            printf("score=%.4f content=%.60s\n", score->valuedouble, content->valuestring);
        }
    }
    cJSON_Delete(root);
    newcoze_free_json_response(&resp);
    return 0;
}
```

Score note: hybrid RRF scores are typically around `0.03` (not 0–1 cosine similarity), and non-zero `score_threshold` is only allowed for `semantic` search or when `enable_rerank` is `true` (otherwise HTTP 400 `code=105000000`).

## Error Handling (`newcoze_error_t`)

Exact enum values from `newcoze.h`:

| Constant | Value | Meaning | Typical `resp.code` |
| --- | --- | --- | --- |
| `NEWCOZE_OK` | `0` | Success (**only** success value) | `0` |
| `NEWCOZE_ERROR_INVALID_PARAM` | `1` | Local parameter validation failed — **no HTTP request sent** | `400` |
| `NEWCOZE_ERROR_NETWORK` | `2` | libcurl transport failure (`CURLE_*`, e.g. connection refused, DNS failure) | `2` (or HTTP status if one was received) |
| `NEWCOZE_ERROR_API` | `3` | Pre-stream non-2xx HTTP response, or **non-stream business `code != 0`** (including HTTP 200 failures) | HTTP code (`400`/`401`/`403`/`404`/`429`...) or business code (`305000002`, `105000xxx`) |
| `NEWCOZE_ERROR_MEMORY` | `4` | Heap allocation failure inside the SDK | `4` |
| `NEWCOZE_ERR_STREAM_FAILED` | `5` | Stream aborted after receiving SSE `Error` (workflows) or `error` (chat) event — **already delivered to your callback** | Event `error_code` / `code` (e.g. `305000002`), fallback `5` if `0` |

### Failure Stages and Error Semantics

1. **Local parameter validation (`err = 1`)**: Checked before network I/O (`req`/`resp` NULL, empty `api_token`/`api_base`, missing required IDs like `workflow_id`/`event_id`/`conversation_id`/`message_content`/`knowledge_id`/`query`, `callback == NULL` for stream calls, `resume_data == NULL`, `version` = `"draft"`, non-digit `dataset_id`). `resp.code = 400`, `resp.msg` explains the exact field, and `newcoze_last_error()` returns the same message. Still call the matching `newcoze_free_*` on `resp`.
2. **Before stream starts (`err = 2` or `3`)**:
   - Network unreachable -> `err = NEWCOZE_ERROR_NETWORK` (2).
   - HTTP 4xx/5xx JSON envelope -> `err = NEWCOZE_ERROR_API` (3), `code` = `401` (bad key), `403` (insufficient scope), `400` (unpublished flow / wrong flow type), `404` (not found).
   - For the 3 stream functions, **pre-stream failures never invoke your callback**.
3. **HTTP 200 business failure on non-stream calls (`err = 3`, `code = 305000002`)**:
   - Node runtime failures (e.g. sandbox `ValueError`) return **HTTP 200** with `{"code":305000002,"msg":"...","detail":{"logid":"..."}}`.
   - C SDK checks business `code` and returns **`NEWCOZE_ERROR_API` (3), NOT `NEWCOZE_OK`**, setting `resp.code = 305000002` and `resp.response.logid`. Same applies to `newcoze_json_response_t` endpoints whenever extracted `code != 0`.
4. **In-stream SSE error events (`err = 5`) — NO `raiseOnError=false` Switch**:
   - C SDK has **no** `raiseOnError` parameter or option.
   - When an `Error` (workflows) or `error` (chat) event arrives mid-stream: the SDK **first invokes your callback** with that event, **then stops reading the stream** and returns `NEWCOZE_ERR_STREAM_FAILED` (5). You will **not** receive a `Done`/`done` event after it, and the callback's return value cannot override this behavior.
   - `resp.code` carries the event's `error_code` (workflow) or `code` (chat) (falling back to `5` if zero/missing) and `resp.msg` carries its message; `resp.logid` carries the trace ID.

## Bundled Examples in This Repository

`newcoze_api/examples/` contains two example executables (built by default when `NEWCOZE_BUILD_EXAMPLES=ON`):
- `newcoze_workflows_runs_create` — sync run
- `newcoze_workflows_runs_stream` — streaming run

Both read `NEWCOZE_API_TOKEN`, `NEWCOZE_API_BASE`, and `NEWCOZE_WORKFLOW_ID`:

```bash
export NEWCOZE_WORKFLOW_ID="your-published-workflow-id"
./build/newcoze_api/examples/newcoze_workflows_runs_create/newcoze_workflows_runs_create
./build/newcoze_api/examples/newcoze_workflows_runs_stream/newcoze_workflows_runs_stream
```

## License

MIT — see [`LICENSE`](./LICENSE).
