# Newcoze C SDK

C SDK aligned 1:1 with the Newcoze OpenAPI v1 specification (`docs/openapi.md`).

## Supported Endpoints (11)

| Endpoint | Function |
|---|---|
| `GET /v1/workflows` | `coze_workflows_list` |
| `GET /v1/workflows/:workflow_id` | `coze_workflows_retrieve` |
| `POST /v1/workflows/run` | `coze_workflows_runs_create` |
| `POST /v1/workflows/stream_run` | `coze_workflows_runs_stream` |
| `POST /v1/workflows/resume` | `coze_workflows_runs_resume` |
| `POST /v1/workflows/stream_resume` | `coze_workflows_runs_stream_resume` |
| `GET /v1/workflows/:workflow_id/run_histories/:execute_id` | `coze_workflows_runs_history` |
| `POST /v1/workflows/chat` | `coze_workflows_chat_stream` |
| `POST /v1/workflows/chat/clear` | `coze_workflows_chat_clear` |
| `GET /v1/datasets` | `coze_datasets_list` |
| `POST /v1/datasets/retrieve` | `coze_datasets_retrieve` |
