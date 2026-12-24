# Sanguine Extension Protocol (Tier A — JSON-RPC 2.0)

Sanguine Tier A extensions run as isolated child processes in any language (Python, Blood, TypeScript, Go, shell) communicating over **newline-delimited JSON-RPC 2.0** on `stdin`/`stdout`.

## Discovery & Trust

Extensions are discovered in descending precedence order:
1. `<repo>/.sanguine/extensions/<name>/extension.toml` *(requires one-time SHA-256 repo trust approval; modified configs re-trigger approval; headless `-p` fails closed without `--trust-repo`)*. The hash also covers repository files that the manifest names in `command` or `args`, wherever they are, and the file that decides what a named runner does (`package.json`, `Makefile`, `justfile`, `Taskfile.yml`, `Rakefile`, `Cargo.toml`, `build.gradle`, compose files, and similar). Files that those load in turn are not covered. Everything in the extension's own directory is, so an extension that writes there asks for approval again on the next start. Keep changing data, databases included, outside the repository.
2. `~/.sanguine/extensions/<name>/extension.toml`

When two extensions have the same `name`, the first one found is used and a warning names both. A `fail_closed` guard is never replaced this way: it is used wherever it was found.

### `extension.toml` Manifest

```toml
name = "hello-widget"
command = "python3"
args = ["-u", "main.py"]
scope = "user"          # "user" (disabled by --no-extensions) or "infra" (always active)
commands = ["/hello"]
parallel_safe_tools = ["greet"]  # read-only tools safe to run in parallel waves (mutating: true always overrides to false)
timeout_ms = 5000

[hooks]
tool_call = "fail_open" # "fail_open" (toast & continue) or "fail_closed" (deny on error/timeout)
tool_result = "fail_closed"
pre_request = "fail_closed"
```

- **`scope = "infra"`**: Infrastructure/guardrail extensions remain loaded even when the user passes `--no-extensions`.
- **`stderr` handling**: Child `stderr` is drained non-blockingly into a 4 KiB diagnostic ring buffer on every poll so noisy logging never deadlocks pipes or corrupts `stdout` JSON-RPC framing.
- **Reading `stdin`**: Requests can be large, since `tool_call` hooks receive whole file contents. A request that isn't answered within `timeout_ms` (300 seconds at most) stops the extension. `initialize` gets at least 5 seconds, because the process has to start first.
- **Stray `stdout` lines**: A line that isn't JSON-RPC, such as a leftover `print`, is skipped and shown only if the call then fails. A reply over 4 MiB fails its call, and any other message over 4 MiB is dropped with a toast. Neither stops the extension.
- **Environment**: Extensions inherit the user's environment without provider API keys, including variables that `config.toml`, `models.json`, or an MCP server's `bearerEnv` names as holding a key.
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
Registered tools are exposed to the LLM as `ext__<extension_name>__<tool_name>`. A short hash is added when that name is too long or could be mistaken for another extension's tool. `schema` must describe an object (`"type": "object"`); anything else is ignored with a warning, because providers reject the whole request over it.

### `hook.fire`
- **Hook names:** `session_start`, `turn_start`, `context_build`, `pre_request`, `post_request`, `tool_call`, `tool_result`, `pre_compact`, `post_compact`, `turn_end`, `session_end`
- **Params:** `{"hook": "tool_call", "payload": "<json-string>"}`
  - `tool_result` payload: `{"name": "<tool>", "args": {...}, "output": "<text>", "is_error": false}`. Output is delivered before oversized spilling (so no artifact holds bytes rejected by a hook) and capped at 512 KiB when a hook subscribes so double-encoded frames stay under the 4 MiB limit.
  - `pre_compact` payload: `{"trigger": "auto"|"manual"|"overflow", "tokens_before": 120000, "n_ctx": 128000, "instructions": "...", "candidate_count": 12, "latest_cut_id": "0000001a"}`.
  - `post_compact` payload: `{"compacted_up_to_id": "0000001a", "tokens_before": 102000, "tokens_after": 18400}` (Tier 2) or `{"tier": 0, "items_masked": 4, "tokens_before": 78000, "tokens_after": 44000}` (Tier 0).
- **Result:**
  - `{"action": "continue"}`
  - `{"action": "deny", "reason": "..."}` (`tool_call`, `tool_result`, `pre_request`, and `pre_compact` veto)
  - `{"action": "rewrite_args", "args_json": "{...}"}` (`tool_call` only). `args_json` is a string with a JSON object in it. If the object gives a key twice, the call is refused. If the string holds anything else, the hook counts as failed, and under `fail_open` the call runs with the arguments it had before. The user sees these arguments, and the session file keeps them in plain text, so don't put a secret in them.
  - `{"action": "replace_output", "text": "..."}` (`tool_result` only; replaces model-visible output, clears `diff_preview`, and feeds the updated `output` into any downstream `tool_result` hooks)
  - `{"action": "compact_hints", "pinned_items": ["..."], "guidance": "..."}` (`pre_compact` only; aliases `"pin"` and `"hints"` are also accepted; `pinned_items` and `guidance` are merged across subscribing extensions and injected verbatim into Tier 1 extraction and the surviving compaction briefing)

