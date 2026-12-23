# Sanguine — Milestone 2 (Extensibility, Skills, MCP, OAuth & Interop) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build and ship Milestone 2 of **Sanguine** (`slb350/sanguine`), adding full-duplex Tier A JSON-RPC extensions with declarative interactive `pkg/tui` widgets and `/reload`, a SHA-256 repo-local trust gate, lazy Markdown skills, a lazy CUA-ready MCP client (stdio + Streamable HTTP/SSE + base64 image tool outputs + OAuth 2.1), file-locked `~/.sanguine/auth.json` with Codex/ChatGPT PKCE OAuth and coding-plan profiles, strictly read-only Antigravity/`pi`/Codex config interop, and a bundled self-awareness skill + protocol docs — verified by dual independent reviews (`google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh`) before committing, tagging `v0.2.0-m2`, and pushing.

**Architecture:** Extend the acyclic Blood `0.0.19` workspace with two new packages—`sanguine.ext` (repo trust gate, lazy skills, full-duplex `pkg/jsonrpc` + `std.sys.spawn_io` extension host, declarative widget AST, and lazy stdio/HTTP MCP client) and `sanguine.interop` (strictly read-only Antigravity/`pi`/Codex discovery)—while upgrading `sanguine.auth` with `std.sys.Fs.with_lock` + `std.crypto.sha256` PKCE OAuth and `sanguine.tui` with a native declarative widget renderer. Core pure packages (`core`, `llm`) remain `caps: []` with zero FFI; all outbound HTTPS stays on audited system `libcurl` (`sanguine.curl`).

**Tech Stack:** Blood `0.0.19` (`blood`), Blood first-party packages (`jsonrpc`, `toml`, `walk`, `tui`, `terminal`, `md`, `fuzzy`, `diff`, `pty`, `regex`), Blood stdlib (`std.sys.spawn_io`/`IoChild`, `std.sys.Fs.with_lock`, `std.crypto.sha256`, `std.sys.Random`, `std.enc.Base64.UrlNoPad`, `std.sys.Net`), system `libcurl` (`packages/curl`), `gh` CLI (`slb350`).

**Spec:** [docs/superpowers/specs/2026-12-22-sanguine-design.md](../../specs/2026-12-22-sanguine-design.md) *(Section 5.2, 5.5, 5.7, 5.8, and Phase 2 of Section 7)*

## Global Constraints

- **Toolchain floor:** Blood `0.0.19` on macOS 15+ Apple Silicon and Linux x86-64/arm64. Zero `unsafe` in `.blood`; confine local C FFI strictly to `packages/curl`.
- **Audited TLS only for real credentials:** Every OAuth token exchange, token refresh, and remote Streamable HTTP MCP request must travel over `sanguine.curl` (audited system `libcurl`), never unaudited `pkg/tls`.
- **No artificial `max_tokens` caps:** Imported `pi`/Codex model definitions must preserve real served `contextWindow`/`n_ctx` and never inject arbitrary per-request `max_tokens` caps.
- **Secret redaction & file permissions:** `~/.sanguine/auth.json` must be written atomically with mode `0600` under advisory `Fs.with_lock`; OAuth access/refresh tokens, PKCE verifiers, and API keys must never appear in `Show`, logs, diagnostics, or `.jsonl` session files.
- **Read-only external harness interop:** Reading `~/.gemini/`, `~/.agents/skills/`, `~/.pi/agent/`, `.pi/`, `~/.codex/`, and `.codex/` must be strictly read-only—never mutate or create files in those directories. External global rules and `pi`'s `SYSTEM.md` are inspect/import-only, never auto-injected.
- **Fail-closed safety & trust boundaries:** Untrusted repo-local executables require one-time SHA-256 content-hashed approval (and headless `-p` fails closed without `--trust-repo`). `fail_closed` hooks (`tool_call`, `pre_request`) block execution on extension crash/timeout; `fail_open` hooks degrade with a UI toast without crashing the live session. `scope = "infra"` extensions remain active even under `--no-extensions`.
- **Dual-model review gate:** Do not commit or push Milestone 2 until both `google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh` have reviewed the full milestone and all Critical/Important findings are fixed via TDD.

## Review Focus

