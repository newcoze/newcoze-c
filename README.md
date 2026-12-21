# Coze C SDK

## Install

```bash
git clone https://github.com/coze-dev/coze-c.git
```

## Examples

run examples:

```bash
./run.sh coze_workspaces_list
```

| Example                                                                                          | Description                  |
|--------------------------------------------------------------------------------------------------|------------------------------|
| [coze_audio_rooms_create](./coze_api/examples/coze_audio_rooms_create)                           | Create an audio room         |
| [coze_audio_voices_list](./coze_api/examples/coze_audio_voices_list)                             | List available audio voices  |
| [coze_conversations_create](./coze_api/examples/coze_conversations_create)                       | Create a conversation        |
| [coze_conversations_messages_create](./coze_api/examples/coze_conversations_messages_create)     | Create conversation message  |
| [coze_conversations_messages_delete](./coze_api/examples/coze_conversations_messages_delete)     | Delete conversation message  |
| [coze_conversations_messages_list](./coze_api/examples/coze_conversations_messages_list)         | List conversation messages   |
| [coze_conversations_messages_retrieve](./coze_api/examples/coze_conversations_messages_retrieve) | Get conversation message     |
| [coze_conversations_messages_update](./coze_api/examples/coze_conversations_messages_update)     | Update conversation message  |
| [coze_conversations_retrieve](./coze_api/examples/coze_conversations_retrieve)                   | Get conversation details     |
| [coze_files_retrieve](./coze_api/examples/coze_files_retrieve)                                   | Get file details             |
| [coze_files_upload](./coze_api/examples/coze_files_upload)                                       | Upload a file                |
| [coze_workflows_runs_create](./coze_api/examples/coze_workflows_runs_create)                     | Create workflow run          |
| [coze_workflows_runs_stream](./coze_api/examples/coze_workflows_runs_stream)                     | Stream workflow run events   |
| [coze_workspaces_list](./coze_api/examples/coze_workspaces_list)                                 | List workspaces              |

## Usage

```c
#include <stdio.h>
#include <stdlib.h>
#include "coze.h"

int main() {
    const char *api_token = getenv("COZE_API_TOKEN");
    if (!api_token) {
        fprintf(stderr, "Error: COZE_API_TOKEN environment variable not set\n");
        return 1;
    }
    const char *workflow_id = getenv("COZE_WORKFLOW_ID");
    if (!workflow_id) {
        fprintf(stderr, "Error: COZE_WORKFLOW_ID environment variable not set\n");
        return 1;
    }

    const coze_workflows_runs_create_request_t req = {
        .api_token = api_token,
        .workflow_id = workflow_id,
        .is_async = false,
    };
    coze_workflows_runs_create_response_t resp = {0};
    const coze_error_t err = coze_workflows_runs_create(&req, &resp);
    if (err != COZE_OK) {
        fprintf(stderr, "Error creating workflow run: %d, code: %d, msg: %s\n", err, resp.code, resp.msg);
        return 1;
    }
    printf("log_id: %s\n", resp.response.logid);
    printf("data: %s\n", resp.data.data);
    printf("debug_url: %s\n", resp.data.debug_url);
    printf("execute_id: %s\n", resp.data.execute_id);

    coze_free_workflows_runs_create_response(&resp);
    return 0;
}
```
