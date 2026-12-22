#include <stdio.h>
#include <stdlib.h>
#include "coze.h"

static void on_event(const coze_sse_event_t *event, void *user_data) {
    (void)user_data;
    printf("[SSE] id=%s event=%s data=%s\n", event->id, event->event, event->data_json);
}

int main(void) {
    const char *token = getenv("NEWCOZE_API_TOKEN");
    const char *base = getenv("NEWCOZE_API_BASE");
    const char *wf_id = getenv("NEWCOZE_WORKFLOW_ID");

    coze_workflows_runs_create_request_t req = {
        .api_token = token,
        .api_base = base,
        .workflow_id = wf_id,
        .parameters_json = "{\"query\":\"hello\"}",
        .is_async = false,
        .workflow_version = NULL,
    };

    coze_response_t resp;
    coze_error_t err = coze_workflows_runs_stream(&req, on_event, NULL, &resp);
    if (err != COZE_OK) {
        fprintf(stderr, "Workflow stream failed: err=%d\n", err);
    }
    coze_free_response_header(&resp);
    return err == COZE_OK ? 0 : 1;
}