1. **Concurrent OAuth refresh race & secret leakage:** Parallel processes refreshing an expired Codex/MCP OAuth token must serialize via `Fs.with_lock` without corrupting `~/.sanguine/auth.json` (`0600`), and neither tokens nor PKCE verifiers may appear in `Show` or error strings → pinned in **Task 1**.
2. **Tampered repo-local executable config (post-approval modification):** Modifying a repo's `.sanguine/extensions/` or `.pi/`/`.codex/` MCP command after trust approval must invalidate the stored SHA-256 hash and trigger re-approval (or fail closed in `-p` without `--trust-repo`) → pinned in **Task 2**.
3. **Crashing, hanging, noisy, or re-entrant JSON-RPC extensions:** An extension that exits mid-hook, exceeds its timeout, writes non-JSON noise to stderr, or triggers a recursive `host.run_tool` inside `tool_call` must never deadlock or crash the host (`fail_open` toasts; `fail_closed` denies; re-entrancy guard rejects nested cycles) → pinned in **Task 3**.
4. **CUA-scale MCP image outputs & malformed/oversized payloads:** Decoding valid base64 PNG/JPEG/WebP tool outputs from MCP (`cua-driver` pattern) must store bytes in `ArtifactStore` and emit `ContentBlock.Image`, while malformed base64, unsupported MIME types, or >10 MiB payloads fail cleanly and hung stdio MCP children are reaped → pinned in **Task 4**.
5. **External harness hygiene & partial-corruption isolation:** One malformed config file or dangling symlink in `~/.pi/agent/` or `~/.codex/` must surface as an interop warning without breaking discovery of the other harnesses, external files must never be mutated, and external global rules/`SYSTEM.md` must never enter the prompt automatically → pinned in **Task 5**.

---

## Acyclic Package DAG (Milestone 2 Additions)

```text
sanguine.core (caps: [])
  ├── sanguine.auth (+Fs, Net, Random, Clock: locked auth.json, PKCE OAuth 2.0/2.1)
  ├── sanguine.llm (caps: []: MiniMax coding-plan profile + pi/Codex imported model helpers)
  │     └── sanguine.curl (FFI: add post_json_headers for OAuth & Streamable HTTP MCP)
  ├── sanguine.ext [NEW] (deps: core, auth, curl, jsonrpc, toml, walk)
  │     ├── trust.blood          (SHA-256 ~/.sanguine/trusted-repos.json)
  │     ├── skills.blood         (lazy SKILL.md YAML frontmatter index + load_skill)
  │     ├── widget_schema.blood  (declarative interactive TUI widget AST)
  │     ├── rpc_transport.blood  (full-duplex JSON-RPC 2.0 over std.sys.spawn_io)
  │     ├── host.blood           (Tier A extension host, hooks, tools, /reload, state replay)
  │     └── mcp.blood            (lazy stdio + Streamable HTTP/SSE MCP client, CUA images)
  ├── sanguine.interop [NEW] (deps: core, llm, ext, toml — strictly read-only)
  │     ├── antigravity.blood    (~/.gemini/, ~/.agents/skills/)
  │     ├── pi_interop.blood     (~/.pi/agent/, .pi/)
  │     ├── codex.blood          (~/.codex/, .codex/)
  │     └── report.blood         (precedence merge, inspect/import CLI & /interop view)
  ├── sanguine.tools (+CompositeToolRunner)
  ├── sanguine.agent (+lazy skill/MCP prompt index, full HookBus lifecycle, extension_state replay)
  ├── sanguine.tui (+widget_render.blood, /reload, /skill, /interop, trust modal)
  └── sanguine.cli (+auth login/status/logout, interop inspect/import, docs, --trust-repo, --no-*)
```

---

### Task 1: Locked `auth.json`, PKCE OAuth 2.0/2.1, HTTP Header Capture & Coding-Plan Profiles

**Files:**
- Modify: `packages/curl/c/sanguine_curl.c` (capture response headers via `CURLOPT_HEADERFUNCTION` up to 32 KiB cap)
- Modify: `packages/curl/curl.blood`, `packages/curl/curl_tests.blood`
- Create: `packages/auth/store.blood`, `packages/auth/oauth.blood`
- Modify: `packages/auth/package.blood`, `packages/auth/auth.blood`, `packages/auth/auth_tests.blood`
- Modify: `packages/llm/model.blood`, `packages/llm/llm_tests.blood`

**Interfaces:**
- Produces (`sanguine.curl`):
  - `pub struct HttpResponse { pub status: u16, pub headers: Vec<sanguine.llm.HttpHeader>, pub body: str }`
  - `pub fn post_json_response(url: str, headers: Vec<sanguine.llm.HttpHeader>, body: str, timeout_ms: u64) -> HttpResponse needs { CurlSys } fails { sanguine.llm.TransportError }`
