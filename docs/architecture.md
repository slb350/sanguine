# Sanguine Workspace Architecture

Sanguine is organized as a strictly acyclic 11-package **Blood `0.0.19`** workspace using Blood's compile-time capability attenuation (`caps`) and typed effects (`needs` / `provide`).

## Package Dependency DAG

```text
sanguine.core      (caps: []) — messages, .jsonl SessionTree (ObservationMask, Checkpoint, CompactionCheckpoint), ArtifactStore, HookBus, CheckpointStore, ClipboardImage, ExecutionMode, pure MCP specs
  ├── sanguine.auth    (caps: [.Env, .Process, .Fs, .Net, .Random, .Clock, .Scheduler])
  │     └── env/cmd resolver, file-locked 0600 auth.json, RFC 7636 PKCE OAuth 2.0/2.1
  ├── sanguine.llm     (caps: []) — ModelRegistry, TOML config, WHATWG SSE, Anthropic & OpenAI/Local codecs, Retry-After pre-stream retries
  │     └── sanguine.curl (FFI: system libcurl) — audited OS TLS streaming + response header capture
  ├── sanguine.compaction (deps: core, llm; caps: [.Clock, .Scheduler]) — Tier 0 lossless masking, Tier 1 pre_compact + decision-model extraction, Tier 2 briefings & recall_branch
  ├── sanguine.ext     (deps: core, auth, llm, curl, jsonrpc, toml)
  │     ├── trust.blood          — SHA-256 ~/.sanguine/trusted-repos.json gate (trust_refs.blood finds the files configs run)
  │     ├── credentials.blood    — API key lookup and OAuth token refresh
  │     ├── skills.blood         — lazy YAML-frontmatter SKILL.md index
  │     ├── widget_schema.blood  — bounded declarative TUI widget AST
  │     ├── rpc_transport.blood  — full-duplex newline JSON-RPC 2.0 over linear std.sys.IoChild
  │     ├── host.blood           — Tier A extension host, per-extension lock split, hooks (host_hooks.blood), /reload (manifest.blood, host_rpc.blood)
  │     └── mcp.blood            — lazy MCP client with per-server lock split & lock-free HTTP (mcp_conn.blood, mcp_http.blood, mcp_decode.blood)
  ├── sanguine.interop (caps: [.Fs, .Env] ONLY — compile-time proof of zero Net/Process/FFI!)
  │     └── strictly read-only discovery of Antigravity (~/.gemini/), pi (~/.pi/agent/), Codex (~/.codex/)
  ├── sanguine.tools   (deps: core, diff, git, pty, regex, walk) — prefix-free read, read_artifact, write, edit, bash, grep, find, LiveCheckpoints (shadow-git + non-git backup blobs), MacOsClipboardImage
  ├── sanguine.agent   (deps: core, llm, compaction; caps: [.Fs, .Clock, .Scheduler, .Random]) — append-only context, 16-wide parallel tool waves, output hooks & spilling, scoped bash approvals, auto/manual compaction, turn auto-checkpointing, multimodal turns
  ├── sanguine.tui     (deps: core, auth, llm, curl, agent, ext, interop, tui, terminal, md, ui.tokens, fuzzy)
  │     └── inline-first + fullscreen TUI, `[theme]` colors, /compact, transactional /rewind overlay, Ctrl+V / /paste image chips, parallel active-tool display, declarative widget renderer, /reload, /skill, /interop, trust modal
  └── sanguine.cli     (entry binary: target/sanguine) — lock-split CompositeTools, LiveCheckpoints, MacOsClipboardImage, auth/interop/docs/models/doctor CLI
```

## Security & Safety Guarantees

1. **Zero `unsafe` in `.blood`:** The only C code in the repository is the minimal C11 `libcurl` wrapper in `packages/curl/c/sanguine_curl.c`, ensuring all real cloud API keys, OAuth exchanges, and remote MCP requests travel over audited OS TLS.
2. **Compile-time capability isolation:**
   - `sanguine.core` and `sanguine.llm` declare `caps: []` — pure logic, 100% deterministic; `sanguine.compaction` declares only `caps: [.Clock, .Scheduler]` (for retry backoff/jitter and cancellation waits), with `LlmTransport`/`ArtifactStore`/`HookBus` threaded purely through Blood `needs` effects.
   - `sanguine.interop` declares `caps: [.Fs, .Env]` — Blood proves at compile time it cannot spawn processes or open sockets.
   - `run_read`, `run_bash`, and MCP decoders carry no `ArtifactStore` effect, enforcing at compile time that raw tool images are deferred until after `tool_result` hooks approve them.