A tool call whose arguments give a key twice, at any depth, or two parameters that differ only in capitals, is refused before the hooks see it. Arguments that a hook rewrites are checked after the last hook, and the call is refused in the same way. So a `tool_call` hook reads the parameters that the tool gets, unless a later hook rewrites them: it is not asked again. Extensions are asked in the order of their folder names, all those of the repository before those in `~/.sanguine/extensions`. Give one that guards calls a name that comes last. One in a repository can't see what the user's own extensions change after it.

Only `tool_call`, `tool_result`, `pre_request`, and `pre_compact` are awaited sequentially and can deny or influence execution (`tool_call` -> `rewrite_args`, `tool_result` -> `replace_output`, `pre_compact` -> `compact_hints` / `deny`; a `fail_closed` `tool_result` deny or failure withholds raw output and `diff_preview` from the model and stores no artifact). For the other hooks the answer is ignored, and all extensions are told at once. Any other answer, or one without an `action`, counts as a failure: a `fail_closed` hook denies, a `fail_open` hook shows a toast. `session_end` hooks have 5 seconds together, whatever their `timeout_ms`.

### `tool.call`
- **Params:** `{"name": "<short_tool_name>", "args": {...}}`
- **Result:** `{"text": "...", "is_error": false}`

A tool registered after the session's first request, for example by `/reload`, is announced to the model in a message and arrives here like any other call. Tools listed in `parallel_safe_tools` in `extension.toml` that declare `"mutating": false` may run concurrently with other parallel-safe tools in waves of up to 16 calls; each extension uses its own connection lock so parallel calls across extensions never serialize on the host mutex.

### `$/cancelRequest`
A notification, sent when the user presses `Esc` during `tool.call`, `command.run`, `ui.event`, or a `tool_call`, `tool_result`, `pre_request`, or `pre_compact` hook, or quits during one of those. Other hooks only report something, so they run to their end, and Sanguine stops waiting for them. A call that the extension hasn't started to receive is withdrawn without one.
- **Params:** `{"id": <id of the request to stop>}`

Stop the work if you can, and answer the request either way. The content of that reply is ignored, but until it arrives, `host.steer` and `host.follow_up` prompts are held back. They are dropped with a toast if that reply comes next or the call's `timeout_ms` runs out, and run if a reply to a later request comes first. An extension that is still busy with a cancelled call may miss the deadline of the next one once before it is stopped.

### `command.run`
- **Params:** `{"command": "/hello", "args": "world"}`
- **Result:** `{"text": "..."}`, shown in the transcript. An error reply is shown as an error.

### `ui.event`
Delivered when a user interacts with a declarative widget.
- **Params:** `{"id": "btn_id", "kind": "click", "value": "Label"}` for a `button`, `{"id": "list_id", "kind": "select", "value": "item"}` for a click on an entry of a `list`, or `{"id": "", "kind": "dismiss", "value": ""}` when the user closes the extension's `modal` with `Esc`
- **Result:** `{"ok": true}`

### `state.restore`
Replayed on `/tree` branch switches, `/rewind` (`ConversationOnly` or `Both`), and `/reload` with the latest branch-scoped `ExtensionState` entry recorded by this extension.
- **Params:** `{"state_json": "<json-string>"}`
- **Result:** `{"ok": true}`

---

## Extension → Host Notifications & Callbacks

Extensions may emit notifications *at any time* (including mid-request during `initialize`, `tool.call`, `command.run`, or `ui.event`):

- **`ui.set_widget`:** `{"slot": "status_item" | "above_input" | "below_transcript" | "modal" | "tool_renderer", "node": <WidgetNode | null>}` *(passing `null` clears the slot)*. Updates appear immediately, even during `tool.call`. A `tool_renderer` widget is shown while a tool runs and removed when it ends.
- **`ui.toast`:** `{"text": "..."}`
- **`session.append_state`:** `{"state_json": "..."}` *(persisted on the active `.jsonl` branch, including state sent while handling `session_end`)*
- **`host.steer` / `host.follow_up`:** `{"text": "..."}`. Sent while nothing is running, each one starts a turn of its own, in order. During a turn or `/compact`, a follow-up waits for a turn of its own, and a steer goes into the next request with all the others that wait. From `turn_start`, `context_build`, `pre_compact`, `post_compact` and `pre_request` that is the request being prepared. A steer from `post_request` or `turn_end` after the last reply of a turn starts another turn, so an extension that sends one every time never stops.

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

A badge's `tone` is `ok`, `warn`, `error`, `info` or `neutral`, and takes its color from the user's theme. `text` and `markdown` wrap to the columns they get. In a `row`, badges, buttons, progress bars and short texts get what they need, and the other children share the rest. Children that have no room side by side go under each other.
