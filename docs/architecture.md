# Sanguine Workspace Architecture

Sanguine is organized as a strictly acyclic 10-package **Blood `0.0.19`** workspace using Blood's compile-time capability attenuation (`caps`) and typed effects (`needs` / `provide`).

## Package Dependency DAG

```text
sanguine.core      (caps: []) — messages, .jsonl SessionTree, ArtifactStore, HookBus, ExecutionMode, pure MCP specs
  ├── sanguine.auth    (caps: [.Env, .Process, .Fs, .Net, .Random, .Clock, .Scheduler])
  │     └── env/cmd resolver, file-locked 0600 auth.json, RFC 7636 PKCE OAuth 2.0/2.1
  ├── sanguine.llm     (caps: []) — ModelRegistry, TOML config, WHATWG SSE, Anthropic & OpenAI/Local codecs, Retry-After pre-stream retries
  │     └── sanguine.curl (FFI: system libcurl) — audited OS TLS streaming + response header capture
  ├── sanguine.ext     (deps: core, auth, llm, curl, jsonrpc, toml)
  │     ├── trust.blood          — SHA-256 ~/.sanguine/trusted-repos.json gate (trust_refs.blood finds the files configs run)
  │     ├── credentials.blood    — API key lookup and OAuth token refresh
  │     ├── skills.blood         — lazy YAML-frontmatter SKILL.md index
  │     ├── widget_schema.blood  — bounded declarative TUI widget AST
  │     ├── rpc_transport.blood  — full-duplex newline JSON-RPC 2.0 over linear std.sys.IoChild
  │     ├── host.blood           — Tier A extension host, per-extension lock split, hooks, /reload (manifest.blood, host_rpc.blood)
  │     └── mcp.blood            — lazy MCP client with per-server lock split & lock-free HTTP (mcp_conn.blood, mcp_http.blood, mcp_decode.blood)
  ├── sanguine.interop (caps: [.Fs, .Env] ONLY — compile-time proof of zero Net/Process/FFI!)
  │     └── strictly read-only discovery of Antigravity (~/.gemini/), pi (~/.pi/agent/), Codex (~/.codex/)
  ├── sanguine.tools   (deps: core, diff, pty, regex, walk) — prefix-free read, read_artifact, write, edit, bash, grep, find, lazy discovery specs
  ├── sanguine.agent   (deps: core, llm; caps: [.Fs, .Clock, .Scheduler, .Random]) — append-only context, 16-wide parallel tool waves, output hooks & spilling, scoped bash approvals
  ├── sanguine.tui     (deps: core, auth, llm, agent, ext, interop, tui, terminal, md, fuzzy)
  │     └── inline-first + fullscreen TUI, parallel active-tool display, declarative widget renderer, /reload, /skill, /interop, trust modal
  └── sanguine.cli     (entry binary: target/sanguine) — lock-split CompositeTools, auth/interop/docs/models/doctor CLI
```

## Security & Safety Guarantees

1. **Zero `unsafe` in `.blood`:** The only C code in the repository is the minimal C11 `libcurl` wrapper in `packages/curl/c/sanguine_curl.c`, ensuring all real cloud API keys, OAuth exchanges, and remote MCP requests travel over audited OS TLS.
2. **Compile-time capability isolation:**
   - `sanguine.core` and `sanguine.llm` declare `caps: []` — pure logic, 100% deterministic.
   - `sanguine.interop` declares `caps: [.Fs, .Env]` — Blood proves at compile time it cannot spawn processes or open sockets.
3. **Linear resource cleanup:** `CurlTransfer`, `pty.Pty`, `std.sys.IoChild`, `RpcProc`, `ExtensionHost`, and `McpManager` are linear types (released via `defer` or `Shared.release_mutex_with`), preventing leaked file descriptors, orphaned subprocesses, or lingering `SIGPIPE` guards.
4. **No artificial `max_tokens` caps:** Sanguine passes full model context windows without injecting client-side decode caps.

## Model Context

The model's context is append-only. `AgentSession.sync_context` runs before each request:

- The first request stores the system prompt and tool list in the session tree as an `EntryKind.PromptPrefix`. Every later request sends those same bytes, including after a resume.
- When a skill is loaded, an MCP server is enabled, the mode changes, or an extension is reloaded, the difference is appended as an `EntryKind.ContextUpdate`, which the model sees as a `<context-update>` user message.
- Two things write a new prefix. Until the model has answered, a changed tool list replaces the old one, so a definition the provider refuses can be corrected. After a switch to another provider, reasoning from the previous one is no longer sent, since the new one can't verify it.
- A tool call without a result, left by a killed process or a `/tree` jump, is sent with an "interrupted" result. The session file is not changed.
- Tools added after the prefix are called through `call_tool { name, arguments }`. `unwrap_dispatch` turns that back into a direct call before hooks, approval, and execution see it.
- Assistant turns are replayed exactly as received: Anthropic thinking blocks with their signatures even when empty, and OpenAI output items verbatim (`ContentBlock.ProviderItem`) to the provider that produced them. Chat Completions reasoning goes back only to providers with `replay_reasoning` set, which Kimi and Z.ai need. Tool call IDs that Anthropic would reject are rewritten when a request is encoded, the same way every time.
- `AgentSession.persist` appends new entries to the session file. It writes the whole file again only when the file isn't as it left it. `<id>.lock` next to the file is locked for as long as the session is open, so a second Sanguine refuses to open it.