3. **Linear resource cleanup:** `CurlTransfer`, `pty.Pty`, `std.sys.IoChild`, `RpcProc`, `ExtensionHost`, and `McpManager` are linear types (released via `defer` or `Shared.release_mutex_with`), preventing leaked file descriptors, orphaned subprocesses, or lingering `SIGPIPE` guards.
4. **No artificial `max_tokens` caps:** Sanguine passes full model context windows without injecting client-side decode caps.

## Model Context

The model's context is append-only. `AgentSession.sync_context` runs before each request:

- The first request stores the system prompt and tool list in the session tree as an `EntryKind.PromptPrefix`. Every later request sends those same bytes, including after a resume.
- When a skill is loaded, an MCP server is enabled, the mode changes, or an extension is reloaded, the difference is appended as an `EntryKind.ContextUpdate`, which the model sees as a `<context-update>` user message.
- Two things write a new prefix. Until the model has answered, a changed tool list replaces the old one, so a definition the provider refuses can be corrected. After a switch to another provider, reasoning from the previous one is no longer sent, since the new one can't verify it.
- A tool call without a result, left by a killed process or a `/tree` jump, is sent with an "interrupted" result. The session file is not changed.
- Tools added after the prefix are called through `call_tool { name, arguments }`. `unwrap_dispatch` turns that back into a direct call before hooks, approval, and execution see it.
- A call whose arguments give a key twice, at any depth, is refused before any of those see it, since JSON readers differ in which value they take. Some also take `Command` for `command`, so two parameters that differ only in capitals are refused too. Arguments that an extension has rewritten get the same check (`repeated_key` in `packages/core/tool_types.blood`).
- `ToolResult.diff`, what an edit changed, and `ToolResult.ran_args`, the arguments that a hook put in place of the model's, are kept for the user and never sent.
- The text of a reply that broke off is kept as an assistant message (`keep_partial_reply` in `packages/agent/engine.blood`). Its thinking and unfinished tool calls are not. After a context overflow in the middle of a reply the model starts again, and the text of the first try is kept only when the second one breaks off too.
- Assistant turns are replayed exactly as received: Anthropic thinking blocks with their signatures even when empty, and OpenAI output items verbatim (`ContentBlock.ProviderItem`) to the provider that produced them. Chat Completions reasoning goes back only to providers with `replay_reasoning` set, which Kimi and Z.ai need. Tool call IDs that Anthropic would reject are rewritten when a request is encoded, the same way every time.
- `AgentSession.persist` appends new entries to the session file. It writes the whole file again only when the file isn't as it left it. `<id>.lock` next to the file is locked for as long as the session is open, so a second Sanguine refuses to open it.

Changing `system`, `tools`, or an earlier message under a signed thinking block makes Opus 5.6, Sonnet 5.6, Fable 5.2, and Mythos return a 400, and it empties the prompt cache on every model.

Sessions written before this change have no `PromptPrefix`. The next request writes one, and thinking from before it is not sent.

## Turn Control in the TUI

The UI thread only sends commands; the worker in `packages/tui/worker.blood` owns the session, extensions, skills, and MCP servers. `JobState` counts presses of `Esc`, and every command (`Ask`) carries the count from when the user gave it. A press therefore stops whatever was sent before it, running or waiting, and nothing sent after it. Prompts the user typed that haven't been sent come back in order: the first goes into the input line if that is empty, and the others are listed as not sent. That includes a prompt whose `turn_start` hooks are still running, because it goes into the session only after them. Commands that set something up, such as `/model`, `/tree`, or `/reload`, still run if they were waiting; `Esc` while one runs ends the wait for the extensions or MCP servers it is waiting for at that moment. The UI counts as busy from `WorkerBusy` to `WorkerIdle`, which the worker sends once nothing is left to do, `turn_end` hooks included. `WorkerIdle.upto` says how many of the UI's commands the worker had seen by then, and the UI ignores one from before its last prompt. Extension widgets and toasts go to the UI through their own task, so they appear while a tool or hook is still running.

