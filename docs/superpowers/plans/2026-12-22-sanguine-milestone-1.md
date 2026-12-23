# Sanguine — Milestone 1 (Foundation & Daily-Driver Core) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build and ship Milestone 1 of **Sanguine** (`slb350/sanguine`), a working daily-driver terminal coding agent written natively in Blood `0.0.19` with audited `libcurl` HTTPS streaming, Anthropic/OpenAI Chat/OpenRouter/local model support, multimodal `read`/`write`/`edit`/`bash`/`grep`/`find` tools, `.jsonl` session trees, inline-first + fullscreen `pkg/tui`, mid-turn steering, `Esc` cancellation, and Phase 1 extension-hook/inbox seams — verified by dual independent reviews (`google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh`) before committing, tagging, and publishing to public GitHub with Blood-focused positioning and topics.

**Architecture:** An acyclic multi-package Blood `0.0.19` workspace (`core`, `auth`, `llm`, `curl`, `tools`, `agent`, `tui`, `cli`) enforcing strict Blood capability boundaries (`core` and `llm` codecs stay `caps: []` and offline-testable via `provide` layers). Outbound HTTPS runs behind a Blood `LlmTransport` service backed by a thin C11 `libcurl` `curl_multi` shim by default (with an offline `Stub` layer for deterministic tests), while `pkg/tui` drives both inline-scrollback (`alt_screen: false`) and fullscreen (`alt_screen: true`) modes from one shared widget engine.

**Tech Stack:** Blood `0.0.19` (`blood`), Blood first-party packages (`diff`, `pty`, `regex`, `walk`, `toml`, `tui`, `terminal`, `md`, `fuzzy`), system `libcurl` (macOS Apple Silicon primary, Linux x86-64/arm64 secondary), `gh` CLI (`slb350`), independent dual-model reviews (`google/gemini-4-carbon:xhigh`, `anthropic/claude-opus-5-6:xhigh`).

**Spec:** [docs/superpowers/specs/2026-12-22-sanguine-design.md](../specs/2026-12-22-sanguine-design.md)

## Milestone Roadmap (Separate Plans per Milestone)

- **Milestone 1 (this plan):** Foundation & Daily-Driver Core + public Blood-showcase GitHub launch (`slb350/sanguine`).
- **Milestone 2 (follow-on plan):** Full-duplex Tier A JSON-RPC extensions + declarative interactive TUI widgets + `/reload`, repo-local trust gate, lazy Markdown skills, lazy MCP client (image results for CUA + OAuth 2.1), Codex PKCE OAuth + locked `auth.json` + Moonshot/Z.ai coding-plan profiles, read-only Antigravity/`pi`/Codex interop, and bundled self-awareness skill.
- **Milestone 3 (follow-on plan):** Three-tier smart compaction (Tier 0 lossless observation/image masking + artifact store, Tier 1 `pre_compact` + native `decision` model structured extraction, Tier 2 reversible tree checkpoints), shadow-git checkpoints + `/rewind`, and macOS clipboard image paste.
- **Milestone 4 (follow-on plan):** Peer Unix-socket session mesh (`~/.sanguine/run/`), blocking `spawn_session` (single/parallel/chain, lean context + `infra` pass-through, idle-stall watchdog, snapshot-seeded worktrees), actionable `talk_session` with permission intersection, Gemini + OpenAI Responses adapters, Tier B native Blood extensions, `pkg/verify` state-machine proofs, and `--print`/`--json`/`--rpc` headless modes.