- Produces (`sanguine.auth`):
  - `pub struct OAuthToken { pub access_token: str, pub refresh_token: Option<str>, pub expires_at_ms: u64, pub token_type: str }` (custom redacted `Show`)
  - `pub struct PkcePair { pub verifier: str, pub challenge: str }` (custom redacted `Show`)
  - `pub fn generate_pkce() -> PkcePair needs { std.sys.Random } fails { AuthError }`
  - `pub fn AuthStore.load_token(store_path: str, provider: str) -> Option<OAuthToken> needs { std.sys.Fs } fails { AuthError }`
  - `pub fn AuthStore.save_token_locked(store_path: str, provider: str, move tok: OAuthToken) needs { std.sys.Fs } fails { AuthError }`
  - `pub fn AuthStore.refresh_if_expired(store_path: str, provider: str, now_ms: u64, refresh_fn: |str| -> OAuthToken fails { AuthError }) -> OAuthToken needs { std.sys.Fs } fails { AuthError }`
  - `pub fn run_loopback_pkce_callback(expected_state: str, timeout_ms: u64) -> (u16, str) needs { std.sys.Net, std.sys.Clock }` (split helper: `bind_callback_listener()` + `await_callback(listener, expected_state, timeout_ms)` for deterministic loopback testing!)
  - `pub struct OAuthProviderConfig { pub name: str, pub auth_url: str, pub token_url: str, pub client_id: str, pub scopes: str }` + `codex_oauth_profile()`
- Produces (`sanguine.llm`):
  - Built-in MiniMax coding-plan profile (`minimax/minimax-m2.5`, `MINIMAX_API_KEY`) + `openai-codex` OAuth provider profile (`auth_mode: OAuth`) alongside verified `kimi-coding` & `zai` coding-plan profiles.

- [ ] **Step 1: Write failing tests for HTTP response header capture, PKCE S256 generation, locked `auth.json` concurrent refresh serialization, loopback callback, redacted `Show`, and MiniMax/Codex profiles**
  - `packages/curl/curl_tests.blood`: `"curl post_json_response captures response headers including Mcp-Session-Id"`
  - `packages/auth/auth_tests.blood`: `"generate_pkce computes RFC 7636 S256 challenge and redacts verifier in Show"`, `"AuthStore persists 0600 auth.json under advisory lock and serializes refresh without clobbering"`, `"loopback oauth callback validates state and rejects mismatched state"`
  - `packages/llm/llm_tests.blood`: `"builtin registry includes minimax and openai-codex subscription profiles"`
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/curl/ packages/auth/ packages/llm/` → Expected: FAIL (unbound names / missing profiles).
- [ ] **Step 3: Implement header capture in `sanguine_curl.c`/`curl.blood`, `AuthStore` + PKCE + loopback callback in `packages/auth/{store,oauth}.blood`, and profiles in `packages/llm/model.blood`**
  - Use `std.crypto.sha256` + `std.enc.base64_str(..., .UrlNoPad)` for PKCE S256.
  - Lock `<store_path>.lock` via `std.sys.Fs.with_lock(..., .Exclusive, ...)` and save `<store_path>` via `std.sys.Fs.write` (`0600` atomic replace). Double-check `expires_at_ms` *inside* the lock so only one concurrent caller refreshes!
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/ && blood test packages/curl/ packages/auth/ packages/llm/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(auth): add locked auth.json, PKCE OAuth 2.0/2.1, response headers, and coding-plan profiles"`

---

### Task 2: Repo-Local Trust Gate & Lazy Markdown Skills (`packages/ext`)

**Files:**
- Create: `packages/ext/package.blood` (`deps: [sanguine.core, sanguine.auth, sanguine.curl, jsonrpc, toml, walk]`)
- Create: `packages/ext/trust.blood`
- Create: `packages/ext/skills.blood`
- Test: `packages/ext/ext_tests.blood`