Steers go into the next request: `run_model_step` takes them from the inbox after the `pre_request` hooks and only then builds the request, so one that comes during a compaction or from a hook before the request is part of it. Follow-ups start turns of their own, in order. The worker gives everything that waits to `run_prompts`, which keeps it in one queue, `pending`. Steers that came too late for a reply go to its front and into the turn that starts next, all into the same one, and newer follow-ups go to its end. A turn that fails leaves the rest in `pending`, and the worker runs it after the commands that wait. A cancelled turn gives the user's prompts back as `PromptUnsent`. On `Esc` the UI passes the prompts in the inbox to the worker, which gives them back after those.

The input has a single line, so text with line breaks is in it as a mark such as `[paste #1, 12 lines]`. `put_in_prompt` (`packages/tui/pastes.blood`) makes the marks for pastes and for prompts that come back, `AppState.paste_marks` keeps their text, and `with_pastes` puts it in when a prompt or a command is sent. Everywhere else a prompt is its full text.

Quitting counts as a press of `Esc` and then cancels the scope that `worker_loop` runs in. The press comes first, so that the running job knows it is over when its waits are cut short. Every RPC wait checks `std.tasks.scope_cancelled()`, so a stuck extension or MCP server doesn't hold up the exit. Cancel notices to HTTP MCP servers get half a second. `finish_session` runs outside that scope, so `session_end` hooks still complete. OAuth refreshes are not cut short.

`y`, `a`, and `n` answer an approval or trust question only when the prompt is empty, the window has room for the question, and half a second has passed since the first frame with the question was written and since the last typing. Otherwise they are typed into the prompt. With a modifier other than Shift held they never answer. `Esc` always declines. Questions are numbered, so an answer can't apply to the one that follows, and a question whose call was cancelled is taken down.

## The Screen

`run_screen` (`packages/tui/screen_loop.blood`) runs the terminal in place of the library's `tui.run`, which has to close the terminal before anything can go to the scrollback. Closing it drops unread keys and the part of a paste that has arrived, and the rest of the paste then counts as typed, with an `Enter` after every line. Only leaving Sanguine and switching between inline and fullscreen close it, and a switch waits until no key or paste is half read. `take_input` gives an open paste 30 seconds from the last of it that arrived, because the library's limit of five seconds runs from its start.

Inline, the screen is a region of up to 16 rows under the terminal's own text. The end of a turn, `WorkerIdle` and the opening of a session set `AppState.turn_ended`, and the next frame blanks the region, writes the new rows of the transcript where it was, and starts it again below them. That happens before the next message is handled, so a branch switch that was waiting for the turn can't replace it first. Text in the scrollback keeps its colors, so the first of it waits until the terminal has said what its background is, half a second at most. A prompt that no turn has taken yet can still be called off, so it stays in the region with what comes after it. `AppState.flushed_transcript_count` says how much of the transcript needs no writing to the terminal.

When the window gets narrower, the terminal wraps the rows of the last frame or cuts them off, and `leave_frame` has to know where the top of the frame went before it can erase it. Terminals differ in this: `WhenNarrower` lists the ways, `when_narrower` picks one by what the terminal says it is, and `LastFrame` keeps the size of the window and how far each row was written. Where the count is not certain, it goes up too few rows. A piece of the frame may then stay behind, but a row too many would erase the terminal's own text. A change of width less than 100 ms after another one is such a case (`note_size`), because the terminal may have gone on to a width that the program hasn't been told yet. For the same reason `window_size` waits until a size that wraps rows has held for 40 ms, but no longer than 160 ms in all. A width that jumps back while the erase is on its way to the terminal can still cost a row or two. tmux reports a size up to a quarter of a second late, and sometimes one that the window no longer has, so `window_size` asks tmux for it (`CSI 18 t`) before every inline frame. For half a second after a change of width, frames leave 10 columns free at the right, so that the next step of a drag has nothing to wrap. The library doesn't know Rex, which is built on Ghostty's engine, so `take_input` turns its answer into that of the engine.

