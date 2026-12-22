#include <stdio.h>
#include <stdlib.h>
#include "coze.h"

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

    coze_workflows_runs_create_response_t resp;
    coze_error_t err = coze_workflows_runs_create(&req, &resp);
    if (err != COZE_OK) {
        fprintf(stderr, "Workflow run failed: err=%d code=%d msg=%s\n", err, resp.code, resp.msg ? resp.msg : "");
        coze_free_workflows_runs_create_response(&resp);
        return 1;
    }

    printf("execute_id=%s data=%s tokens=%d\n",
           resp.execute_id ? resp.execute_id : "",
           resp.data ? resp.data : "",
           resp.usage.token_count);
    coze_free_workflows_runs_create_response(&resp);
    return 0;
}