**Interfaces:**
- Consumes: `sanguine.core.{ToolSpec, ToolOutput}`, `std.crypto.sha256`, `std.sys.Fs`, `walk.Walk`.
- Produces (`sanguine.ext`):
  - `pub enum TrustStatus { Trusted, Untrusted { reason: str }, Modified { old_hash: str, new_hash: str } }`
  - `pub fn compute_repo_exec_hash(repo_root: str) -> str needs { std.sys.Fs }` (deterministic sorted SHA-256 over `<repo>/.sanguine/extensions/**`, `<repo>/.pi/{mcp.json,extensions/**}`, `<repo>/.codex/config.toml`)
  - `pub fn check_repo_trust(trust_file: str, repo_root: str) -> TrustStatus needs { std.sys.Fs }`
  - `pub fn record_repo_trust(trust_file: str, repo_root: str, hash: str) needs { std.sys.Fs } fails { std.sys.IoError }`
  - `pub struct SkillEntry { pub name: str, pub description: str, pub path: str, pub source: str }`
  - `pub struct SkillIndex { pub skills: Vec<SkillEntry> }`
  - `pub fn discover_skills(dirs: [(str, str)]) -> SkillIndex needs { std.sys.Fs }` (parses YAML frontmatter `---` `name:` & `description:` only; skips body until requested; higher-precedence dir wins on duplicate name)
  - `pub fn SkillIndex.format_prompt_index(idx: SkillIndex) -> str` (compact `(name, description, path)` table only)
  - `pub fn SkillIndex.load_body(idx: SkillIndex, name: str) -> str needs { std.sys.Fs } fails { NotFound, std.sys.IoError }`