`AppState.display_lines` has the rows of the whole transcript. For a new width, or when tool output is folded or unfolded, only the items from the top of the view on are laid out again, and inline only those that the scrollback doesn't have. The first `old_items` items keep their earlier rows until they are about to show. `AppState.place` keeps what the view was scrolled to, as an item and a position in its text, and each fullscreen layout works out `scroll_top` from it.

`draw_frame` works out the colors for every frame, since a terminal may say only later whether it is light and how many colors it has. `resolve_theme` starts from the library's theme and applies the preset, then the user's colors. Every color comes from there, text mostly through a `Tint`.

## File Tool Limits

`read`, `write`, `edit`, and `grep` refuse the credential stores listed in `packages/core/protected.blood` (Sanguine, Codex, `pi`, Gemini CLI, and Antigravity CLI), after resolving symlinks and also where a store is itself a link to another place in your home directory, and `write` and `edit` refuse `trusted-repos.json`. They also refuse pipes and devices. `grep` also refuses a single file that is binary or larger than 2 MiB. In a folder it passes over binary files, and its last line names the files that are too large or can't be read and the folders that can't be opened. `AGENTS.md` and a repository's skills are not read when they are symlinks to somewhere outside it. `bash` is not sandboxed: it runs with your permissions and can read those files, but it doesn't inherit API key variables. `McpManager.child_env` is the environment of every child process: `bash`, extensions, and MCP servers.

## Tool Execution, Retries & Lock Hierarchy

- **Pre-stream retries (`packages/llm/retry.blood`):** Transient HTTP 408/429/5xx, network, timeout, and pre-output retryable SSE errors retry up to 5 attempts with exponential backoff + jitter, honoring `Retry-After` (seconds or RFC 9110 HTTP-date) and Gemini `RetryInfo.retryDelay`. Non-retryable error codes (quota, billing, auth, invalid request) and waits over 60 seconds fail fast; once any output delta has streamed, no retry occurs.
- **Parallel tool waves (`packages/agent/tool_calls.blood`):** Consecutive `parallel_safe` calls (`read`, `grep`, `find`, `read_artifact`, `readOnlyHint` MCP tools once approved, and non-mutating extension tools listed in `parallel_safe_tools`) execute in bounded waves of up to 16 concurrent workers while preserving exact model request order and treating non-parallel or approval-gated calls as barriers. MCP `readOnlyHint` never lowers manual-mode approval.
- **Strict lock hierarchy:** `CompositeTools` prepares MCP/extension calls under the outer host mutex, drops it, and executes against per-server/per-extension `Shared<Mutex<...>>` connections (with Streamable HTTP POST I/O completely lock-free across `libcurl`). Lock acquisition always flows `outer -> per-child conn -> outbox/notices`, never in reverse.
- **Post-hook artifact spilling (`packages/agent/tool_output.blood`):** `tool_result` hooks inspect full output (capped at 512 KiB when a hook subscribes) before `spill_oversized` writes `>32 KiB` text to `ArtifactStore`, ensuring redacted or withheld output is never persisted to artifacts.
- **Scoped `bash` session approvals (`packages/agent/bash_approval.blood`):** In manual mode, approving a `bash` call for the session scopes either to the exact command string or to a simple metacharacter-free script's canonical path + SHA-256 content hash (invalidated immediately on any 1-byte edit to the script, including TOCTOU checks across the approval prompt).

## Three-Tier Reversible Compaction (`packages/compaction`)