Changing `system`, `tools`, or an earlier message under a signed thinking block makes Opus 5.6, Sonnet 5.6, Fable 5.2, and Mythos return a 400, and it empties the prompt cache on every model.

Sessions written before this change have no `PromptPrefix`. The next request writes one, and thinking from before it is not sent.

## Turn Control in the TUI

The UI thread only sends commands; the worker in `packages/tui/worker.blood` owns the session, extensions, skills, and MCP servers. `JobState` counts presses of `Esc`, and every command (`Ask`) carries the count from when the user gave it. A press therefore stops whatever was sent before it, running or waiting, and nothing sent after it. Prompts the user typed that haven't been sent go back to the input line. Commands that set something up, such as `/model`, `/tree`, or `/reload`, still run if they were waiting; `Esc` while one runs ends the wait for the extensions or MCP servers it is waiting for at that moment. The UI counts as busy from `WorkerBusy` to `WorkerIdle`, which the worker sends once nothing is left to do, `turn_end` hooks included. Extension widgets and toasts go to the UI through their own task, so they appear while a tool or hook is still running.

Quitting cancels the scope that `worker_loop` runs in. Every RPC wait checks `std.tasks.scope_cancelled()`, so a stuck extension or MCP server doesn't hold up the exit. Cancel notices to HTTP MCP servers get half a second. `finish_session` runs outside that scope, so `session_end` hooks still complete. OAuth refreshes are not cut short.

`y`, `a`, and `n` answer an approval or trust question only when the prompt is empty and the question has been on screen for half a second. Otherwise they are typed into the prompt. With Ctrl, Alt, or Super held they never answer. `Esc` always declines. Questions are numbered, so an answer can't apply to the one that follows, and a question whose call was cancelled is taken down.

## File Tool Limits

`read`, `write`, `edit`, and `grep` refuse the credential stores listed in `packages/core/protected.blood` (Sanguine, Codex, `pi`, Gemini CLI, and Antigravity CLI), after resolving symlinks and also where a store is itself a link to another place in your home directory, and `write` and `edit` refuse `trusted-repos.json`. They also refuse pipes and devices. `AGENTS.md` and a repository's skills are not read when they are symlinks to somewhere outside it. `bash` is not sandboxed: it runs with your permissions and can read those files, but it doesn't inherit API key variables. `McpManager.child_env` is the environment of every child process: `bash`, extensions, and MCP servers.

## Tool Execution, Retries & Lock Hierarchy

- **Pre-stream retries (`packages/llm/retry.blood`):** Transient HTTP 408/429/5xx, network, timeout, and pre-output retryable SSE errors retry up to 5 attempts with exponential backoff + jitter, honoring `Retry-After` (seconds or RFC 9110 HTTP-date) and Gemini `RetryInfo.retryDelay`. Non-retryable error codes (quota, billing, auth, invalid request) and waits over 60 seconds fail fast; once any output delta has streamed, no retry occurs.
- **Parallel tool waves (`packages/agent/tool_calls.blood`):** Consecutive `parallel_safe` calls (`read`, `grep`, `find`, `read_artifact`, `readOnlyHint` MCP tools once approved, and non-mutating extension tools listed in `parallel_safe_tools`) execute in bounded waves of up to 16 concurrent workers while preserving exact model request order and treating non-parallel or approval-gated calls as barriers. MCP `readOnlyHint` never lowers manual-mode approval.
- **Strict lock hierarchy:** `CompositeTools` prepares MCP/extension calls under the outer host mutex, drops it, and executes against per-server/per-extension `Shared<Mutex<...>>` connections (with Streamable HTTP POST I/O completely lock-free across `libcurl`). Lock acquisition always flows `outer -> per-child conn -> outbox/notices`, never in reverse.
- **Post-hook artifact spilling (`packages/agent/tool_output.blood`):** `tool_result` hooks inspect full output (capped at 512 KiB when a hook subscribes) before `spill_oversized` writes `>32 KiB` text to `ArtifactStore`, ensuring redacted or withheld output is never persisted to artifacts.
- **Scoped `bash` session approvals (`packages/agent/bash_approval.blood`):** In manual mode, approving a `bash` call for the session scopes either to the exact command string or to a simple metacharacter-free script's canonical path + SHA-256 content hash (invalidated immediately on any 1-byte edit to the script).
