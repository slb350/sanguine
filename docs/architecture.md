# Sanguine Workspace Architecture

Sanguine is organized as a strictly acyclic 10-package **Blood `0.0.19`** workspace using Blood's compile-time capability attenuation (`caps`) and typed effects (`needs` / `provide`).

## Package Dependency DAG

```text
sanguine.core      (caps: []) — messages, .jsonl SessionTree, ArtifactStore, HookBus, ExecutionMode, pure MCP specs
  ├── sanguine.auth    (caps: [.Env, .Process, .Fs, .Net, .Random, .Clock, .Scheduler])
  │     └── env/cmd resolver, file-locked 0600 auth.json, RFC 7636 PKCE OAuth 2.0/2.1
  ├── sanguine.llm     (caps: []) — ModelRegistry, TOML config, WHATWG SSE, Anthropic & OpenAI/Local codecs
  │     └── sanguine.curl (FFI: system libcurl) — audited OS TLS streaming + response header capture
  ├── sanguine.ext     (deps: core, auth, llm, curl, jsonrpc, toml, walk)
  │     ├── trust.blood          — SHA-256 ~/.sanguine/trusted-repos.json gate
  │     ├── skills.blood         — lazy YAML-frontmatter SKILL.md index
  │     ├── widget_schema.blood  — bounded declarative TUI widget AST
  │     ├── rpc_transport.blood  — full-duplex newline JSON-RPC 2.0 over linear std.sys.IoChild
  │     ├── host.blood           — Tier A extension host, hooks, re-entrancy guard, /reload
  │     └── mcp.blood            — lazy stdio & Streamable HTTP/SSE MCP client, CUA base64 images
  ├── sanguine.interop (caps: [.Fs, .Env] ONLY — compile-time proof of zero Net/Process/FFI!)
  │     └── strictly read-only discovery of Antigravity (~/.gemini/), pi (~/.pi/agent/), Codex (~/.codex/)
  ├── sanguine.tools   (deps: core, diff, pty, regex, walk) — read, write, edit, bash, grep, find, lazy discovery specs
  ├── sanguine.agent   (deps: core, llm) — cache-stable PromptAssembler, cancellable/steerable AgentLoop
  ├── sanguine.tui     (deps: core, auth, llm, agent, ext, interop, tui, terminal, md, fuzzy)
  │     └── inline-first + fullscreen TUI, declarative widget renderer, /reload, /skill, /interop, trust modal
  └── sanguine.cli     (entry binary: target/sanguine) — CompositeTools, auth/interop/docs/models/doctor CLI
```

## Security & Safety Guarantees

1. **Zero `unsafe` in `.blood`:** The only C code in the repository is the minimal C11 `libcurl` wrapper in `packages/curl/c/sanguine_curl.c`, ensuring all real cloud API keys, OAuth exchanges, and remote MCP requests travel over audited OS TLS.
2. **Compile-time capability isolation:**
   - `sanguine.core` and `sanguine.llm` declare `caps: []` — pure logic, 100% deterministic.
   - `sanguine.interop` declares `caps: [.Fs, .Env]` — Blood proves at compile time it cannot spawn processes or open sockets.
3. **Linear resource cleanup:** `CurlTransfer`, `pty.Pty`, `std.sys.IoChild`, `RpcProc`, `ExtensionHost`, and `McpManager` are linear types (released via `defer` or `Shared.release_mutex_with`), preventing leaked file descriptors, orphaned subprocesses, or lingering `SIGPIPE` guards.
4. **No artificial `max_tokens` caps:** Sanguine passes full model context windows without injecting client-side decode caps.