- **Tier 0 — Lossless observation & image masking (`tier0.blood`, default 55% of `n_ctx`):** Runs zero LLM calls. Preserves the newest 20% of `n_ctx`, unified diffs, and user-attached images; offloads oversized older tool outputs (`>2 KiB`) and tool images to `ArtifactStore` and records a reversible `EntryKind.ObservationMask` without altering the frozen `PromptPrefix` (dropping stale signed reasoning from the first edited turn forward). Inside an active tool loop, Tier 0 stays silent below `tier1_pct` so active reasoning is never disturbed. Only after a context overflow does it take the newest tool results too, if the request is too long without the rest.
- **Tier 1 — `pre_compact` hooks & structured `decision` model extraction (`tier1.blood`, default 75% of `n_ctx`):** Fires awaited `pre_compact` hooks (supporting `deny` vetoes and merged `compact_hints` `pinned_items`/`guidance`), snaps valid cut points only at clean turn/checkpoint boundaries (never mid tool-use/result pair, and in automatic and overflow compactions never after the model's last message, so that nothing shortens a prompt before the model has read it; with nothing to cut, the request goes out as it is), and invokes either the configured `decision_model` (fail-closed if credentials are missing) or the active session model (reusing prompt cache prefix) to extract structured `CompactionExtraction` JSON with zero artificial `max_tokens` cap.
- **Tier 2 — Reversible tree checkpoints & `recall_session` (`pipeline.blood`, `recall.blood`, `agent/compact.blood`):** Appends an `EntryKind.CompactionCheckpoint` + fresh `PromptPrefix` (exposing the parallel-safe `recall_session` tool only after compaction). The briefing preserves verbatim user prompts chronologically via proportional water-filling (`4 KiB`–`32 KiB`, keeping short prompts verbatim and both ends of long ones), user image attachments, loaded skill names (`load_skill` reload hint), and `pre_compact` pins. Auto-compaction enforces a +10% growth brake after failure/veto/low gain, recovers from a provider context overflow (first by leaving out what the model has answered, then by moving the newest tool results to artifacts), and `/tree` branching to any pre-compaction node restores raw verbatim history.

## Shadow-Git Checkpoints & Transactional `/rewind`

- **Shadow-git & non-git backups (`packages/tools/checkpoint*.blood`):** Before the first approved mutating tool in a turn (or before a parallel wave containing a mutating MCP tool), `LiveCheckpoints` captures a byte-exact snapshot in an isolated bare shadow repo under `~/.sanguine/checkpoints/<hash>.git` with `$GIT_DIR/info/attributes` (`* -text -filter -ident -working-tree-encoding`), GC-pinned `refs/sanguine/<session>/<ts>`, exclusive `<shadow>.lock` serialization (10s timeout), and dynamic exclusion of `.git` and nested git repos. Outside git, `write`/`edit` targets are backed up as content-addressed blobs with delete-on-rewind manifests.
- **Transactional `/rewind [node_id]` (`packages/tui/rewind.blood`):** Displays checkpoints with live `pkg/git` + `pkg/diff` unified previews and scopes `[1] Conversation`, `[2] Files`, `[3/Enter] Both`. File restores snapshot a pre-rewind `safety_oid` first and roll back all touched paths on any I/O error; if `sess.persist()` fails after a file restore, the worker reverts `active_leaf`/uncommitted tree entries, calls `rollback_to_safety`, skips `state.restore`, and returns any draft prompt text to the input line. A rewind of the conversation gives back everything the user wrote before the model's first reply of that turn, but not what extensions wrote (`Message.automatic`). Files-only rewinds append a `<context-update>` naming restored files.

## macOS Clipboard Image Paste & Multimodal Turns

- **Clipboard reader (`packages/tools/clipboard.blood`):** `Ctrl+V` and `/paste` run off the UI thread through `MacOsClipboardImage` (`/usr/bin/osascript -l JavaScript` + AppKit `NSPasteboard` checking PNG then TIFF -> PNG, writing directly to an argv-passed `0600` temp file with zero shell interpolation, enforcing `<= 10 MiB` + magic header validation via `detect_image`, persisting to `ArtifactStore`, and unlinking in `defer`). Non-macOS platforms cleanly report `.UnsupportedPlatform`.
- **Multimodal composer & queueing (`packages/tui/attachments.blood`, `packages/agent/engine.blood`):** Attached images render as chips above the prompt box (`/clear-images` clears them), travel on `StartTurn`, `UserSteer`, and `UserFollowUp` through `run_prompts`, hydrate across Anthropic, OpenAI Chat, and OpenAI Responses, and return as chips alongside unsent text when `Esc` cancels queued prompts.
