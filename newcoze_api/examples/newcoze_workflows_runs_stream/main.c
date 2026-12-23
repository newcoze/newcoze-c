#include <stdio.h>
#include <stdlib.h>
#include "newcoze.h"

static void on_event(const newcoze_sse_event_t *event, void *user_data) {
    (void)user_data;
    printf("[SSE] id=%s event=%s data=%s\n", event->id, event->event, event->data_json);
}

int main(void) {
    const char *token = getenv("NEWCOZE_API_TOKEN");
    const char *base = getenv("NEWCOZE_API_BASE");
    const char *wf_id = getenv("NEWCOZE_WORKFLOW_ID");

    newcoze_workflows_runs_create_request_t req = {
        .api_token = token,
        .api_base = base,
        .workflow_id = wf_id,
        .parameters_json = "{\"query\":\"hello\"}",
        .is_async = false,
        .workflow_version = NULL,
    };

    newcoze_response_t resp;
    newcoze_error_t err = newcoze_workflows_runs_stream(&req, on_event, NULL, &resp);
    if (err != NEWCOZE_OK) {
        fprintf(stderr, "Workflow stream failed: err=%d\n", err);
    }
    newcoze_free_response_header(&resp);
    return err == NEWCOZE_OK ? 0 : 1;
}