- [ ] **Step 1: Write failing tests for SHA-256 trust approval + tamper invalidation (Review Focus #2) and lazy `SKILL.md` frontmatter discovery/precedence**
  - `packages/ext/ext_tests.blood`:
    - `"repo trust gate approves hashed repo and invalidates immediately when executable config changes"`
    - `"skill discovery indexes YAML frontmatter lazily with repo > user > external precedence and loads full body on demand"`
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/ext/` → Expected: FAIL.
- [ ] **Step 3: Implement `packages/ext/{package.blood, trust.blood, skills.blood}`**
  - Add `jsonrpc` to `package.lock` via `blood pkg add jsonrpc` inside `packages/ext/`.
  - `compute_repo_exec_hash` walks sorted relative paths (deterministic across OS directory ordering) and hashes `rel_path + \0 + content_bytes` with `std.crypto.sha256` -> `std.enc.hex_32`.
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/ext/ && blood test packages/ext/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(ext): add SHA-256 repo trust gate and lazy SKILL.md discovery"`

---

### Task 3: Full-Duplex JSON-RPC Extension Host & Declarative Widget AST (`packages/ext`)

**Files:**
- Create: `packages/ext/widget_schema.blood`
- Create: `packages/ext/rpc_transport.blood`
- Create: `packages/ext/host.blood`
- Modify: `packages/ext/ext_tests.blood`

**Interfaces:**
- Consumes: `jsonrpc.*`, `std.sys.spawn_io` / `std.sys.IoChild`, `sanguine.core.{HookPoint, HookDecision, HookBus, ToolSpec, ToolOutput, InboxEvent}`.
- Produces (`sanguine.ext`):
  - `pub enum ExtScope { User, Infra }`
  - `pub enum FailurePolicy { FailOpen, FailClosed }`
  - `pub struct ExtensionManifest { pub name: str, pub dir: str, pub command: str, pub args: Vec<str>, pub scope: ExtScope, pub capabilities: Vec<str>, pub hooks: Map<str, FailurePolicy>, pub commands: Vec<str>, pub timeout_ms: u64 = 5000 }`
  - `pub enum WidgetSlot { StatusItem, AboveInput, BelowTranscript, Modal, ToolRenderer }`
  - `pub enum WidgetNode { Row { children: Vec<WidgetNode> }, Col { children: Vec<WidgetNode> }, Panel { id: str, title: str, children: Vec<WidgetNode> }, Text { text: str }, Markdown { source: str }, Badge { label: str, tone: str }, Progress { label: str, pct: u64 }, Button { id: str, label: str }, List { id: str, items: Vec<str>, selected: u64 } }` (`@derive(Eq, Show, std.Json)`)
  - `pub struct WidgetUpdate { pub ext: str, pub slot: WidgetSlot, pub node: Option<WidgetNode> }`
  - `pub enum HostCallback { SetWidget(WidgetUpdate), Toast { ext: str, text: str }, AppendState { ext: str, state_json: str }, Steer { text: str }, FollowUp { text: str } }`
  - `pub struct ExtensionHost` with:
    - `ExtensionHost.load(dirs: [str], include_user: bool) -> (ExtensionHost, Vec<str>)` (keeps `scope = "infra"` active even when `include_user == false`!)
    - `ExtensionHost.fire_hook(mut h, point: HookPoint, payload_json: str) -> HookDecision` (enforces per-hook `FailOpen` vs `FailClosed`, timeout, and re-entrancy depth guard!)
    - `ExtensionHost.tool_specs(h) -> Vec<ToolSpec>` & `ExtensionHost.call_tool(mut h, ext_tool: str, args_json: str) -> ToolOutput`
    - `ExtensionHost.handle_command(mut h, cmd: str, args: str) -> Option<str>`
    - `ExtensionHost.send_ui_event(mut h, ext: str, id: str, kind: str, value: str)`
    - `ExtensionHost.replay_state(mut h, states: [(str, str)])` (called on `/tree` & `/reload`)
    - `ExtensionHost.drain_callbacks(mut h) -> Vec<HostCallback>`
    - `ExtensionHost.reload(mut h, states: [(str, str)]) -> Vec<str>`
    - `ExtensionHost.shutdown(move h)` (cleanly terminates all `IoChild` handles!)
  - `pub layer ExtensionHookBus(host: Shared<Mutex<ExtensionHost>>): sanguine.core.HookBus`

- [ ] **Step 1: Write failing tests covering full-duplex JSON-RPC handshake, widget push, tool/command execution, `fail_open` crash isolation, `fail_closed` crash blocking, `infra` scope survival under `--no-extensions`, re-entrancy cycle rejection, and `/reload` state replay (Review Focus #3)**
  - Spawn tiny `/bin/sh` or `python3` inline mock JSON-RPC extensions in `TempDir` inside `packages/ext/ext_tests.blood` so the real `std.sys.spawn_io` + `pkg/jsonrpc` wire path is exercised end-to-end!
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/ext/` → Expected: FAIL.
- [ ] **Step 3: Implement `widget_schema.blood`, `rpc_transport.blood`, and `host.blood`**
  - Framing: newline-delimited JSON-RPC 2.0 on child stdin/stdout; stderr drained boundedly (non-blocking) into a 4 KiB diagnostic ring buffer so noisy extensions never deadlock on full stderr pipes or corrupt stdout JSON!
  - Full-duplex pump: while waiting for a response to a host request `id`, handle incoming child→host JSON-RPC requests/notifications (`ui.set_widget`, `ui.toast`, `session.append_state`, `host.steer`, `host.follow_up`) up to re-entrancy depth guard (`in_hook_depth <= 1`; nested `host.run_tool` inside `tool_call` returns `-32001 Re-entrancy blocked`).
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/ext/ && blood test packages/ext/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(ext): implement full-duplex Tier A JSON-RPC extension host and declarative widget AST"`

---

### Task 4: Lazy CUA-Ready MCP Client (`packages/ext/mcp.blood`)

**Files:**
- Create: `packages/ext/mcp.blood`
- Modify: `packages/ext/ext_tests.blood`

**Interfaces:**
- Consumes: `jsonrpc.*`, `std.sys.spawn_io`/`IoChild`, `sanguine.curl.post_json_response`, `sanguine.auth.AuthStore`, `sanguine.core.{ArtifactStore, ContentBlock, ImageMediaType, ToolSpec, ToolOutput}`.
- Produces (`sanguine.ext`):
  - `pub enum McpTransportKind { Stdio { command: str, args: Vec<str>, env: Vec<(str, str)>, cwd: str }, StreamableHttp { url: str, bearer_env: str, oauth_provider: Option<str> } }`
  - `pub struct McpServerSpec { pub name: str, pub transport: McpTransportKind, pub eager: bool = false, pub source: str = "sanguine" }`
  - `pub struct McpManager` with:
    - `McpManager.new(move servers: Vec<McpServerSpec>) -> McpManager`
    - `McpManager.format_lazy_index(m) -> str` (server names + connection status only on Turn 1; eager servers connect lazily/at init)
    - `McpManager.search(mut m, query: str) -> str` (`mcp_search` tool)
    - `McpManager.enable(mut m, server_name: str) -> Vec<ToolSpec> fails { McpError }` (connects, runs MCP `initialize` + `notifications/initialized` + `tools/list`, caches schemas)
    - `McpManager.enabled_tool_specs(m) -> Vec<ToolSpec>` (prefixed `mcp__<server>__<tool>`)
    - `McpManager.call_tool(mut m, session_id: str, qualified_tool: str, args_json: str) -> ToolOutput needs { ArtifactStore, ... }` (decodes MCP `text` AND base64 `image` blocks → `ArtifactStore.put_bytes` + `ContentBlock.Image` with PNG/JPEG/WebP dimension parsing, rejecting malformed base64 or >10 MiB payloads cleanly!)
    - `McpManager.shutdown(move m)` (reaps all stdio `IoChild` processes)

- [ ] **Step 1: Write failing tests for lazy MCP discovery, stdio `initialize`→`tools/list`→`tools/call` returning a base64 PNG screenshot hydrated into `ArtifactStore` + `ContentBlock.Image` (CUA pattern, Review Focus #4), malformed/oversized base64 rejection, and Streamable HTTP loopback with `Mcp-Session-Id` + Bearer header**
  - `packages/ext/ext_tests.blood`:
    - `"mcp stdio client connects lazily and decodes CUA base64 PNG image tool output into ArtifactStore"`
    - `"mcp client rejects malformed base64 and >10MiB image payloads cleanly"`
    - `"mcp streamable HTTP client sends Bearer token and propagates Mcp-Session-Id"`
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/ext/` → Expected: FAIL.
- [ ] **Step 3: Implement `packages/ext/mcp.blood`**
  - Validate `data` base64 via `std.enc.base64_decode_vec(..., .Standard)` and enforce `<= 10_485_760` bytes BEFORE decoding (`b64.len() > 14_000_000` fails fast!).
  - Support both `application/json` and `text/event-stream` response bodies on Streamable HTTP MCP servers (reusing `sanguine.llm.SseParser` or line scan!).
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/ext/ && blood test packages/ext/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(ext): add lazy CUA-ready stdio and Streamable HTTP MCP client"`

---

### Task 5: Strictly Read-Only Cross-Harness Interop (`packages/interop`)

**Files:**
- Create: `packages/interop/package.blood` (`deps: [sanguine.core, sanguine.llm, sanguine.ext, toml]`, `caps: [.Fs, .Env]`)
- Create: `packages/interop/antigravity.blood`
- Create: `packages/interop/pi_interop.blood`
- Create: `packages/interop/codex.blood`
- Create: `packages/interop/report.blood`
- Test: `packages/interop/interop_tests.blood`

**Interfaces:**
- Consumes: `sanguine.llm.{ModelSpec, ProviderKind, ThinkingLevel}`, `sanguine.ext.{SkillEntry, McpServerSpec}`.
- Produces (`sanguine.interop`):
  - `pub struct RoleDef { pub name: str, pub description: str, pub model: Option<str>, pub tools: Vec<str>, pub path: str, pub source: str }`
  - `pub struct InspectOnlyRule { pub harness: str, pub path: str, pub byte_len: u64 }`
  - `pub struct InteropInventory { pub models: Vec<ModelSpec>, pub mcp_servers: Vec<McpServerSpec>, pub skill_dirs: Vec<(str, str)>, pub roles: Vec<RoleDef>, pub inspect_only_rules: Vec<InspectOnlyRule>, pub warnings: Vec<str> }`
  - `pub struct InteropMountConfig { pub antigravity: bool = false, pub pi: bool = false, pub codex: bool = false }` (opt-in under `[interop]` in `~/.sanguine/config.toml`)
  - `pub fn discover_all(home: str, repo_root: str, mounts: InteropMountConfig) -> InteropInventory needs { std.sys.Fs }`
  - `pub fn format_inspect_report(inv: InteropInventory) -> str` (never prints raw API keys!)
  - `pub fn import_rule_snippet(src_path: str, dest_agents_md: str) -> str needs { std.sys.Fs } fails { std.sys.IoError }` (explicit user-invoked import ONLY; never writes to `src_path`!)

- [ ] **Step 1: Write failing tests covering Antigravity (`mcp_config.json`, `~/.agents/skills/`), `pi` (`models.json` with `samplingParams`/`thinkingLevelMap`, `mcp.json`, `agents/*.md`), Codex (`config.toml` `[mcp_servers.*]` stdio+HTTP & `[model_providers.*]`), precedence (`repo .sanguine/` > `~/.sanguine/` > external), partial-corruption isolation, zero writes to external dirs, and global-rule non-injection (Review Focus #5)**
  - `packages/interop/interop_tests.blood` using `std.sys.MemFs` with synthetic fixture trees mirroring real `~/.gemini/`, `~/.pi/agent/`, and `~/.codex/` layouts.
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/interop/` → Expected: FAIL.
- [ ] **Step 3: Implement `packages/interop/{package.blood, antigravity.blood, pi_interop.blood, codex.blood, report.blood}`**
  - Map `pi`'s `samplingParams` (including nested `chat_template_kwargs`) cleanly into `ModelSpec.extra_body_json`, redact any literal `apiKey` in `models.json` (never include in reports/logs; prefer env var reference if `$VAR` or read-only lookup).
  - Add `[interop]` TOML parsing (`antigravity`, `pi`, `codex` booleans) to `packages/llm/config.blood` (`SanguineConfig.interop`).
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/interop/ && blood test packages/interop/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(interop): add strictly read-only Antigravity, pi, and Codex config discovery"`

---

### Task 6: Agent Loop & Composite Tool Integration (`packages/tools`, `packages/agent`)

**Files:**
- Create: `packages/tools/composite.blood`
- Modify: `packages/agent/package.blood` (if needed — keep `sanguine.agent` clean by passing lazy skill/MCP index strings + `ToolRunner` & `HookBus` services so `sanguine.agent` doesn't gain heavy process/net deps!)
- Modify: `packages/agent/prompt.blood`, `packages/agent/engine.blood`, `packages/agent/engine_tests.blood`

**Interfaces:**
- Produces (`sanguine.tools` / `sanguine.ext` composition in `cli`):
  - `pub struct DynamicToolDefs`: specs for `load_skill`, `mcp_search`, `mcp_enable`, enabled MCP tools, and Tier A extension tools.
  - `PromptAssembler` (`packages/agent/prompt.blood`): accepts `lazy_skill_index: str` and `lazy_mcp_index: str` placed in the **static Turn 1 prefix** (cache-stable!), plus `loaded_skills: Vec<(str, str)>` placed in the dynamic tail.
  - `AgentSession`: adds `pub lazy_skill_index: str = ""`, `pub lazy_mcp_index: str = ""`, and helper `AgentSession.extension_states_on_branch(s) -> Vec<(str, str)>` for `/tree` & `/reload` `state_restore` replay!
  - `AgentSession.append_extension_state(mut s, ext: str, state_json: str, ts_ms: u64)` appends `EntryKind.ExtensionState` onto `.jsonl`.

- [ ] **Step 1: Write failing tests verifying cache-stable static prefix with lazy skill/MCP index, `extension_states_on_branch` replay after branching, and `fail_closed` `PreRequest`/`ToolCall` hook denials in `engine_tests.blood`**
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/agent/` → Expected: FAIL.
- [ ] **Step 3: Implement prompt index placement, `extension_states_on_branch`, and `append_extension_state` in `packages/agent/{prompt,engine}.blood`**
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/agent/ && blood test packages/agent/` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(agent): wire lazy skill/MCP prompt index, extension_state replay, and full hook enforcement"`

---

### Task 7: Declarative TUI Widget Renderer, `/reload`, `/skill`, `/interop`, Trust Modal & CLI Commands (`packages/tui`, `packages/cli`)

**Files:**
- Create: `packages/tui/widget_render.blood`
- Modify: `packages/tui/package.blood`, `packages/tui/state.blood`, `packages/tui/overlays.blood`, `packages/tui/app.blood`, `packages/tui/tui_tests.blood`
- Modify: `packages/cli/package.blood`, `packages/cli/args.blood`, `packages/cli/main.blood`, `packages/cli/cli_tests.blood`

**Interfaces:**
- Produces (`sanguine.tui`):
  - `pub fn draw_widget_node(node: sanguine.ext.WidgetNode, ext: str, mut v: tui.View<UiMsg>)` (sanitizes all strings with `v.text_untrusted`, maps `Panel`/`Row`/`Col`/`Badge`/`Progress`/`Button`/`List`/`Markdown` directly to `pkg/tui` + `tui.kit` widgets, emits `UiMsg.ExtWidgetEvent { ext, id, kind, value }` on click/select!)
  - New `OverlayKind` variants: `Interop`, `RepoTrust { repo_root: str, hash: str, reason: str }`
  - New slash commands: `/reload`, `/skill:<name>`, `/interop`
- Produces (`sanguine.cli`):
  - New CLI commands & flags:
    - `sanguine auth login <codex|...>`, `sanguine auth status`, `sanguine auth logout <provider>`
    - `sanguine interop inspect`, `sanguine interop import <path>`
    - `sanguine docs [topic]` (prints bundled `extension-protocol`, `architecture`, or `skill` self-awareness docs)
    - `--trust-repo`, `--no-extensions`, `--no-skills`, `--no-mcp`

- [ ] **Step 1: Write failing tests for declarative `WidgetNode` rendering & `tui.audit_frame` cleanliness, `/reload` + `/skill:<name>` + `/interop` slash dispatch, repo-trust modal `[y]/[n]`, CLI `auth`/`interop`/`docs`/`--trust-repo`/`--no-*` arg parsing, and headless `-p` fail-closed on untrusted repo**
  - `packages/tui/tui_tests.blood` & `packages/cli/cli_tests.blood`.
- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/tui/ packages/cli/` → Expected: FAIL.
- [ ] **Step 3: Implement `widget_render.blood`, wire `ExtensionHost` + `McpManager` + `SkillIndex` + `InteropInventory` + `CompositeToolRunner` in `packages/tui/` and `packages/cli/`**
  - Ensure `scope = "infra"` extensions stay loaded even when `--no-extensions` is passed!
  - Ensure `ExtensionHost` callbacks (`SetWidget`, `Toast`, `AppendState`, `Steer`, `FollowUp`) wake the TUI via `WakeChannel`!
- [ ] **Step 4: Run verification**
  - Run: `blood check && blood lint packages/ && blood test` → Expected: PASS, 0 lint findings.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(tui,cli): add declarative widget renderer, /reload, /skill, /interop, auth CLI, and trust gate"`

---

### Task 8: Self-Awareness Skill, Protocol Docs, Starter Extension Templates, Dual-Model Review & Tag `v0.2.0-m2`

**Files:**
- Create: `docs/extension-protocol.md` (exact JSON-RPC 2.0 methods, hook payloads, failure policies, `infra` scope, declarative widget JSON schema)
- Create: `docs/architecture.md` (package map, capability boundaries, Blood `0.0.19` conventions)
- Create: `skills/sanguine/SKILL.md` (bundled self-awareness skill teaching Sanguine how to author, test, and `/reload` extensions, skills, and MCP entries for itself)
- Create: `extensions/examples/hello-widget-python/{extension.toml,main.py}` (working starter JSON-RPC extension with a tool, slash command, and live status widget!)
- Modify: `README.md` (update Highlights & Roadmap for Milestone 2 shipped!)

- [ ] **Step 1: Write `docs/extension-protocol.md`, `docs/architecture.md`, `skills/sanguine/SKILL.md`, and `extensions/examples/hello-widget-python/`**
- [ ] **Step 2: Write an integration test in `packages/ext/ext_tests.blood` that loads and exercises the real `extensions/examples/hello-widget-python/` starter extension (handshake → widget push → tool call → `/reload`)**
- [ ] **Step 3: Run full verification & build native binary**
  - Run: `blood check && blood lint packages/ && blood test && blood build sanguine.cli.main -o ./target/sanguine`
  - Smoke-test `./target/sanguine docs`, `./target/sanguine auth status`, `./target/sanguine interop inspect` (verifying zero secrets printed and zero external files touched!).
- [ ] **Step 4: Dual-model independent review (`google/gemini-4-carbon:xhigh` + `anthropic/claude-opus-5-6:xhigh`)**
  - Dispatch both reviewers read-only against the Milestone 2 diff + Review Focus #1–#5.
  - Resolve every confirmed Critical and Important finding in ONE TDD-verified fix pass (`RED→GREEN` + full green suite + 0 lint findings).
- [ ] **Step 5: Commit, tag `v0.2.0-m2`, and push to `slb350/sanguine`**
  - `git tag -a v0.2.0-m2 -m "Sanguine v0.2.0-m2 — Milestone 2: Extensions, Skills, CUA-ready MCP, PKCE OAuth & Interop"`
  - `git push origin main && git push origin v0.2.0-m2`

---

## Self-Review Checklist
- **Spec coverage:** Every Phase 2 deliverable in Section 7 of `2026-12-22-sanguine-design.md` maps 1:1 to Tasks 1–8 (Tier A full-duplex JSON-RPC extensions + interactive widgets + `/reload` → Tasks 3 & 7; repo trust gate → Tasks 2 & 7; lazy Markdown skills → Tasks 2, 6, 7; lazy CUA-ready MCP client with image results + OAuth 2.1 → Tasks 1, 4, 6; Codex PKCE OAuth + locked `auth.json` + coding-plan profiles → Tasks 1 & 7; read-only Antigravity/`pi`/Codex interop → Tasks 5 & 7; bundled self-awareness skill + starter templates → Task 8).
- **Blood `0.0.19` API verification:** Every stdlib & package primitive named (`jsonrpc`, `std.sys.spawn_io`/`IoChild`, `std.sys.Fs.with_lock`, `std.crypto.sha256`, `std.sys.Random`, `std.enc.Base64.UrlNoPad`, `std.sys.Net.listen`) was verified directly against the installed Blood `0.0.19` toolchain.
- **Type & dependency consistency:** Package graph remains strictly acyclic (`core -> auth/llm/curl -> ext -> interop -> tools/agent -> tui -> cli`) with zero FFI outside `packages/curl` and Blood first-party `pty`/`terminal`.