*(Note: Optional zero-FFI `sanguine.llm.PureHttp` layer over Blood's `pkg/http` is deferred past Milestone 1 to keep M1 lean; `LlmTransport` abstracts it cleanly.)*

## Global Constraints

- **Toolchain floor:** Blood `0.0.19` on macOS 15+ Apple Silicon (Xcode CLT 16.3+) and Linux x86-64/arm64 (Clang 16+). No Windows native target in v1.
- **Zero `unsafe` in `.blood`:** Pure Blood packages declare minimal `caps`; local FFI is confined strictly to `packages/curl` (plus Blood first-party `pty` and `terminal`).
- **Audited TLS only for real credentials:** Never send cloud/OpenRouter credentials over Blood's unaudited `pkg/tls` by default.
- **No artificial `max_tokens` caps:** Never impose arbitrary per-request `max_tokens` / `max_completion_tokens` caps. Omit `max_tokens` on OpenAI/OpenRouter/local requests; on Anthropic Messages (where the API requires `max_tokens`), pass `min(model.max_output_tokens, remaining_context)`.
- **Fail-closed model selection & strict pinning:** Invalid `provider/model:thinking` selectors fail closed before any request starts; turns 2..N stay pinned to the active model unless explicitly switched.
- **Secret redaction:** Resolved API keys/tokens must never appear in `Show`, logs, diagnostics, or `.jsonl` session files.
- **Execution modes:** `auto` (default), `sdd` (Spec-Driven Development + multi-process software factory orchestration mode), and `manual` (explicit approval prompt before mutating tools `write`/`edit`/`bash`). All three are first-class in `packages/core`, `packages/agent`, `packages/tui` (`/mode`, status bar, manual confirmation gate), and `packages/cli` (`--mode auto|sdd|manual`).
- **GitHub launch & review gate:** Keep `.blood/` out of git. **Do not commit to public GitHub or push until BOTH `google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh` have reviewed Milestone 1 and all confirmed findings are resolved.** Showcase Blood (`blood-lang.org`, `anomalyco/blood`) prominently in `README.md`, GitHub description, topics (`blood`, `blood-lang`, etc.), and `v0.1.0-m1` release notes.

## Review Focus

1. **Arbitrary chunk splits & malformed SSE frames mid-stream:** UTF-8 multibyte sequences, CRLF line endings, or JSON payloads split across read boundaries, `: keepalive` comments, and HTTP-200 mid-stream error JSON events must decode cleanly without panicking or dropping bytes -> pinned in **Task 2**.
2. **Model selectors with embedded slashes/colons & invalid thinking suffixes:** Selectors like `openrouter/anthropic/claude-opus-5-6:xhigh`, `homelab-1/qwen:32b:high`, or invalid `:ultra` must parse unambiguously and fail closed -> pinned in **Task 2**.
3. **Hostile terminal escape sequences in tool output or file contents:** ANSI CSI/OSC 52 clipboard escapes, C0/C1 controls, and bidi overrides in `bash` stdout or `read` output must be sanitized before reaching the terminal -> pinned in **Task 6**.
4. **Truncated trailing `.jsonl` line & orphaned child process trees:** A half-written trailing line from a crashed session must load all prior intact entries cleanly (reporting `dropped_trailing_bytes`), and cancelling a `bash` PTY command that spawns background children must kill the entire child process group -> pinned in **Task 1** and **Task 4**.
5. **Mid-stream `CancelToken` abort cleanup:** Pressing `Esc` mid-SSE-stream or mid-tool-execution must abort the `libcurl` transfer promptly (<200ms on loopback), always fire `HookPoint.PostRequest`, and leave `.jsonl` session state consistent with no dangling `ToolUse` -> pinned in **Task 3** and **Task 5**.

---

## Package DAG & File Structure Map (Milestone 1)

Acyclic workspace dependency graph:
- `core` (leaf, `caps: []`)
- `auth` (leaf, `caps: [.Env, .Process]`)
- `llm` → `core` (`caps: []`, plus Blood `toml`)
- `curl` → `llm` (local `ffi` linking system `libcurl`)
- `tools` → `core` (Blood `diff`, `pty`, `regex`, `walk`)
- `agent` → `core`, `llm`, `tools`
- `tui` → `core`, `llm`, `agent` (Blood `tui`, `terminal`, `md`, `syntax`, `diff`, `fuzzy`)
- `cli` → `core`, `auth`, `llm`, `curl`, `tools`, `agent`, `tui`

```text
sanguine/
├── .gitignore
├── LICENSE                                      # MIT
├── README.md                                    # Blood-showcase hero, architecture, quickstart, badges
├── AGENTS.md                                    # Blood 0.0.19 + Sanguine conventions
├── workspace.blood
├── docs/superpowers/
│   ├── specs/2026-12-22-sanguine-design.md
│   └── plans/2026-12-22-sanguine-milestone-1.md
└── packages/
    ├── core/
    │   ├── package.blood
    │   ├── message.blood                        # Multimodal Role, ContentBlock, Message, TokenUsage, StopReason
    │   ├── session.blood                        # Tree-structured SessionEntry, SessionTree, JSONL codec
    │   ├── artifacts.blood                      # ArtifactStore service + Fs layer for text/binary blobs
    │   ├── events.blood                         # InboxEvent, AgentEvent, HookPoint, HookDecision, HookBus service
    │   ├── tool_types.blood                     # ToolSpec, ToolOutput, ToolRunner service
    │   └── core_tests.blood
    ├── auth/
    │   ├── package.blood
    │   ├── auth.blood                           # CredentialSource, redacted ResolvedSecret, AuthResolver service
    │   └── auth_tests.blood
    ├── llm/
    │   ├── package.blood
    │   ├── model.blood                          # ThinkingLevel, ModelSpec, fail-closed ModelRegistry
    │   ├── config.blood                         # SanguineConfig TOML loader (roles, providers, models, compaction)
    │   ├── transport.blood                      # ChatRequest, StreamEvent, LlmTransport service, Stub test layer
    │   ├── sse.blood                            # Incremental WHATWG SSE parser
    │   ├── anthropic.blood                      # Anthropic Messages encoder + SSE decoder
    │   ├── openai_chat.blood                    # OpenAI Chat / OpenRouter / Local encoder + SSE decoder
    │   └── llm_tests.blood
    ├── curl/
    │   ├── package.blood                        # Local FFI package linking system libcurl
    │   ├── c/sanguine_curl.c                    # C11 curl_multi streaming + atomic cancel + verified TLS shim
    │   ├── curl.blood                           # CurlSys extern service, sanguine.curl.Live layer, fetch_json
    │   └── curl_tests.blood
    ├── tools/
    │   ├── package.blood
    │   ├── registry.blood                       # default_specs(), LiveTools layer implementing sanguine.core.ToolRunner
    │   ├── fs_tools.blood                       # read (text + PNG/JPEG/WebP), write (atomic), edit (pkg/diff)
    │   ├── search_tools.blood                   # grep (pkg/regex + pkg/walk), find (pkg/walk)
    │   ├── bash_tool.blood                      # pkg/pty runner, streaming chunks, dual timeout, SIGTERM->SIGKILL
    │   └── tools_tests.blood
    ├── agent/
    │   ├── package.blood
    │   ├── prompt.blood                         # PromptAssembler (cache-stable prefix + ContextBudget)
    │   ├── engine.blood                         # AgentSession, AgentLoop (tool cycle, steering, follow-up, cancel)
    │   └── engine_tests.blood
    ├── tui/
    │   ├── package.blood
    │   ├── state.blood                          # UiMode (Inline/Fullscreen), OverlayKind, AppState
    │   ├── render_md.blood                      # pkg/md EventStream + pkg/syntax + pkg/diff + terminal.sanitize
    │   ├── overlays.blood                       # /tree navigator, /context HUD, /model fuzzy picker
    │   ├── app.blood                            # pkg/tui Runtime (alt_screen: false + Ctrl+F fullscreen), WakeChannel
    │   └── tui_tests.blood
    └── cli/
        ├── package.blood                        # entry: sanguine.cli.main
        ├── args.blood                           # CLI argument parser
        ├── main.blood                           # Interactive TUI, -p print, models list/refresh, doctor
        └── cli_tests.blood
```

---

### Task 1: Workspace Scaffold, Blood-Showcase Docs & `packages/core` Leaf Types, Session Tree, Artifacts, and Hook/Inbox Seams

**Files:**
- Create: `sanguine/{.gitignore,LICENSE,README.md,AGENTS.md,workspace.blood}`
- Create: `sanguine/docs/superpowers/specs/2026-12-22-sanguine-design.md` (copied from approved spec)
- Create: `sanguine/docs/superpowers/plans/2026-12-22-sanguine-milestone-1.md` (copied from this plan)
- Create: `sanguine/packages/core/{package.blood,message.blood,session.blood,artifacts.blood,events.blood,tool_types.blood}`
- Test: `sanguine/packages/core/core_tests.blood`

**Interfaces:**
- Consumes: Blood `std` (`std.json`, `std.sys.Fs`, `std.sys.MemFs`, `std.tasks.CancelToken`, `std.Vec`, `std.Map`).
- Produces (`namespace sanguine.core`):
  - `Role`, `ImageMediaType` (`Png`, `Jpeg`, `Webp`), `ContentBlock` (`Text`, `Thinking`, `ToolUse`, `ToolResult`, `Image`, `ArtifactRef`), `Message`, `TokenUsage`, `StopReason`.
  - `EntryKind` (`Message`, `ToolEvent`, `ModelSwitch`, `Checkpoint`, `CompactionCheckpoint`, `ExtensionState`, `Meta`), `SessionEntry { id: str, parent_id: Option<str>, timestamp_ms: u64, kind: EntryKind }`, `SessionLoadReport { tree: SessionTree, dropped_trailing_bytes: u64 }`, `SessionTree` (`new`, `len`, `append`, `branch_path`, `to_jsonl`, `from_jsonl`).
  - `ArtifactStore` service (`put_bytes`, `get_bytes`) + `ArtifactStore.Fs` layer (needs `std.sys.Fs`, testable via `std.sys.MemFs`).
  - `InboxEvent` (`UserSteer`, `UserFollowUp`, `PeerMessage`, `ExtensionTrigger`, `ChildEvent`), `AgentEvent`, `HookPoint` (`SessionStart`, `TurnStart`, `ContextBuild`, `PreRequest`, `PostRequest`, `ToolCall`, `ToolResult`, `PreCompact`, `PostCompact`, `TurnEnd`, `SessionEnd`), `HookDecision` (`Continue`, `Deny { reason: str }`, `RewriteArgs { args_json: str }`), `HookBus` service + `HookBus.Noop` layer.
  - `ExecutionMode` (`Auto` [default], `Sdd`, `Manual`), `ApprovalRequest` / `ApprovalDecision` (`AllowOnce`, `AllowSession`, `Deny { reason: str }`), `ApprovalGate` service (`check(mode: ExecutionMode, tool_name: str, args_json: str) -> ApprovalDecision`) + `ApprovalGate.AutoAllow` / `ApprovalGate.Interactive` layers.
  - `ToolSpec { name: str, description: str, schema_json: str, mutating: bool }`, `ToolOutput { blocks: Vec<ContentBlock>, is_error: bool, diff_preview: Option<str> }`, `ToolRunner` service (`specs() -> Vec<ToolSpec>`, `execute(name: str, args_json: str, cwd: str, session_id: str, cancel: std.tasks.CancelToken) -> ToolOutput fails { ToolError }`).

- [ ] **Step 1: Initialize `sanguine`, Blood-showcase `README.md`, docs, and `workspace.blood`**

Run `git init -b main sanguine`, write `.gitignore` (`.blood/`, `target/`, `.DS_Store`), MIT `LICENSE`, `AGENTS.md`, copy approved spec + this plan into `docs/superpowers/`, write a standout `README.md` highlighting Sanguine as an early showcase built natively in **Blood** (linking `https://blood-lang.org` and `https://github.com/anomalyco/blood`, detailing why Blood's zero-GC native speed, typed `needs`/`provide` effects, zero-`unsafe` core, and first-party `pkg/tui`/`pkg/pty`/`pkg/diff`/`pkg/md` power it), and create `workspace.blood` (`Workspace { members: ["packages/*"] }`).

- [ ] **Step 2: Write failing tests in `packages/core/core_tests.blood`**

```blood
namespace sanguine.core.tests

test "multimodal message json roundtrip preserves image and tool blocks" {
    let msg = sanguine.core.Message {
        role: .User,
        blocks: [
            .Text { text: "inspect screenshot" },
            .Image { media_type: .Png, artifact_id: "art_01", width: 1280u32, height: 800u32 },
        ],
    }
    let decoded = std.json.decode<sanguine.core.Message>(std.json.encode(msg))?
    assert decoded == msg
}

test "session tree branches and reconstructs root to leaf path" {
    let tree = sanguine.core.SessionTree.new()
    let n1 = tree.append(.None, 100u64, .Meta { key: "model", value: "anthropic/claude-opus-5-6:high" })
    let n2 = tree.append(.Some(n1.clone()), 200u64, .Message { msg: sanguine.core.Message.user_text("hi") })
    let n3a = tree.append(.Some(n2.clone()), 300u64, .Message { msg: sanguine.core.Message.assistant_text("branch A") })
    let n3b = tree.append(.Some(n2.clone()), 400u64, .Message { msg: sanguine.core.Message.assistant_text("branch B") })
    let path_a = tree.branch_path(n3a)?
    let path_b = tree.branch_path(n3b)?
    assert path_a.len() == 3 && path_b.len() == 3 && path_a[2].id != path_b[2].id
}

test "jsonl loader recovers intact prefix on truncated trailing line (Review Focus #4)" {
    let tree = sanguine.core.SessionTree.new()
    let n1 = tree.append(.None, 100u64, .Message { msg: sanguine.core.Message.user_text("first") })
    let _ = tree.append(.Some(n1), 200u64, .Message { msg: sanguine.core.Message.assistant_text("second") })
    let corrupt = "${tree.to_jsonl()}{\"id\":\"broken\",\"parent_id\":null"
    let report = sanguine.core.SessionTree.from_jsonl(corrupt)?
    assert report.tree.len() == 2 && report.dropped_trailing_bytes > 0
}

test "artifact store roundtrips binary image bytes on MemFs" {
    provide { std.sys.MemFs, sanguine.core.ArtifactStore.Fs("/sessions") } {
        let png_hdr: Vec<u8> = [0x89u8, 0x50u8, 0x4eu8, 0x47u8]
        let id = sanguine.core.ArtifactStore.put_bytes("sess1", "png", png_hdr.view_of())?
        let got = sanguine.core.ArtifactStore.get_bytes("sess1", id)?
        assert got.view_of().eq(png_hdr.view_of())
    }
}
```

- [ ] **Step 3: Run test to verify it fails**

Run: `blood test packages/core/core_tests.blood`
Expected: FAIL with missing `sanguine.core.*` definitions.

- [ ] **Step 4: Implement `packages/core/{package.blood,message.blood,session.blood,artifacts.blood,events.blood,tool_types.blood}`**

Keep `packages/core/package.blood` at `caps: []`. In `session.blood`, fail closed on mid-file corrupt JSON lines and tolerate only an incomplete/corrupt final line, reporting `dropped_trailing_bytes`. Write artifacts atomically via `std.sys.Fs.write_atomic` in `ArtifactStore.Fs`.

- [ ] **Step 5: Run checks and tests to verify Task 1 passes**

Run: `blood check packages/core/ && blood lint packages/core/ && blood test packages/core/`
Expected: PASS (0 check errors, 0 lint warnings, all 4 tests pass).

---

### Task 2: `packages/auth` (Static Keys + `api_key_cmd`) & `packages/llm` (Model Registry, TOML Config, SSE Parser, Anthropic & OpenAI Chat/OpenRouter/Local Codecs)

**Files:**
- Create: `sanguine/packages/auth/{package.blood,auth.blood,auth_tests.blood}`
- Create: `sanguine/packages/llm/{package.blood,model.blood,config.blood,transport.blood,sse.blood,anthropic.blood,openai_chat.blood,llm_tests.blood}`

**Interfaces:**
- Consumes: `sanguine.core` (`Message`, `ContentBlock`, `ToolSpec`, `TokenUsage`, `StopReason`), Blood `toml`, `std.sys.Env`, `std.sys.Process`.
- Produces:
  - `sanguine.auth`: `CredentialSource` (`EnvVar`, `Command`, `None`), `ResolvedSecret` (`Show` always returns `"<redacted>"`; `.expose() -> view str`), `AuthError`, `AuthResolver` service + `Live` / `Stub` layers.
  - `sanguine.llm`:
    - `ThinkingLevel` (`Off`, `Minimal`, `Low`, `Medium`, `High`, `XHigh`, `Max`), `ProviderKind` (`Anthropic`, `OpenAiChat`, `OpenRouter`, `LocalOpenAi`), `ModelSpec`, `ModelRegistry` (`with_builtins`, `merge_config`, `merge_openrouter_catalog`, `merge_local_models`, `resolve(raw: str) -> (ModelSpec, ThinkingLevel) fails { ModelError }`).
    - `SanguineConfig.parse_toml(src: str) -> SanguineConfig fails { ConfigError }`.
    - `HttpHeader`, `ChatRequest`, `StreamRequest`, `StreamEvent` (`TextDelta`, `ThinkingDelta`, `ToolCallStart`, `ToolCallArgsDelta`, `ToolCallEnd`, `Usage`, `Done`, `Error`), linear `ResponseStream`, `LlmTransport` service + `LlmTransport.Stub` layer.
    - `SseParser` (`new`, `feed(mut self, chunk: [u8]) -> Vec<SseEvent>`, `finish`).
    - `anthropic.encode_request(spec, thinking, req, remaining_ctx) -> str` & `anthropic.StreamDecoder`.
    - `openai_chat.encode_request(spec, thinking, req) -> str` & `openai_chat.StreamDecoder`.

- [ ] **Step 1: Add manifests for `packages/auth` (`caps: [.Env, .Process]`) and `packages/llm` (`deps: [sanguine.core, toml]`, `caps: []`) and lock dependencies**

Run: `blood pkg lock`
Expected: `package.lock` generated cleanly for Blood `.Blood` packages.

- [ ] **Step 2: Write failing tests in `packages/auth/auth_tests.blood` and `packages/llm/llm_tests.blood`**

```blood
// packages/auth/auth_tests.blood
test "resolved secret redacts in Show and resolves env var cleanly" {
    let s = sanguine.auth.ResolvedSecret.from_raw("sk-live-super-secret")
    assert std.text.show(s) == "<redacted>" && s.expose() == "sk-live-super-secret"
    provide { std.sys.Env.Test } {
        std.sys.Env.TestControl.set("SANGUINE_TEST_KEY", "tok-123")
        let got = sanguine.auth.resolve_env("SANGUINE_TEST_KEY")?
        assert got.expose() == "tok-123"
    }
}

// packages/llm/llm_tests.blood
test "selector handles embedded slashes and colons and fails closed on invalid thinking (Review Focus #2)" {
    let reg = sanguine.llm.ModelRegistry.with_builtins()
    reg.register_custom("homelab-1", "qwen:32b", 163840u64, 32768u64, true, [.Off, .High])
    let (s1, l1) = reg.resolve("openrouter/anthropic/claude-opus-5-6:xhigh")?
    assert s1.provider == "openrouter" && s1.id == "anthropic/claude-opus-5-6" && l1 == .XHigh
    let (s2, l2) = reg.resolve("homelab-1/qwen:32b:high")?
    assert s2.id == "qwen:32b" && l2 == .High
    assert (try reg.resolve("anthropic/claude-opus-5-6:ultra")) is .Err
    assert (try reg.resolve("unknown/model-99")) is .Err
}

test "openai chat, openrouter, and local requests never emit artificial max_tokens cap" {
    let reg = sanguine.llm.ModelRegistry.with_builtins()
    let (spec, lvl) = reg.resolve("openai/gpt-5.6-luna:high")?
    let body = sanguine.llm.openai_chat.encode_request(spec, lvl, sample_chat_req())
    assert !body.contains("\"max_tokens\"") && !body.contains("\"max_completion_tokens\"")
}

test "anthropic request fits required max_tokens to remaining context room" {
    let reg = sanguine.llm.ModelRegistry.with_builtins()
    let (spec, lvl) = reg.resolve("anthropic/claude-opus-5-6:high")?
    let body = sanguine.llm.anthropic.encode_request(spec, lvl, sample_chat_req(), 4000u64)
    assert body.contains("\"max_tokens\":4000")
}

test "sse parser handles split utf8, crlf, keepalive comments, and multiline data (Review Focus #1)" {
    let p = sanguine.llm.SseParser.new()
    let e1 = p.feed(b": keepalive\r\nevent: mes")
    let e2 = p.feed(b"sage\r\ndata: {\"t\":\"\xe2\x9c")
    let e3 = p.feed(b"\x93\"}\r\n\r\n")
    assert e1.is_empty() && e2.is_empty() && e3.len() == 1
    assert e3[0].event_type == "message" && e3[0].data == "{\"t\":\"✓\"}"
}

test "anthropic and openai_chat stream decoders stitch tool calls and surface mid-stream errors (Review Focus #1)" {
    let a = decode_recorded_anthropic_tool_sse()?
    assert a.tool_name == "read" && a.tool_args == "{\"path\":\"a.txt\"}" && a.input_tokens == 120u64
    let o = decode_recorded_openai_tool_sse()?
    assert o.tool_name == "edit" && o.tool_args == "{\"path\":\"b.txt\"}" && o.reasoning == "checking file"
    let err = decode_recorded_midstream_error_sse()?
    assert err == "overloaded_error"
}
```

- [ ] **Step 3: Run tests to verify they fail**

Run: `blood test packages/auth/ packages/llm/`
Expected: FAIL with missing definitions.

- [ ] **Step 4: Implement `packages/auth` and `packages/llm`**

Seed `ModelRegistry.with_builtins()` with curated frontier models (`anthropic/claude-opus-5-6`, `anthropic/claude-sonnet-5-6`, `anthropic/claude-haiku-5-5`, `openai/gpt-5.6-luna`, `openai/gpt-5.6-sol`, `openai/gpt-6-astra`, `google/gemini-4-carbon`, `google/gemini-4-neon`, `openrouter/anthropic/claude-opus-5-6`, `kimi-coding/k3.1-pro`, `kimi-coding/k3.2-flash`, `zai/glm-5.4`, `zai/glm-5.3-flash`). In `ModelRegistry.resolve`, match exact `provider/model` before splitting a trailing `:thinking` token so colons inside model IDs resolve unambiguously. In `openai_chat.encode_request`, merge `spec.extra_body_json` (`chat_template_kwargs`, `samplingParams`, etc.) and never add `max_tokens`/`max_completion_tokens`.

- [ ] **Step 5: Run checks and tests to verify Task 2 passes**

Run: `blood check packages/auth/ packages/llm/ && blood lint packages/auth/ packages/llm/ && blood test packages/auth/ packages/llm/`
Expected: PASS.

---

### Task 3: `packages/curl` — Audited System `libcurl` Streaming FFI Transport

**Files:**
- Create: `sanguine/packages/curl/package.blood`
- Create: `sanguine/packages/curl/c/sanguine_curl.c`
- Create: `sanguine/packages/curl/curl.blood`
- Test: `sanguine/packages/curl/curl_tests.blood`

**Interfaces:**
- Consumes: `sanguine.llm` (`StreamRequest`, `HttpHeader`, `ResponseStream`, `LlmTransport`, `TransportError`), `std.tasks.CancelToken`.
- Produces (`namespace sanguine.curl`):
  - `Live` layer implementing `sanguine.llm.LlmTransport` (audited OS TLS, HTTP/2, IPv4+IPv6, proxy env vars, chunk streaming, atomic `CancelToken` abort).
  - `fetch_json(url: str, headers: Vec<sanguine.llm.HttpHeader>, timeout_ms: u64) -> str needs { CurlSys } fails { sanguine.llm.TransportError }`.

- [ ] **Step 1: Write failing loopback integration tests in `packages/curl/curl_tests.blood`**

```blood
test "curl Live streams chunked SSE from local loopback server" {
    // Bind std.sys.Net TCP listener on 127.0.0.1:0, write HTTP/1.1 chunked SSE frames, assert all chunks match verbatim
    let joined = run_loopback_sse_roundtrip()?
    assert joined == "data: hello\n\ndata: world\n\n"
}

test "curl Live surfaces HTTP 429 status and error body cleanly" {
    let err = run_loopback_http_error(429u16, "{\"error\":\"rate_limited\"}")?
    assert err is .HttpStatus { status: 429u16, body } && body.contains("rate_limited")
}

test "curl Live aborts stalled stream within 200ms on CancelToken cancel (Review Focus #5)" {
    let (cancelled, elapsed_ms) = run_loopback_cancel_probe()?
    assert cancelled && elapsed_ms < 200u64
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `blood test packages/curl/curl_tests.blood`
Expected: FAIL with missing `sanguine.curl.Live` / C symbols.

- [ ] **Step 3: Implement `c/sanguine_curl.c`, `curl.blood`, and `packages/curl/package.blood`**

In `c/sanguine_curl.c`, implement 6 narrow C ABI functions (`sanguine_curl_open`, `sanguine_curl_read_chunk`, `sanguine_curl_status`, `sanguine_curl_cancel`, `sanguine_curl_close`, `sanguine_curl_last_error`) over `curl_multi` + `curl_multi_poll` (25ms poll slices checking atomic `cancelled`), enforcing `CURLOPT_SSL_VERIFYPEER = 1L`, `CURLOPT_SSL_VERIFYHOST = 2L`, `CURLOPT_HTTP_VERSION = CURL_HTTP_VERSION_2TLS`, and `CURLOPT_NOSIGNAL = 1L`. Wrap the handle in a `linear struct` in `curl.blood` with `defer` cleanup.

- [ ] **Step 4: Run checks and tests to verify Task 3 passes**

Run: `blood check packages/curl/ && blood lint packages/curl/ && blood test packages/curl/`
Expected: PASS.

---

### Task 4: `packages/tools` — Core Toolset (`read`, `write`, `edit`, `bash`, `grep`, `find`)

**Files:**
- Create: `sanguine/packages/tools/{package.blood,registry.blood,fs_tools.blood,search_tools.blood,bash_tool.blood}`
- Test: `sanguine/packages/tools/tools_tests.blood`

**Interfaces:**
- Consumes: `sanguine.core` (`ContentBlock`, `ImageMediaType`, `ArtifactStore`, `ToolSpec`, `ToolOutput`, `ToolRunner`), Blood `diff`, `pty`, `regex`, `walk`, `std.sys.Fs`, `std.tasks.CancelToken`.
- Produces (`namespace sanguine.tools`):
  - `default_specs() -> Vec<sanguine.core.ToolSpec>`
  - `LiveTools` layer implementing `sanguine.core.ToolRunner`.

- [ ] **Step 1: Write failing tests in `packages/tools/tools_tests.blood`**

```blood
test "read slices line ranges, attaches PNG image via ArtifactStore, and refuses non-image binary" {
    provide { std.sys.MemFs, sanguine.core.ArtifactStore.Fs("/sessions") } {
        std.sys.write_text("/w/a.txt", "l1\nl2\nl3\nl4\n")?
        let r1 = sanguine.tools.run_read("/w", "s1", "{\"path\":\"a.txt\",\"offset\":2,\"limit\":2}")?
        assert !r1.is_error && r1.first_text() == "2: l2\n3: l3\n"
        std.sys.Fs.write("/w/img.png", minimal_1x1_png_bytes())?
        let r2 = sanguine.tools.run_read("/w", "s1", "{\"path\":\"img.png\"}")?
        assert !r2.is_error && r2.blocks[0] is .Image { media_type: .Png, width: 1u32, height: 1u32, .. }
        std.sys.Fs.write("/w/bin.dat", [0x00u8, 0x01u8, 0x02u8, 0xffu8])?
        let r3 = sanguine.tools.run_read("/w", "s1", "{\"path\":\"bin.dat\"}")?
        assert r3.is_error
    }
}

test "edit preserves CRLF, emits unified diff, and fails closed on ambiguous match" {
    provide { std.sys.MemFs } {
        std.sys.write_text("/w/f.txt", "a\r\nb\r\nc\r\n")?
        let ok = sanguine.tools.run_edit("/w", "{\"path\":\"f.txt\",\"old_text\":\"b\",\"new_text\":\"B\"}")?
        assert !ok.is_error && ok.diff_preview is .Some(_)
        assert std.sys.Fs.read_text("/w/f.txt")? == "a\r\nB\r\nc\r\n"
        std.sys.write_text("/w/dup.txt", "x\nx\n")?
        let ambig = sanguine.tools.run_edit("/w", "{\"path\":\"dup.txt\",\"old_text\":\"x\",\"new_text\":\"y\"}")?
        assert ambig.is_error
    }
}

test "grep and find respect .gitignore via pkg/walk and pkg/regex" {
    // Use std.r#test.TempDir with .gitignore ignoring ignored.txt; assert grep and find return tracked.txt only
    let (grep_hits, find_hits) = run_gitignore_search_test()?
    assert grep_hits == ["tracked.txt:1:needle"] && find_hits == ["tracked.txt"]
}

test "bash streams pty output, enforces idle timeout, and kills grandchild process group on cancel (Review Focus #4)" {
    let (saw_started, grandchild_dead) = run_bash_pty_cancel_and_reap_test()?
    assert saw_started && grandchild_dead
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `blood test packages/tools/tools_tests.blood`
Expected: FAIL with missing `sanguine.tools.*` symbols.

- [ ] **Step 3: Implement `packages/tools/{package.blood,registry.blood,fs_tools.blood,search_tools.blood,bash_tool.blood}`**

Key details:
- `read`: inspects PNG (`89 50 4E 47` + IHDR), JPEG (`FF D8 FF` + SOF0/SOF2), WebP (`RIFF....WEBP` + VP8/VP8L/VP8X) headers, enforces a 10 MiB image cap, persists bytes in `ArtifactStore`, and returns `ContentBlock.Image`.
- `edit`: uses Blood's `diff.edit_matches` / `diff.edit_apply`, fails closed on 0 or >1 matches, writes atomically via `std.sys.Fs.write_atomic`, and formats `diff_preview` via `diff.format_unified`.
- `bash`: spawns via `pty.Pty.spawn("/bin/sh", ["-c", cmd], ...)`, reads in 50ms slices via `Pty.read_within`, enforces wall-clock + idle-stall deadlines, spills outputs >32 KiB into `ArtifactStore` (returning tail + `ArtifactRef`), and invokes `Pty.kill_and_close(move p)` on cancel/timeout so the entire POSIX process group terminates cleanly.

- [ ] **Step 4: Run checks and tests to verify Task 4 passes**

Run: `blood check packages/tools/ && blood lint packages/tools/ && blood test packages/tools/`
Expected: PASS.

---

### Task 5: `packages/agent` — Prompt Assembler, Agent Loop, Mid-Turn Steering & Cancellation

**Files:**
- Create: `sanguine/packages/agent/{package.blood,prompt.blood,engine.blood}`
- Test: `sanguine/packages/agent/engine_tests.blood`

**Interfaces:**
- Consumes: `sanguine.core`, `sanguine.llm`, `sanguine.tools`.
- Produces (`namespace sanguine.agent`):
  - `ContextBudget { system_tokens: u64, tools_tokens: u64, history_tokens: u64, image_tokens: u64, total_tokens: u64, n_ctx: u64 }`
  - `PromptAssembler.build(base_prompt: str, agents_md: Option<str>, tools: [sanguine.core.ToolSpec], branch: [sanguine.core.SessionEntry], n_ctx: u64) -> (sanguine.llm.ChatRequest, ContextBudget)`
  - `AgentSession`, `TurnOutcome` (`Completed`, `Cancelled`, `Failed { message: str }`), `AgentLoop.run_turn(mut sess: AgentSession, user_text: str, inbox: std.sync.Channel<sanguine.core.InboxEvent>, out_events: std.sync.Sink<sanguine.core.AgentEvent>, cancel: std.tasks.CancelToken) -> TurnOutcome needs { sanguine.llm.LlmTransport, sanguine.core.ToolRunner, sanguine.core.HookBus, sanguine.core.ArtifactStore, std.sys.Fs, std.sys.Clock, std.tasks.Tasks }`.

- [ ] **Step 1: Write failing deterministic tests in `packages/agent/engine_tests.blood`**

```blood
test "agent loop executes multi-step tool call, persists session tree, and preserves strict model pin" {
    // Provide MemFs, Clock.Fixed, Tasks.Deterministic, HookBus.Noop, LlmTransport.Stub, LiveTools
    let (outcome, entry_count, pinned_model) = run_two_step_read_loop()?
    assert outcome is .Completed && entry_count == 4 && pinned_model == "anthropic/claude-opus-5-6:high"
}

test "mid-turn UserSteer injects between tool calls and UserFollowUp runs after turn completes" {
    let (steer_seen_in_req2, followup_turns) = run_steer_and_followup_test()?
    assert steer_seen_in_req2 && followup_turns == 2
}

test "mid-stream CancelToken abort always fires PostRequest and leaves valid jsonl (Review Focus #5)" {
    let (outcome, pre_count, post_count, dangling_tool_uses) = run_midstream_cancel_invariant_test()?
    assert outcome is .Cancelled && pre_count == 1 && post_count == 1 && dangling_tool_uses == 0
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `blood test packages/agent/engine_tests.blood`
Expected: FAIL with missing `sanguine.agent.*` symbols.

- [ ] **Step 3: Implement `packages/agent/{package.blood,prompt.blood,engine.blood}`**

Keep static prompt prefix (base prompt + repo `AGENTS.md` + sorted static tool schemas) byte-stable across turns for prompt/KV caching. Inside `AgentLoop.run_turn`, pair every `HookBus.fire(.PreRequest, ...)` with an immediate `defer HookBus.fire(.PostRequest, ...)`, drain `InboxEvent.UserSteer` between tool calls, persist completed entries cleanly to `.jsonl` (inserting synthetic cancelled `ToolResult` entries if aborted mid-tool so history never contains an orphan `ToolUse`), and drain `InboxEvent.UserFollowUp` after turn end.

- [ ] **Step 4: Run checks and tests to verify Task 5 passes**

Run: `blood check packages/agent/ && blood lint packages/agent/ && blood test packages/agent/`
Expected: PASS.

---

### Task 6: `packages/tui` — Inline-First + Toggleable Fullscreen `pkg/tui` Interface

**Files:**
- Create: `sanguine/packages/tui/{package.blood,state.blood,render_md.blood,overlays.blood,app.blood}`
- Test: `sanguine/packages/tui/tui_tests.blood`

**Interfaces:**
- Consumes: `sanguine.core`, `sanguine.llm`, `sanguine.agent`, Blood `tui`, `terminal`, `md`, `syntax`, `diff`, `fuzzy`.
- Produces (`namespace sanguine.tui`):
  - `TuiConfig { fullscreen: bool = false, inline_rows: u16 = 16u16 }`
  - `AppState`, `UiMsg`, `draw_frame(s: AppState, mut v: tui.View<UiMsg>)`, `handle_msg(mut s: AppState, move msg: UiMsg)`
  - `run_interactive(mut sess: sanguine.agent.AgentSession, reg: sanguine.llm.ModelRegistry, cfg: TuiConfig) -> u8 needs { ... }`.

- [ ] **Step 1: Write failing headless `tui.TestApp` tests in `packages/tui/tui_tests.blood`**

```blood
test "inline mode renders active streaming turn, context HUD, and input cleanly" {
    // Drive tui.TestApp with alt_screen: false; feed TextDelta + ContextBudget(4000 / 200000)
    let (frame_issues, focus_issues, screen) = run_inline_test_app()?
    assert frame_issues == 0 && focus_issues == 0 && screen.contains("2%")
}

test "Ctrl+F toggles inline and fullscreen VList mode without losing transcript entries" {
    let (inline_mode_before, fullscreen_after, rows_preserved) = run_fullscreen_toggle_test()?
    assert inline_mode_before && fullscreen_after && rows_preserved == 3
}

test "overlays render /tree navigator, /context token breakdown, and /model fuzzy picker" {
    let (tree_ok, ctx_ok, picker_ok) = run_overlays_test()?
    assert tree_ok && ctx_ok && picker_ok
}

test "hostile ANSI escape sequences in tool stdout are sanitized before display (Review Focus #3)" {
    let rendered = render_untrusted_tool_output("\x1b]52;c;SGVsbG8=\x07\x1b[2Jevil")
    assert !terminal.has_term_hazard(rendered) && rendered.contains("evil")
}

test "Esc cancels active turn and Enter while streaming queues UserSteer" {
    let (steer_queued, cancel_triggered) = run_steer_and_esc_key_test()?
    assert steer_queued && cancel_triggered
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `blood test packages/tui/tui_tests.blood`
Expected: FAIL with missing `sanguine.tui.*` symbols.

- [ ] **Step 3: Implement `packages/tui/{package.blood,state.blood,render_md.blood,overlays.blood,app.blood}`**

Use Blood's verified `tui.RunConfig { alt_screen: false, inline_rows: cfg.inline_rows }` by default (completed turns flush cleanly to stdout above the inline viewport; live turn, tool panel, steer/follow-up pills, `tui.TextInputState`, and `tui.kit.status_bar` stay in the inline viewport). Wire `Ctrl+F` / `--fullscreen` to `alt_screen: true` with `tui.VList`. Render streaming GFM via `pkg/md` `EventStream`, code blocks via `pkg/syntax`, diffs via `pkg/diff`, and sanitize all untrusted output via `terminal.sanitize` / `v.text_untrusted`. Drive background agent turns via `std.sync.Channel<AgentEvent>` + `terminal.WakeChannel`.

- [ ] **Step 4: Run checks and tests to verify Task 6 passes**

Run: `blood check packages/tui/ && blood lint packages/tui/ && blood test packages/tui/`
Expected: PASS.

---

### Task 7: `packages/cli` Entrypoint, Loopback End-to-End Smoke Test, Dual-Model Review Gate & Public GitHub Launch

**Files:**
- Create: `sanguine/packages/cli/{package.blood,args.blood,main.blood}`
- Test: `sanguine/packages/cli/cli_tests.blood`

**Interfaces:**
- Consumes: `sanguine.{core,auth,llm,curl,tools,agent,tui}`.
- Produces: Native binary `./target/sanguine` (`entry: "sanguine.cli.main"`), commands:
  - `sanguine [--model P/M:T] [--mode auto|sdd|manual] [--fullscreen] [--continue | --session ID]`
  - `sanguine -p <prompt> [--model P/M:T] [--mode auto|sdd|manual]`
  - `sanguine models list | refresh`
  - `sanguine doctor`

- [ ] **Step 1: Write failing tests in `packages/cli/cli_tests.blood`**

```blood
test "cli parser routes interactive, print, fullscreen, model selector, models refresh, and doctor" {
    let p1 = sanguine.cli.parse_args(["--model", "anthropic/claude-opus-5-6:xhigh", "--fullscreen"])?
    assert p1 is .Interactive { fullscreen: true, .. }
    let p2 = sanguine.cli.parse_args(["-p", "summarize README.md"])?
    assert p2 is .Print { prompt: "summarize README.md", .. }
    let p3 = sanguine.cli.parse_args(["models", "refresh"])?
    assert p3 is .ModelsRefresh
    let p4 = sanguine.cli.parse_args(["doctor"])?
    assert p4 is .Doctor
}

test "doctor redacts API keys and checks Blood/config readiness" {
    let out = run_doctor_with_fake_secret("sk-ant-do-not-print")?
    assert !out.contains("sk-ant-do-not-print") && out.contains("configured")
}

test "end-to-end binary smoke test edits temp file via loopback LLM and persists valid jsonl" {
    // Launch compiled ./target/sanguine -p against loopback HTTP mock server returning edit tool call + final text
    let (file_text, session_entries) = run_e2e_loopback_smoke()?
    assert file_text == "hello sanguine\n" && session_entries >= 4
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `blood test packages/cli/cli_tests.blood`
Expected: FAIL with missing `sanguine.cli.*` definitions.

- [ ] **Step 3: Implement `packages/cli/{package.blood,args.blood,main.blood}`**

Wire `std.sys.Host` + `sanguine.curl.Live` + `sanguine.auth.Live` + `sanguine.core.ArtifactStore.Fs` + `sanguine.core.HookBus.Noop` + `sanguine.tools.LiveTools`, load `~/.sanguine/config.toml` + repo `AGENTS.md`, validate exact `provider/model:thinking` fail-closed, and dispatch `models list|refresh`, `doctor`, `-p` print mode, or interactive `sanguine.tui.run_interactive`.

- [ ] **Step 4: Run full Milestone 1 verification suite**

Run:
```sh
blood check && blood lint && blood test && blood build sanguine.cli.main -o ./target/sanguine
./target/sanguine doctor
```
Expected: 0 check errors, 0 lint warnings, all package & e2e tests green, `./target/sanguine doctor` succeeds.

- [ ] **Step 5: Run Milestone 1 Dual-Model Independent Reviews (`carbon:xhigh` + `opus (5.6):xhigh`) BEFORE Commit & Push**

Run both reviewers in read-only mode against `sanguine`:

```sh
pi -p --no-session --no-extensions --no-skills --no-prompt-templates --no-themes --no-mcp --tools read --model google/gemini-4-carbon:xhigh \
  "Review sanguine Milestone 1 against docs/superpowers/specs/2026-12-22-sanguine-design.md. Check correctness, Blood safety/ownership/FFI (c/sanguine_curl.c), SSE chunk-split edge cases, fail-closed model selectors, zero artificial max_tokens caps, secret redaction, CancelToken + PostRequest invariants, ANSI sanitization, PTY process-group cleanup, and test coverage. Report prioritized findings with exact file paths."

pi -p --no-session --no-extensions --no-skills --no-prompt-templates --no-themes --no-mcp --tools read --model anthropic/claude-opus-5-6:xhigh \
  "Review sanguine Milestone 1 against docs/superpowers/specs/2026-12-22-sanguine-design.md. Check correctness, Blood safety/ownership/FFI (c/sanguine_curl.c), SSE chunk-split edge cases, fail-closed model selectors, zero artificial max_tokens caps, secret redaction, CancelToken + PostRequest invariants, ANSI sanitization, PTY process-group cleanup, and test coverage. Report prioritized findings with exact file paths."
```

- [ ] **Step 6: Resolve every confirmed finding from both reviewers & re-verify**

Address all confirmed findings from `google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh`, add regression tests for any bug found, polish `README.md` (Blood `0.0.19` showcase, architecture diagram, quickstart, honest pre-alpha status), and re-run:
```sh
blood check && blood lint && blood test && blood build sanguine.cli.main -o ./target/sanguine
```
Expected: All checks, lint, tests, and native build pass cleanly after review fixes.

- [ ] **Step 7: Create public GitHub repo (`slb350/sanguine`) with Blood showcase topics, commit, tag, and push**

Run:
```sh
git status
git add .
git commit -m "feat: Sanguine Milestone 1 — coding agent harness written natively in Blood"
gh repo create slb350/sanguine --public --description "A stupidly fast, extensible coding agent harness written natively in Blood (blood-lang.org)" --source=. --remote=origin --push
gh repo edit slb350/sanguine --add-topic blood --add-topic blood-lang --add-topic coding-agent --add-topic ai-agent --add-topic tui --add-topic mcp --add-topic systems-programming --add-topic cli
git tag -a v0.1.0-m1 -m "Sanguine v0.1.0-m1 — Milestone 1 built natively in Blood 0.0.19"
git push origin v0.1.0-m1
```
Expected: Public repo live at `https://github.com/slb350/sanguine` with Blood-focused README, GitHub topics (`blood`, `blood-lang`, etc.), clean first commit, and `v0.1.0-m1` tag — zero unreviewed code ever pushed.
