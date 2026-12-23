# Sanguine Extension Protocol (Tier A — JSON-RPC 2.0)

Sanguine Tier A extensions run as isolated child processes in any language (Python, Blood, TypeScript, Go, shell) communicating over **newline-delimited JSON-RPC 2.0** on `stdin`/`stdout`.

## Discovery & Trust

Extensions are discovered in descending precedence order:
1. `<repo>/.sanguine/extensions/<name>/extension.toml` *(requires one-time SHA-256 repo trust approval; modified configs re-trigger approval; headless `-p` fails closed without `--trust-repo`)*
2. `~/.sanguine/extensions/<name>/extension.toml`

### `extension.toml` Manifest

```toml
name = "hello-widget"
command = "python3"
args = ["-u", "main.py"]
scope = "user"          # "user" (disabled by --no-extensions) or "infra" (always active)
commands = ["/hello"]
capabilities = ["ui", "tools", "hooks", "state"]
timeout_ms = 5000

[hooks]
tool_call = "fail_open" # "fail_open" (toast & continue) or "fail_closed" (deny on error/timeout)
pre_request = "fail_closed"
```

- **`scope = "infra"`**: Infrastructure/guardrail extensions remain loaded even when the user passes `--no-extensions`.
- **`stderr` handling**: Child `stderr` is drained non-blockingly into a 4 KiB diagnostic ring buffer on every poll so noisy logging never deadlocks pipes or corrupts `stdout` JSON-RPC framing.
- **Re-entrancy guard**: If an extension invokes `host.run_tool` while inside an active `hook.fire`, the host immediately replies with JSON-RPC error `-32001` (`Re-entrancy blocked`).

---

## Host → Extension Requests

### `initialize`
Sent once on startup or `/reload`.
- **Params:** `{"protocol_version": 1, "host": "sanguine", "capabilities": ["ui", "tools", "hooks", "state"]}`
- **Result:**
```json
{
  "tools": [
    {
      "name": "greet",
      "description": "Greet a user and update the live widget",
      "schema": { "type": "object", "properties": { "who": { "type": "string" } } },
      "mutating": false
    }
  ],
  "commands": ["/hello"]
}
```
Registered tools are exposed to the LLM as `ext__<extension_name>__<tool_name>`.

### `hook.fire`
- **Hook names:** `session_start`, `turn_start`, `context_build`, `pre_request`, `post_request`, `tool_call`, `tool_result`, `pre_compact`, `post_compact`, `turn_end`, `session_end`
- **Params:** `{"hook": "tool_call", "payload": "<json-string>"}`
- **Result:**
  - `{"action": "continue"}`
  - `{"action": "deny", "reason": "..."}`
  - `{"action": "rewrite_args", "args_json": "{...}"}`

### `tool.call`
- **Params:** `{"name": "<short_tool_name>", "args": {...}}`
- **Result:** `{"text": "...", "is_error": false}`

### `command.run`
- **Params:** `{"command": "/hello", "args": "world"}`
- **Result:** `{"text": "..."}`

### `ui.event`
Delivered when a user interacts with a declarative widget (e.g., clicks a `button`).
- **Params:** `{"id": "btn_id", "kind": "click", "value": "Label"}`
- **Result:** `{"ok": true}`

### `state.restore`
Replayed on `/tree` branch switches and `/reload` with the latest branch-scoped `ExtensionState` entry recorded by this extension.
- **Params:** `{"state_json": "<json-string>"}`
- **Result:** `{"ok": true}`

---

## Extension → Host Notifications & Callbacks

Extensions may emit notifications *at any time* (including mid-request during `initialize`, `tool.call`, `command.run`, or `ui.event`):

- **`ui.set_widget`:** `{"slot": "status_item" | "above_input" | "below_transcript" | "modal" | "tool_renderer", "node": <WidgetNode | null>}` *(passing `null` clears the slot)*
- **`ui.toast`:** `{"text": "..."}`
- **`session.append_state`:** `{"state_json": "..."}` *(persisted on the active `.jsonl` branch)*
- **`host.steer` / `host.follow_up`:** `{"text": "..."}`

---

## Declarative `WidgetNode` Schema

All strings are sanitized for terminal hazards (`terminal.sanitize`) before rendering on Blood's `pkg/tui`:

```json
{ "type": "row", "children": [ ... ] }
{ "type": "col", "children": [ ... ] }
{ "type": "panel", "id": "p1", "title": "Title", "children": [ ... ] }
{ "type": "text", "text": "Hello" }
{ "type": "markdown", "source": "**Bold** text" }
{ "type": "badge", "label": "PASS", "tone": "ok" }
{ "type": "progress", "label": "Tests", "pct": 85 }
{ "type": "button", "id": "rerun", "label": "Rerun" }
{ "type": "list", "id": "items", "items": ["a", "b"], "selected": 0 }
```
