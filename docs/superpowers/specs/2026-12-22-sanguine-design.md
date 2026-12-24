# Sanguine — Design Document

- **Date:** 2026-12-22, revised 2026-12-23 (append-only context after M2; features adopted from the Antigravity CLI 1.0-1.6.3 changelog; Vials capability bundles added to Phase 4; compaction, checkpoint, and Vial rules tightened after the Milestone 3 plan review)
- **Status:** Milestones 1 and 2 shipped; Milestone 3 planned in `docs/superpowers/plans/2026-12-23-sanguine-milestone-3.md`
- **Target Repository:** Public open-source GitHub repo (`sanguine`, MIT license, created via `gh` after design approval; this spec will be committed to `docs/superpowers/specs/2026-12-22-sanguine-design.md`)
- **Language / Toolchain:** Blood `0.0.19` (macOS Apple Silicon primary, Linux x86-64/arm64 secondary)

---

## 1. Intent & Why

**Sanguine** is a fast, inspectable, daily-driver terminal coding agent harness written natively in **Blood**, inspired by `pi`'s radical clarity and self-extensibility while solving daily-driver pain points around mixed cloud/OpenRouter/local model fleets, intelligent context compaction, multi-session orchestration, and cross-harness config sprawl.

This is **not** a throwaway language toy. It is designed to be used daily for real software engineering across direct cloud APIs, coding-plan / OAuth subscriptions (where permitted), OpenRouter, and local inference servers, while taking genuine advantage of Blood's strengths: native performance, zero GC, `pkg/tui` retained-frame rendering, `pkg/jsonrpc`, `pkg/pty`, `pkg/diff`, `pkg/md`, and compile-time typed effects (`needs`/`provide`) for deterministic testing and model checking.

---

## 2. Goals, Non-Goals, and Anti-Goals

### Goals
1. **Daily-driver reliability across cloud, subscription/coding-plan, OpenRouter, and local models** — First-class support for Anthropic, OpenAI (Chat Completions & Responses), Gemini, OpenRouter, coding-plan subscriptions (OpenAI Codex OAuth, Moonshot/Kimi, Z.ai, MiniMax), and local servers (Strata, oMLX, llama.cpp, Ollama) with exact `provider/model:thinking` selectors, strict mid-session pinning, custom per-model request fields (`chat_template_kwargs`, `samplingParams`), and real served `n_ctx` accounting.
2. **Easy extensibility from day one (including custom interactive TUI widgets)** — Easy to add APIs, CLIs, MCP servers (including open-source CUA over MCP), Markdown skills, lifecycle hooks (`pre_compact`, `pre_request`/`post_request`, tool/turn/session hooks), slash commands, and `pi`-style interactive TUI widgets.
3. **Self-aware harness (like `pi`)** — Sanguine ships with its own concise docs, extension protocol spec, Blood SDK references, and skill conventions so you can ask Sanguine inside a session to build, test, and `/reload` a new extension or skill for itself.
4. **Pre-compaction & three-tier smart compaction with native decision model support** — Lossless observation masking / tool-output & image offloading first, then `pre_compact` hooks + a dedicated first-class **decision model** role for boundary judgment and structured state extraction, written reversibly onto a `pi`-style `.jsonl` session tree.
5. **Native multi-session & subagent orchestration** — Spin up child Sanguine sessions (blocking single/parallel/chain to start, architected for future async wakeups) with lean default context, explicit per-role model pins, idle-stall watchdogs, optional git worktree isolation, and live actionable peer-to-peer messaging with other running Sanguine sessions.
6. **Cross-harness config visibility** — Strictly read-only discovery and optional mounting/importing of existing **Gemini / Antigravity**, **`pi`**, and **Codex** setups (skills, MCP servers, repo `AGENTS.md`, model/role definitions) without mutating their files.
7. **Multimodal inputs & CUA-ready MCP pipeline** — Typed content blocks supporting images (PNG/JPEG/WebP via `read` and MCP tool outputs such as open-source CUA screenshots) from Phase 1.
8. **Deterministic testability & verification** — Exercise the agent loop, SSE parsers, compaction state machine, cancellation, and TUI offline via Blood's `provide` test layers (`MemFs`, `Clock.Fixed`, `Tasks.Deterministic`, `LlmTransport.Stub`, `tui.TestApp`, and `pkg/verify`).

### Non-Goals (for v1)
- **Not a hosted/cloud multiplayer platform** (no remote container "Orbs", cloud sync, or web UI in v1; native macOS `pkg/ui` GUI is deferred past v1).
- **Not a 1:1 JS/TS drop-in runner for `pi` TypeScript extensions** (Sanguine discovers `pi` configs/skills/MCPs/models/roles and lets you wrap scripts over JSON-RPC rather than embedding a Node/JS VM).
- **No unsupported consumer-subscription scraping/spoofing** — Anthropic and Gemini consumer subscriptions stay on their own harnesses; Sanguine uses API keys for Anthropic/Gemini while supporting OAuth/subscription flows for providers that allow third-party harness access (Codex/ChatGPT OAuth, Moonshot/Kimi, Z.ai, etc.).
- **No bespoke built-in GUI/CUA driver in v1** — CUA integration rides on open-source CUA via MCP (enabled natively by Sanguine's lazy MCP client + image-bearing MCP tool results).
- **No standalone inference proxy/gateway** — Sanguine consumes local/cloud/router endpoints and provides capacity/lease hooks rather than duplicating a proxy server.
- **No Windows native support in v1** (Blood Windows is experimental in `0.x`; target macOS Apple Silicon first, Linux x86-64/arm64 second).
- **No persistent interactive REPL PTY sessions or live TUI keyboard passthrough into `bash` in v1** **[Our call]** — `pkg/pty` is used for unbuffered streaming, color, and clean process-group cancellation first; `pkg/vt` interactive focus passthrough is deferred.

- **No plugin marketplace, voice input, remote agents, or swarm board.** Antigravity CLI ships these; none of them helps a single-user terminal harness enough to carry.

### Anti-Goals (what would make Sanguine fail even if it compiles)
- **Hidden prompt bloat or opaque magic** — Never silently inject giant system prompts, auto-connect every MCP schema on Turn 1, auto-inject contradictory external global rules, or silently fall back/downgrade models mid-session.
- **Artificial `max_tokens` caps** — Never impose arbitrary per-request `max_tokens` / `max_completion_tokens` caps; honor the model's real served context window and only pass a fitted value when a provider API requires the parameter.
- **Fragile live-session crashes from extensions** — A buggy UI/telemetry extension must never trap/crash the host coding session (while explicit `fail_closed` safety guards and lease hooks must never silently bypass on failure).
- **Unaudited TLS handling real credentials** — Never send real cloud/OpenRouter/OAuth credentials over Blood's unaudited pre-alpha `pkg/tls` by default.
- **Mutating other harnesses' config directories** — Reading Antigravity / `pi` / Codex configs (and auth files) must be strictly read-only.

---

## 3. Technical Constraints (Blood `0.0.19` Realities)

Verified directly against Blood `0.0.19` (`anomalyco/blood`):
- **Early pre-alpha compiler:** Zero backward compatibility before Blood `1.0`; ownership checker has known gaps. Pin the Blood toolchain version in the repo and isolate Blood-version-sensitive code behind small internal modules.
- **No runtime scripting VM & second-class closures:** Closures must be passed inline at call sites and cannot declare `fails`. Runtime extensibility cannot store arbitrary closures in maps.
- **Pure-Blood `pkg/tls` is unaudited & `pkg/http` is IPv4-only:** `pkg/tls` has 21 known `false_accept` X.509 xfails and `SECURITY.md` warns against production use. Default outbound HTTPS uses audited system **`libcurl`** via Blood's `extern service` + `Ffi`, abstracted behind a Blood `LlmTransport` service.
- **`pkg/tui` natively supports inline viewports (`RunConfig { alt_screen: false, inline_rows }`):** Verified in `pkg/tui/runtime.blood`—inline mode automatically disables mouse tracking so native terminal scrollback/copy/paste work while rendering a dynamically sized retained viewport at the bottom.
- **`pkg/git` is read-only:** Use `pkg/git` for fast zero-shell-out repo status/diff/index/rev reads; invoke external `git` against an isolated shadow `GIT_DIR` for writing/restoring checkpoints and managing ephemeral worktrees.
- **No imports yet in Blood:** Everything outside `@prelude` uses qualified paths; keep namespace hierarchies short and clean (`sanguine.*`).
- **Explicit FFI boundaries:** Keep local FFI confined to a small, auditable transport package (`packages/curl`) plus Blood's first-party `pty` and `terminal` packages.

---

## 4. Approaches Considered

| Approach | Core Idea | Trade-offs | Decision |
|---|---|---|---|
| **1. Hybrid: Blood Core + Bidirectional JSON-RPC/Declarative-Widget Extensions + Native Blood Escape Hatch** | Core loop, TUI (`pkg/tui`), compaction, checkpoints, and peer Unix-socket session mesh in Blood. Extensions run out-of-process over full-duplex JSON-RPC 2.0 (any language) with hooks, tools, slash commands, host callbacks, and a declarative interactive TUI widget tree rendered natively by `pkg/tui`. Optional compiled Blood extensions for raw `tui.canvas` / zero-IPC hooks. `libcurl` FFI default behind `LlmTransport` service. | **Pros:** Crash-isolated extensions; instant `/reload` with zero recompile; Sanguine can easily write & test extensions in Blood or scripting languages even as Blood `0.0.x` evolves; unifies MCP + extensions over `pkg/jsonrpc`; safe OS TLS. **Cons:** Must maintain a declarative widget protocol; two extension tiers to document. | **Selected** (by user) |
| **2. Pure Blood-Only Extensions (`--emit dylib` / Incremental Rebuild)** | Every extension is compiled `.blood` against a Blood SDK with direct `tui.View<Msg>` access, hot-loaded via Blood's `--dev --emit dylib`. | **Pros:** Single language; no wire widget protocol; direct `tui.canvas` access. **Cons:** `--emit dylib` is dev-mode and ABI-coupled to pre-alpha compiler builds; an extension trap kills the live session; higher LLM friction authoring Blood UI extensions on the fly. | Rejected |
| **3. Persistent Daemon + Embedded QuickJS Runtime** | Always-on Blood daemon (`sanguined`) + embedded QuickJS-NG via C FFI for in-process JS extensions like `pi`. | **Pros:** Closest to `pi`'s JS extension DX; central daemon for attach/detach. **Cons:** Pulls a C JS VM and large FFI bridge into a Blood codebase; heavy v1 complexity before reaching a daily driver. | Rejected |

---

## 5. Architecture & Subsystem Design

> **Decision Provenance:** Choices explicitly decided by Steve are unmarked; engineering defaults filled in by us are marked **[Our call]** so Steve can verify or override them.

### 5.1 Workspace Layout & Open-Source Repo

**[Our call]** Organize `sanguine` as a Blood workspace (`workspace.blood`) split into cohesive packages with strict Blood capability boundaries (`caps`) so pure logic stays `caps: []` and fully deterministic-testable:

```text
sanguine/
├── workspace.blood
├── README.md
├── LICENSE                          # MIT [Our call: matches Blood]
├── AGENTS.md                        # Repo & Blood conventions for coding agents
├── docs/
│   ├── superpowers/specs/           # Design specs (this document committed here)
│   ├── architecture.md              # Self-awareness reference bundled/read by Sanguine
│   ├── extension-protocol.md        # Full-duplex JSON-RPC extension & widget spec
│   └── config.md                    # Models, auth, roles, hooks, interop reference
├── skills/
│   └── sanguine/                    # Bundled self-awareness skill (building extensions/skills)
├── packages/
│   ├── core/                        # Canonical multimodal Message/ContentBlock, events, session tree (.jsonl), tool registry (caps: [])
│   ├── llm/                         # Provider wire codecs (Anthropic, OpenAI Chat/Responses, Gemini), SSE parser, model registry, LlmTransport service
│   ├── auth/                        # Static/env/api_key_cmd resolution, PKCE OAuth flows (Codex, remote MCP 2.1), file-locked ~/.sanguine/auth.json
│   ├── curl/                        # Thin C FFI libcurl streaming transport layer implementing LlmTransport (local FFI package)
│   ├── tools/                       # Built-in tools: read (text + PNG/JPEG/WebP), write, edit (pkg/diff), bash (pkg/pty), grep/find, checkpoint/rewind
│   ├── compaction/                  # Tier 0 observation/image masking, Tier 1 pre_compact + decision model extractor, Tier 2 tree checkpointing
│   ├── ext/                         # Full-duplex JSON-RPC extension host, declarative widget codec, lazy MCP client (with image outputs), native-ext loader
│   ├── interop/                     # Read-only config/skill/MCP/model/role discovery & inspect/import for Antigravity/Gemini, pi, Codex
│   ├── mesh/                        # Peer Unix-socket session bus (~/.sanguine/run/<id>.sock), blocking subagent runner + async wakeup inbox seam
│   ├── tui/                         # Inline-first + fullscreen pkg/tui app, VList transcript, markdown/syntax, /tree, /context HUD, widget renderer
│   └── cli/                         # Entrypoint binary `sanguine`: TUI, --print, --json, --rpc, auth, models, msg, sessions, interop, ext, doctor
└── extensions/                      # Starter/reference extensions (e.g., fleet-lease, custom picker)
```

### 5.2 Model, Provider, Auth & Transport Layer (`packages/llm`, `packages/auth`, `packages/curl`)

- **`LlmTransport` Blood service:** Pure request/stream/cancel abstraction (`open_stream(req, cancel) -> Stream`).
  - **Default live layer (`sanguine.curl.Live`):** Thin C shim (~250 LOC) around system `libcurl` (`curl_multi` + non-blocking poll/write callbacks) giving audited OS TLS, HTTP/2, IPv4+IPv6, proxy env support, and instant `CancelToken` abort.
  - **Optional pure-Blood layer (`sanguine.llm.PureHttp`):** Wraps Blood's `pkg/http` (`allow_http: true`, `allow_private_ips: true`) for zero-FFI local-only/offline builds.
  - **Test layer (`sanguine.llm.Stub`):** Replays recorded SSE transcripts and injected faults (429, 5xx, mid-stream drops) deterministically offline.
- **Retries:** A 429, 5xx, or connection failure before any output has streamed is retried with exponential backoff and jitter, waiting at least as long as the server says, in `Retry-After` or, as Gemini does, in the error body. Errors that waiting can't fix (exhausted quota, billing, authentication, invalid request) stop at once. The provider's error code decides which kind it is, not words in the message: Gemini mentions billing for per-minute limits too. Compaction requests use the same retries. The status line shows the attempt and the wait, and `Esc` ends it. **[Our call]** Five attempts, and a server delay over 60 seconds is reported instead of slept through. `TransportError` has to carry the provider's error code and `Retry-After`; today it has only the status and the body.
- **Wire adapters (all streaming SSE + multimodal content blocks):**
  1. **Anthropic Messages** (`/v1/messages` — API key auth, native thinking blocks, prompt-cache `cache_control`, image blocks, tool use).
  2. **OpenAI Chat Completions** (`/v1/chat/completions` — OpenAI, **OpenRouter**, **Moonshot/Kimi**, **Z.ai**, MiniMax, and local servers like Strata / llama.cpp / oMLX / Ollama; supports per-model `extra_body` fields such as `chat_template_kwargs`, `samplingParams`, OpenRouter routing headers).
  3. **OpenAI Responses** (`/v1/responses` — reasoning items, OpenAI API + Codex/ChatGPT OAuth backend endpoint).
  4. **Gemini API** (Google `generativelanguage` API key streaming, function calling, image parts).
- **Authentication (`packages/auth`):**
  - **Static credentials:** Environment variables, `config.toml` references (never raw secrets printed in logs/errors), and `api_key_cmd` (e.g., `op read` / Keychain / pass lookup).
  - **Coding-plan & subscription support (where third-party harnesses are permitted):**
    - Built-in provider profiles for **Moonshot/Kimi** coding plan, **Z.ai/GLM** coding plan, MiniMax, and OpenRouter.
    - **Native OAuth 2.0 + PKCE** (`sanguine auth login <provider>`) for **OpenAI Codex / ChatGPT** subscription auth AND **remote Streamable HTTP MCP OAuth 2.1**, launching a local loopback callback server and persisting tokens exclusively under **`~/.sanguine/auth.json` (`0600`)** with advisory file-lock coordination so parallel subagents safely serialize token refreshes without ever mutating `~/.codex/auth.json` or `~/.pi/agent/auth.json`.
  - **Anthropic & Gemini:** API-key auth only (no unsupported consumer-subscription spoofing).
- **Authoritative Model Registry & Fail-Closed Validation **[Our call]**:**
  - Merged registry built from: (1) small curated built-in frontier catalog (Anthropic, OpenAI, Gemini, Kimi, Z.ai, MiniMax with real `n_ctx`, `max_output_tokens`, and thinking-level support), (2) on-demand cached OpenRouter `/api/v1/models` (`sanguine models refresh`), (3) live local `/v1/models` `n_ctx` probing, (4) read-only mounted `pi`/`codex` model definitions, and (5) user `config.toml` definitions/overrides (highest precedence, so brand-new models can be added immediately).
  - Exact `provider/model:thinking` selectors (`off`, `minimal`, `low`, `medium`, `high`, `xhigh`, `max`) **fail closed** against this merged registry before any request or child launches.
  - **Strict session pinning:** Turns 2..N stay pinned to the session's active `provider/model:thinking` unless explicitly switched by `/model` or an explicitly permitted extension call.
  - **Named model roles** in `~/.sanguine/config.toml`: `default`, **`decision`** (native decision model for compaction & lightweight judging; unless it is set, the session's own model does this, so a transcript never goes to a provider the user didn't choose), and `roles.<name>` (subagent role pins).
  - **Token policy:** Track real served `n_ctx`; **never set artificial per-request `max_tokens` caps** (omit when optional; when required by an API such as Anthropic Messages, fit to `min(model.max_output_tokens, remaining_context)`).
  - **Capacity/lease hook seam:** Pair **`pre_request`** with guaranteed **`post_request`** (always fires on success, error, or `CancelToken` abort via `defer`) so an `infra` extension can acquire/heartbeat/release `inference-fleet` or local-slot leases cleanly.

### 5.3 Core Agent Loop, Built-in Tools & Safety (`packages/core`, `packages/tools`)

- **Canonical multimodal `Message` & `ContentBlock`:** From Phase 1, messages and tool results hold typed content blocks (`Text`, `Thinking`, `ToolUse`, `ToolResult`, `Image { media_type, artifact_id, width, height, bytes_ref }`, `ArtifactRef`), enabling both `read` on PNG/JPEG/WebP and image-returning MCP tools (including open-source CUA screenshots).
- **Minimal core toolset:**
  - `read` — text reads with line ranges and no line-number prefixes (they add 10.7% to this repository's text, and `edit` matches on content), plus image attachment support for PNG/JPEG/WebP (bounded size, stored in session artifacts); binary detection for non-image binaries.
  - `write` — atomic write (`std.sys.Fs.write_atomic`) with parent dir creation. Replacing a CRLF file keeps CRLF.
  - The file tools never open the credential stores of Sanguine, Codex, `pi`, Gemini CLI, or Antigravity CLI, including through a symlink, and can't edit `trusted-repos.json`. `bash` runs with the user's own permissions and has no such limit.
  - `edit` — exact/whitespace-aware targeted edit powered by `pkg/diff` (`edit_matches` / `edit_apply`), preserving line endings and returning a unified diff (`diff.format_unified`).
  - `bash` — **[Our call]** one-shot shell execution via `pkg/pty` (for unbuffered streaming, ANSI color, and clean process-group `Esc` signal escalation: `SIGTERM` → 5s grace → `SIGKILL`), with bounded model-visible output (full stdout/stderr spilled to a session artifact) and dual wall-clock + idle-stall timeouts. *(Interactive keyboard passthrough / `pkg/vt` deferred past v1.)*
  - Optional built-in fast read-only tools: `grep` (`pkg/regex` + `pkg/walk` `.gitignore`-aware), `find` (`pkg/walk`), `read_artifact` (retrieves offloaded Tier-0 payloads), `recall_session` (searches or expands pre-compaction nodes on the current session's `.jsonl` tree; offered from the first compaction on), plus session mesh tools (`spawn_session`, `list_sessions`, `talk_session`, `tail_session`).
- **Parallel tool calls:** When the model asks for several calls at once, consecutive calls marked parallel-safe run together, up to 16 at a time. Results go back in the order the model asked for them, and a call that isn't parallel-safe waits for everything before it. **[Our call]** `read`, `grep`, `find`, `read_artifact`, and `recall_session` are parallel-safe; MCP tools are when they declare `readOnlyHint`, and extension tools when their manifest says so. The hint is the server's own claim, so it never exempts an MCP tool from approval in manual mode. This needs MCP and extension calls to stop holding one lock per host.
- **Mid-turn steering, queueing & async inbox seam:**
  - Input box stays live while streaming/running tools: queue either a **steer** message (injected before the next tool/model step) or **follow-up** message (runs after the turn finishes).
  - Core loop drains a typed event inbox (`UserSteer`, `UserFollowUp`, `PeerMessage`, `ExtensionTrigger`, reserved `ChildEvent`) so blocking subagents work cleanly in v1 while async background subagent wakeups slot in later without rewriting the loop.
  - `Esc` cancels the active `CancelToken` immediately (aborts `libcurl` SSE stream and escalates PTY child cleanly).
- **Execution modes (`ExecutionMode`):**
  - **`auto` (default):** Autonomous daily-driver mode—reads, writes, edits, and shell commands execute directly without nagging confirmations (configured safety rules and `fail_closed` extension hooks still apply).
  - **`sdd` (Spec-Driven Development + Software Factory mode):** Built on `auto`, specialized for planning and orchestrating **many Sanguine harnesses in their own OS processes** as a spec-driven development / software-factory pipeline (spec → plan → isolated worker harnesses + independent reviewer harnesses → verification → integration). In Milestone 1, `sdd` is a first-class mode (`--mode sdd` / `/mode sdd`) with SDD prompt/role framing and mode persistence; in Milestone 4 (`packages/mesh`), it unlocks full multi-process Sanguine worker/reviewer factory orchestration.
  - **`manual`:** Interactive approval mode—gates mutating tools (`write`, `edit`, `bash`, and mutating extension/MCP tools) behind an explicit inline confirmation prompt (Allow once / Allow for session / Deny with feedback) before executing. "Allow for session" on `bash` covers the command that was shown, not every later `bash` call. **[Our call]** That means the exact command line, or the same script file with any arguments while its contents are unchanged; anything with `;`, `&&`, pipes, or substitutions only ever matches exactly. A script is remembered by its contents only, so editing it takes the approval away even for the same command line.
- **Shadow-git checkpoints & `/rewind`:**
  - **[Our call]** For git workspaces, maintain a private shadow git repo under `~/.sanguine/checkpoints/<repo-hash>.git` (`GIT_DIR=... GIT_WORK_TREE=<repo>`) without touching `.git`. Before the first mutating tool in a turn, snapshot the working tree into a shadow commit OID stored on the session tree node. `/rewind <node>` previews the diff (`pkg/git` + `pkg/diff`) and lets you restore conversation only, files only, or both. The conversation goes back to before the prompt that started the turn, and that prompt returns to the input line. After a files-only rewind the model is told which files changed. If a rewind fails partway, the files, the conversation, and the prompt you were typing go back to how they were. Non-git directories fall back to per-file backup blobs for `write`/`edit`.
  - Snapshots restore exact bytes, executable bits, and symlinks. The shadow repo overrides the repository's `.gitattributes`, which would otherwise convert line endings. Each checkpoint has a ref, so `git gc` can't delete it, and a lock makes several Sanguines in one repository take turns. Files that git ignores, such as `.env`, are neither saved nor restored, and `/rewind` says so.

### 5.4 Session Trees & Three-Tier Smart Compaction + Native Decision Model (`packages/core`, `packages/compaction`)

- **Tree-structured `.jsonl` sessions:**
  - Stored under `~/.sanguine/sessions/<project-slug>/<session-id>.jsonl`, with binary/large payloads in `~/.sanguine/sessions/<project-slug>/<session-id>/artifacts/`.
  - Every entry carries `{ id, parent_id, timestamp, kind, payload }` covering messages, tool calls/results, artifact pointers, checkpoint OIDs, model switches, compaction checkpoints, and **`extension_state`** entries.
  - `/tree` navigates branches, inspects nodes, jumps to prior states (replaying `extension_state` to extensions), or forks a new branch without deleting prior history.
- **Append-only model context:**
  - Everything sent to the model is a prefix that only grows. The system prompt (base prompt, repo `AGENTS.md`, lazy skill and MCP index) and the tool list are built once and stored in the session as a `PromptPrefix` entry, so a resumed session sends the same bytes. This keeps the prompt cache warm, and Opus 5.6, Sonnet 5.6, Fable 5.2, and Mythos reject a request whose `system`, `tools`, or earlier messages changed underneath signed thinking.
  - Whatever changes later (a loaded skill, a newly enabled MCP server, a mode switch, a reloaded extension) is appended as a `ContextUpdate` message. Tools that weren't in the original list are described there and called through one fixed tool, `call_tool { name, arguments }`, which is unwrapped before approval, hooks, and execution.
  - Assistant turns are replayed exactly as they arrived: thinking blocks even when empty, and OpenAI output items verbatim, including encrypted reasoning.
  - **[Our call]** Provider-neutral messages instead of Anthropic's beta `tool_addition` blocks, so a session behaves the same on every provider and can switch between them. The cost is that late tools have no schema enforcement on the provider's side.
  - Only the compaction tiers rewrite history. Tier 1/2 writes a new `PromptPrefix`, and thinking from before that point is no longer sent. Tier 0 leaves the prefix alone.
- **Three-tier smart compaction pipeline:**
  - **Tier 0 — Lossless observation & image masking (zero LLM calls):**
    - Oversized outputs are spilled before the model first sees them, which changes no history. Masking older ones triggers first among the compaction tiers (e.g., ~55% of real `n_ctx`). Spills bulky tool stdout/reads AND older image attachments (e.g., stale CUA screenshots beyond the recent window) to session artifacts, leaving compact previews + artifact handles (`[offloaded 42 KB -> artifact:a19f]` / `[image 1280x800 PNG -> artifact:b04c]`) while keeping exact edits/diffs intact. What counts as recent is measured in tokens (the newest 20% of `n_ctx`), because a single autonomous turn can fill the window.
    - Masking edits earlier messages, so it can't be done a little on every turn: each pass invalidates the cache and all signed thinking after the first edit. **[Our call]** One pass masks everything eligible, keeps the `PromptPrefix` byte for byte, and drops the thinking that follows the earliest edited message. Thinking before that message stays valid only under the prefix it was produced with. A pass that would free less than 10% of `n_ctx` doesn't run. On Anthropic models, context editing (`clear_tool_uses`) can do the same on the server; try it once it is out of beta.
  - **Tier 1 — Pre-compaction hooks + Native Decision Model:**
    - Triggers at configurable threshold (e.g., ~75% of real `n_ctx`) or manual `/compact`. Inside a tool loop, both tiers wait for this threshold, because the model needs the running turn's thinking.
    - An automatic compaction that failed, was vetoed, or freed too little isn't tried again until the context has grown by 10% of `n_ctx`. The trigger works from an estimate, so when a provider rejects a request as too long, Sanguine compacts once and sends it again.
    - **1a (`pre_compact` hooks):** Extensions receive token stats and candidate span; they may flush durable notes, inject pinned items to preserve, customize extraction guidance, or veto/defer compaction.
    - **1b (Decision model boundary & structured extraction):** Invokes the configured **`decision` model** with a strict `@derive(std.Json)` schema to: (i) choose a clean cut point avoiding mid-debug/mid-tool splits, from a list of entry IDs in the request (messages themselves carry none), (ii) extract a **structured working-state block** (`goal`, `active_decisions[]`, `touched_files[]`, `verified_facts[]`, `open_tasks[]`, `failing_checks[]`, `artifact_refs[]`), and (iii) produce a concise narrative summary of pre-cut history.
    - The summary request keeps the session's own prefix and tool list so it is a cache hit, with an instruction not to call tools. This applies when the session's own model does the extraction, which is the default; a different `decision` model has no cache to reuse.
    - What must survive: every user prompt (long ones share one budget between them, so one pasted log can't push out the rest), the user's attachments, and the names of the skills already loaded, with an instruction to load them again if they are still needed.
  - **Tier 2 — Reversible tree compaction & lossless recall:**
    - Appends a `CompactionCheckpoint` node pointing to `compacted_up_to_id` without removing raw nodes—`/tree` can still inspect or branch from before compaction, and `post_compact` hooks receive the before/after token delta.
    - **Single-session lossless recall (`recall_session`):** Because pre-compaction nodes remain untouched in the `.jsonl` tree, the built-in read-only, parallel-safe `recall_session` tool lets the model itself search (`query`) or expand (`around_id`, `limit`) older compacted entries on the active branch without requiring SQLite in core or human `/tree` intervention. It joins the tool list with the new `PromptPrefix` that the first compaction writes; before that there is nothing to recall.
    - **Cross-session memory via an optional SQLite extension (Phase 4) **[Our call]**:** `.jsonl` + `artifacts/` remain the canonical source of truth. Cross-session long-term memory is a reference Tier A extension, packed as a Vial once Vials exist (built with Blood's `pkg/bsqlite` or SQLite FTS5) maintaining a disposable, rebuildable derived index (`~/.sanguine/memory.db`) via `turn_end`, `pre_compact`, and `post_compact` hooks, exposing `memory_search` and `memory_expand` tools across past sessions without adding database lock or migration weight to `sanguine.core`. It reads the turns from the session file, so `session_start` has to give extensions the session's ID and path; today hooks send neither.

### 5.5 Extensibility, Self-Awareness, Skills & MCP (`packages/ext`)

- **Tier A — Full-Duplex JSON-RPC 2.0 Extensions (primary):**
  - Discovered from `~/.sanguine/extensions/` and `<repo>/.sanguine/extensions/`.
  - Each extension declares `extension.toml` (`name`, `command`, `args`, `scope = "user" | "infra"`, `capabilities`, `hooks` with per-hook **`failure_policy = "fail_open" | "fail_closed"`** **[Our call]**, and `commands`).
  - Runs as an isolated child process speaking **full-duplex** newline-delimited JSON-RPC 2.0 over stdio (`pkg/jsonrpc`), written in any language (Blood, Python, TS/Bun, shell):
    - **Host → Extension:** tool execution, slash commands, lifecycle hooks (`session_start`, `turn_start`, `context_build`, `pre_request`, `post_request`, `tool_call`, `tool_result`, `pre_compact`, `post_compact`, `turn_end`, `state_restore` on `/tree`/`/rewind`/`/reload`, `session_end`), and TUI interaction events (`click`, `select`, `submit`, `key`, `dismiss`, `resize`).
    - **Extension → Host **[Our call]**:** unsolicited background widget/toast pushes (`ui.set_widget`, `ui.toast` — e.g., live `inference-fleet` status polling), `session.append_state` / `session.read_state` (persisted in `.jsonl`), and capability-gated calls (`host.call_decision_model`, `host.steer`, `host.follow_up`, `host.run_tool`, plus explicitly granted `host.set_model` which surfaces visibly and honors strict pinning). Re-entrancy guards prevent recursive hook deadlocks. Widgets and toasts reach the screen while the extension's own tool or hook is still running.
    - **Cancellation:** `Esc` sends `$/cancelRequest` for the running extension call (`notifications/cancelled` for MCP) and returns at once. The process stays connected and its late answer is dropped.
    - **`tool_result` hooks can change what the model sees:** the hook receives the tool's name, arguments, and full output, and may answer `replace_output` with redacted or rewritten text. Long output is stored as an artifact only after the hook has answered, so `read_artifact` can't bring back what it removed. With `fail_closed`, output is withheld from the model if the hook fails. Today the hook gets only the tool name and its answer is ignored.
    - **Declarative interactive TUI widget tree:** Slots (`status_item`, `above_input`, `below_transcript`, `modal`/`overlay`, `tool_renderer`) composed from `pkg/tui` & `tui.kit` primitives (`row`, `col`, `box`, `panel`, `text`, `markdown`, `badge`, `progress`, `table`, `vlist`, `fuzzy_picker`, `text_input`, `button`, `confirm_dialog`, `key_hints`, `toast`).
  - **Fault isolation, failure policies & `/reload`:** Default `fail_open` surfaces a toast and keeps the session running if an extension crashes/times out; explicit `fail_closed` on safety guards (`tool_call`) or lease enforcers (`pre_request`) blocks execution on crash/timeout rather than silently bypassing. **`scope = "infra"`** extensions (such as capacity-lease holders) stay active in child subagent sessions even when `--no-extensions` strips user/UI extensions **[Our call]**. `/reload` restarts extensions cleanly and replays `extension_state`.
- **Tier B — Native Blood Extensions (escape hatch):**
  - Drop a `.blood` module in `~/.sanguine/native-extensions/<name>/` implementing `sanguine.ext.NativeExtension` for raw `tui.canvas` rendering or zero-IPC hooks; `sanguine ext build` / `sanguine rebuild` compiles incrementally via `blood build`.
- **Vials — Self-Contained Capability Bundles (Phase 4):**
  - Arch-style composable bundles under `~/.sanguine/vials/<name>/vial.toml` and `<repo>/.sanguine/vials/<name>/vial.toml`, coexisting cleanly with loose `skills/`, `extensions/`, and `mcp.json`.
  - **Approach:** Native vial discovery feeding into Sanguine's existing skill, extension, MCP, and `PATH` registries (chosen over symlink fan-out installation so enable/disable, removal, upgrades, and repo-local trust hashing stay atomic). Which vials are enabled is recorded in `~/.sanguine/vials.toml`, for repo-local ones too, so switching one doesn't change its trust hash.
  - **No third wire protocol & no marketplace:** A vial bundles any combination of `skills` (`SKILL.md`), a Tier A JSON-RPC `extension`, and a lazy `mcp` server entry. These three are the first version. Private `bin/` one-shot CLIs follow, added at the end of the tool `PATH` so that a vial can't replace `git`, with an optional `[build]` recipe (`blood`, `cargo`, `cc`, etc.) to compile fast Blood, Rust, C, or other native helpers locally. Vials are self-contained capability bundles installed from local paths or git URLs via `sanguine vial list|add|update|build|enable|disable|remove` (no centralized registry and no cross-vial shared-library dependency manager). Tier B native modules stay outside Vials, because they need Sanguine itself rebuilt.
  - **Explicit build safety **[Our call]**:** `[build]` runs ONLY on explicit `sanguine vial build` / `sanguine vial add --build` and NEVER executes automatically on session startup or `/reload`; an unbuilt vial surfaces a clear status notice instead. Build output goes to `~/.sanguine/cache/vials/<name>/<commit or hash>/`, outside the vial, so a build doesn't change a repo-local vial's trust hash. A repo-local vial can be built only once the repository is trusted.
  - **Installing from a URL **[Our call]**:** `vial add` and `vial update` show the commit and everything the vial would run (extension command, MCP command, hooks, build steps), ask before enabling it, and pin that commit. User-level vials have no trust gate later, so this is the point where the user decides.
- **Repo-Local Trust Gate **[Our call]**:**
  - Any repo-local executable config (`<repo>/.sanguine/extensions/`, `<repo>/.sanguine/vials/`, `.pi/`, `.codex/` MCP commands) requires one-time explicit user approval on first open, persisted as content-hashed trust records in `~/.sanguine/trusted-repos.json`. The hash covers the configs, everything under the extension and vial directories, any repository file those configs name in a command, argument, working directory, or environment value, and the `package.json`, `Makefile`, or similar file behind a named runner. It doesn't follow what those files load in turn. An approval applies to the hash that was on screen; if the repository changed while the prompt was open, it asks again. Headless `--print`/`--json`/`--rpc` fails closed on untrusted repos unless `--trust-repo` is passed.
- **Lazy Skills & Lazy MCP (CUA-ready):**
  - **Skills:** Standard `SKILL.md` (YAML frontmatter + Markdown body). Only `(name, description, path)` enters the Turn 1 static prefix; full bodies load lazily via `/skill:<name>` or `load_skill`.
  - **MCP:** Native Blood MCP client over `pkg/jsonrpc` (stdio + Streamable HTTP/SSE + OAuth 2.1). Servers are indexed lazily (`mcp_search` / `mcp_enable`, or per-server `eager = true`), and a server enabled mid-session is announced in a `ContextUpdate` (section 5.4). Tool responses natively decode both text and **image content blocks**, allowing open-source **CUA MCP servers** to return screenshots straight into vision-capable models (and auto-offloaded cleanly by Tier-0 compaction once stale).
- **Self-Awareness (like `pi`):**
  - Ships bundled `skills/sanguine/SKILL.md`, `docs/extension-protocol.md`, `docs/architecture.md`, and starter extension templates (Blood, Python, TS) accessible via `sanguine docs`—so asking Sanguine to build an extension or skill inside a session produces a schema-checked, testable extension you can `/reload` immediately.

### 5.6 Multi-Session Mesh & Subagent Orchestration (`packages/mesh`)

- **Peer Unix-socket mesh (zero mandatory daemon):**
  - Every live Sanguine session binds a `0600` Unix socket at `~/.sanguine/run/<session-id>.sock` alongside JSON metadata (`pid`, `cwd`, `model`, `title`, `status`, `parent_id`, `permissions`), reaping stale sockets on list.
  - Speaks `pkg/jsonrpc` over `std.sys.unix`: `session.status`, `session.send`, `session.subscribe`, `session.cancel`, `session.snapshot`.
- **Blocking subagents to start (`spawn_session`):**
  - Launches child Sanguine sessions in **single**, **parallel** (bounded concurrency), or **chain** (`{previous}` substitution) modes, blocking the parent tool call until completion while `/sessions` lets you watch or steer live children. (Core event-inbox seam supports adding non-blocking background subagents with reactive wakeups later without rewriting the loop.)
  - **Lean context by default:** Child runs with `--no-skills --no-extensions --no-mcp` unless opted in (while still loading `scope = "infra"` extensions such as capacity leases **[Our call]**).
  - **Explicit fail-closed pins:** Validates every `provider/model:thinking` selector and tool allowlist before spawning any child.
  - **No interactive tools in children:** A child has no one to answer it, so tools that ask the user a question are left out of its tool list. Permission prompts are passed up to the parent session and denied after 60 seconds without an answer.
  - **Workflow limits:** A run can be capped by total tokens, number of agents, and wall-clock time. Reaching a cap stops new children from starting and reports which cap it was; it never truncates a model response.
  - **Dual watchdogs:** Enforces both wall-clock and **idle-stall** timeouts (`SIGTERM` → 5s → `SIGKILL`).
  - **Worktree isolation (`worktree = true`) **[Our call]**:** Creates an ephemeral git worktree seeded from a snapshot of HEAD + uncommitted parent working-tree changes; on child exit, keeps the worktree/branch alive so the parent can inspect diffs, apply/merge, or discard cleanly (plus `sanguine worktree prune` for cleanup). The snapshot skips untracked directories that are git repositories of their own, and a child that fails to launch has its worktree and branch removed.
- **Actionable peer messaging (`list_sessions`, `talk_session`, `tail_session`):**
  - Session B can send actionable prompts/steers onto live Session A's main turn queue (or pass `mode: "ask"` for an isolated read-only side-query when it only needs information without touching A's branch).
  - **Privilege guardrail **[Our call]**:** Incoming actionable peer messages are **permission-intersected** with the caller's permission scope (so a `--read-only` subagent cannot escalate writes through an unrestricted sibling), and interactive sessions default to a quick inline confirm banner unless the peer is an already-paired child/trusted sibling or auto-accept is configured under `[mesh]`.
- **Execution modes:** Interactive TUI (default), `--print`, `--json` (JSONL events), and `--rpc` (headless JSON-RPC over stdio/Unix socket). The final `--json` event has a `finished_reason` (`completed`, `cancelled`, `max_output_tokens`, `max_steps`, `refused`, `error`), so a script can tell a finished answer from one that was cut off.

### 5.7 Cross-Harness Config Discovery & Interop (`packages/interop`)

Strictly **read-only** discovery (never writes to external harness files) with explicit precedence (`repo .sanguine/` > `~/.sanguine/` > opt-in mounted external harnesses in `[interop]`):
- **Gemini / Antigravity (`~/.gemini/`, `~/.agents/skills/`):** Discovers skills (`SKILL.md`), `mcp_config.json` MCP server definitions, and global rules.
- **`pi` (`~/.pi/agent/`, `.pi/`):** Discovers `models.json` (including `samplingParams` and thinking maps), `agents/*.md` roles, skills, prompt templates, and `SYSTEM.md` / `AGENTS.md`.
- **Codex (`~/.codex/`, `.codex/`):** Discovers `config.toml` (model profiles, MCP servers), skills, and `AGENTS.md`.
- **Global-rule hygiene **[Our call]**:** Repo-local `AGENTS.md` plus external **skills** (lazy), **MCP servers** (lazy, gated by repo trust for repo-local ones), **models**, and **`pi` roles** can be auto-mounted read-only. External **global rules** and `pi`'s `SYSTEM.md` are **inspect-and-import-only** (`sanguine interop inspect` / `sanguine interop import`) so mounting all three harnesses never silently injects contradictory system prompts.

### 5.8 Terminal User Interface (`packages/tui`)

Built on Blood's `pkg/tui`, `pkg/terminal`, `pkg/md`, `pkg/syntax`, and `pkg/fuzzy`:
- **Inline-first mode (default, via `pkg/tui` `RunConfig { alt_screen: false, inline_rows }`) **[Our call]**:**
  - Mouse tracking stays off automatically, preserving native terminal scrollback, selection, copy/paste, and search.
  - Completed turns flush cleanly into native terminal scrollback (frozen once flushed, zero flicker).
  - The active streaming turn, active tool output, `above_input` extension panels, input box, and status bar live inside `pkg/tui`'s dynamically-resized bottom inline viewport.
  - Interactive overlays (`/tree`, `/context`, `fuzzy_picker`, extension modals) expand cleanly inside the inline viewport (temporarily entering alt-screen only when taller than available space).
- **Toggleable Fullscreen Mode (`Ctrl+F` or `--fullscreen`) **[Our call]**:**
  - Uses `RunConfig { alt_screen: true }` with `tui.VList` virtualized transcript rows for full interactive history browsing, collapsible tool calls, inline diffs, and full-screen side-by-side `/tree` / `/sessions` inspection.
  - Both modes share one `pkg/tui` layout & declarative widget engine and test headlessly via `tui.TestApp`.
- **Rendering & responsiveness:** Streaming GFM Markdown (`pkg/md` `EventStream`), syntax highlighting (`pkg/syntax`), unified diffs (`pkg/diff`), mandatory `terminal.sanitize` / `v.text_untrusted` on all external output, live `/context` token-budget HUD against real `n_ctx`, and `terminal.WakeChannel` for cross-thread background streaming wakes (SSE, PTY, MCP, extension pushes, peer sockets).

---

## 6. Verification & Testing Strategy

- **Layer-injected offline tests (`blood test`):** Full agent loop, multimodal codecs, SSE parsers, auth/token-refresh locking, steering/cancellation, and all 3 compaction tiers tested deterministically via `provide { std.sys.MemFs, std.sys.Clock.Fixed, std.tasks.Tasks.Deterministic, sanguine.llm.Stub }`.
- **Headless TUI tests:** `tui.TestApp` + `tui.audit_frame` / `tui.audit_focus` covering inline viewport, fullscreen `VList`, `/tree`, `/context`, and declarative extension widgets.
- **State-machine model checking (`pkg/verify`):** Model-check cancellation during mid-turn tool execution + compaction, session tree branching/compaction pointers, and steer/follow-up/peer-message queue ordering.
- **Real binary integration & contract tests:** Loopback mock HTTP server exercising `sanguine.curl.Live` FFI, real `pkg/pty` process-group cleanup, real shadow-git `/rewind`, real Unix-socket multi-session RPC, and end-to-end MCP image tool round-trip (CUA pattern).

---

## 7. Phasing / Milestones **[Our call]**

- **Phase 1 — Foundation & Daily-Driver Core:** Public GitHub repo (`gh`) + Blood workspace scaffold, `LlmTransport` (`libcurl` FFI + `Stub`), static auth + `api_key_cmd`, curated model registry + OpenRouter/local discovery, OpenAI Chat + Anthropic + OpenRouter + local adapters, exact model/thinking pins, multimodal `Message`/`ContentBlock` + `read` (text + PNG/JPEG/WebP)/`write`/`edit`/`bash`, `.jsonl` session trees, inline + fullscreen `pkg/tui` with streaming Markdown + `Esc` cancel + steering, basic `/tree` and `/context` HUD, and Phase 1 hook/inbox seams.
- **Phase 2 — Extensibility, Skills, MCP (CUA-ready), OAuth & Interop:** Full-duplex Tier A JSON-RPC extension host (tools, slash commands, full lifecycle hooks with `fail_open`/`fail_closed` + `infra` scope, `extension_state` replay, declarative interactive TUI widgets + `/reload`), repo-local trust gate, lazy Markdown skills, lazy MCP client (stdio + Streamable HTTP/SSE + image tool results for CUA + OAuth 2.1), Codex/ChatGPT PKCE OAuth + locked `auth.json` + Moonshot/Z.ai/MiniMax coding-plan profiles, read-only Antigravity/`pi`/Codex discovery (`/interop`), and bundled self-awareness skill + starter templates.
- **Phase 3a — Loop and tool refinements (released and reviewed separately, before compaction):** Retries with `Retry-After`, parallel-safe tool calls, `read` without line-number prefixes, `tool_result` hooks that can replace output, and session approvals limited to a command or script.
- **Phase 3b — Smart Compaction, Decision Model & Checkpoints:** Tier 0 lossless observation & stale-image masking + artifact store (`read_artifact`), Tier 1 `pre_compact` hooks + native `decision` model structured extraction, Tier 2 reversible tree compaction checkpoints + `recall_session` lossless pre-compaction drill-down, shadow-git checkpoints + `/rewind`, plus macOS clipboard image paste. All of it builds on the append-only context in section 5.4.
- **Phase 3.5 — Move to the Blood libraries:** `blood-curl` takes the place of the C shim behind `LlmTransport`, `blood-checkpoint` that of the engine behind `CheckpointStore`, and `blood-login` that of the OAuth code for providers and MCP servers. `blood-cassette` brings the recorded provider conversations that section 5.2 asks for. New for users are only a sign-in that opens the browser and takes a pasted address, and OpenCode Go as a provider. It comes before Phase 4, so that the mesh, child sessions and worktrees build on the libraries. What each library does is in `docs/libraries.md`, the steps are in `docs/superpowers/plans/2026-12-24-sanguine-milestone-3.5.md`.
- **Phase 3.75 — Code Mode:** An `execute` tool runs a JavaScript program that calls the other tools as functions, and only what it returns goes into the context. The engine is the Blood port of psychoscript, in a child process that can reach nothing but its parent. Every call from a script takes the same path as a direct one, through hooks, approvals and checkpoints. MCP servers with large schemas are announced in one line and searched from scripts. It is switched on per model, after a trial. It comes before Phase 4, because scripts may take the place of the parallel and chain forms of `spawn_session`. The design is in `docs/superpowers/specs/2026-12-24-sanguine-milestone-3.75-code-mode-design.md`.
- **Phase 4 — Multi-Session Mesh, Subagents, Vials & Polish:** Peer Unix-socket session bus (`~/.sanguine/run/`), blocking `spawn_session` (single/parallel/chain, lean default context with `infra` pass-through, idle-stall watchdog, snapshot-seeded git worktrees), actionable `talk_session` (with permission intersection & confirm/trust rules) + `list_sessions`/`tail_session`, workflow limits, `finished_reason` in `--json`, a native Gemini adapter, a **SQLite/FTS5 cross-session memory extension** indexing turns & compacted decisions as a rebuildable derived store, then **Vials** (`vial.toml` loader for skills, an extension, and an MCP entry, `sanguine vial` CLI, pinned installs, and repo-local trust gating; `bin/` and Blood/Rust/C build recipes after that), Tier B native Blood extension packaging, `pkg/verify` state-machine proofs, and `--print`/`--json`/`--rpc` headless modes.

---

## 8. Explicitly Left to the Builder

- Exact Blood module/file decomposition inside each workspace package and internal struct field layouts.
- Exact JSON-RPC method names, wire-schema field names, and default keybindings (documented in `docs/extension-protocol.md` during planning/implementation).
- Exact C shim implementation details for `libcurl` `curl_multi` polling and memory bridging into Blood.
- Exact visual palette/theme tokens, default status-bar layout, and truncation thresholds.
- Exact CLI flag names and subcommand help text beyond the capabilities specified above.
