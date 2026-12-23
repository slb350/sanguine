# Sanguine — Milestone 3 (Loop Refinements, Smart Compaction, Decision Model & Checkpoints) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build and ship Milestone 3 (**Phase 3a + Phase 3b**) of **Sanguine** (`slb350/sanguine`), delivering `Retry-After`-aware transport retries, parallel-safe tool execution (up to 16 concurrent calls with per-server/per-extension lock splitting), prefix-free `read` + `read_artifact`, output-replacing `tool_result` hooks, command/script-scoped `bash` session approvals, a three-tier smart compaction pipeline (`packages/compaction`) with native `decision` model extraction and `recall_session` lossless pre-compaction recall built on the append-only context model, shadow-git checkpoints with transactional `/rewind`, and macOS clipboard image paste. It ships as two releases, each with its own review gate: **3a** (Tasks 1-4, tag `v0.3.0-m3a`) and **3b** (Tasks 5-10, tag `v0.4.0-m3b`). Task 4 reworks the extension and MCP locking that `ea4ab36` settled, so it is reviewed and released before compaction builds on it.

**Architecture:** Extend the acyclic Blood `0.0.19` workspace with one new package—`sanguine.compaction` (`deps: [sanguine.core, sanguine.llm]`, `caps: [.Clock, .Scheduler]`)—while adding concurrent tool calls through `ToolRunner` and lock splitting across `McpManager` and `ExtensionHost`, and introducing two small service boundaries in `sanguine.core` (`CheckpointStore` and `ClipboardImage`) implemented in `sanguine.tools` (`pkg/git` + `pkg/diff` + isolated shadow `git` + macOS JXA AppKit pasteboard). Every subsystem builds directly on the append-only `PromptPrefix`/`ContextUpdate` model and remains offline-testable via Blood `provide` layers. The code baseline is `ea4ab36`.

**Tech Stack:** Blood `0.0.19` (`blood`), Blood first-party packages (`git`, `diff`, `jsonrpc`, `toml`, `walk`, `tui`, `terminal`, `md`, `fuzzy`, `pty`, `regex`), Blood stdlib (`std.sync.Shared`/`Mutex`/`Channel`/`Atomic`, `std.tasks` `scope`/`fork`/`CancelToken`, `std.crypto.sha256`, `std.sys.Random`, `std.sys.Process`), system `libcurl` (`packages/curl`), external `git` (isolated shadow `GIT_DIR` only), macOS `/usr/bin/osascript` (JXA `AppKit`), `gh` CLI (`slb350`).

**Spec:** [docs/superpowers/specs/2026-12-22-sanguine-design.md](../../specs/2026-12-22-sanguine-design.md) *(revised 2026-12-23: Sections 5.2, 5.3, 5.4, 5.5, 5.8, and Phase 3a + Phase 3b of Section 7)*

## Global Constraints

- **Toolchain & FFI floor:** Blood `0.0.19` on macOS Apple Silicon (primary) and Linux x86-64/arm64 (secondary). Zero `unsafe` in `.blood`; keep local C FFI strictly confined to `packages/curl`.
- **Audited TLS & secret hygiene:** All outbound LLM and remote MCP traffic uses `sanguine.curl`; never leak API keys, OAuth tokens, or sensitive headers in retry notices, compaction logs, checkpoint notes, or `.jsonl` entries.
- **No artificial `max_tokens` caps:** Never set arbitrary per-request `max_tokens` / `max_completion_tokens` caps on either main turns or `decision` model compaction calls (omit when optional; fit to `min(model.max_output_tokens, remaining_context)` only when Anthropic Messages requires it).
- **Append-only context & signed-thinking safety:** Never silently mutate `system`, `tools`, or earlier messages underneath signed thinking (`Thinking.signature`, `RedactedThinking`, OpenAI encrypted `ProviderItem`). Only Tier 0 masking and Tier 1/2 compaction rewrite history. Tier 0 keeps the current `PromptPrefix` byte for byte and drops reasoning from the earliest edited message on, so reasoning before that message stays valid. Tier 1/2 writes a fresh `PromptPrefix` and drops all reasoning from before it. Keeping any reasoning under a changed prefix is a 400 on Opus 5.6 and Sonnet 5.6.
- **Shadow-git isolation:** Checkpoints live strictly under `~/.sanguine/checkpoints/<repo-hash>.git` (`GIT_DIR` + `GIT_WORK_TREE`); never modify `<repo>/.git`, never inherit user git hooks/signing config (`GIT_CONFIG_NOSYSTEM=1`, `GIT_CONFIG_GLOBAL=/dev/null`), and always skip nested untracked git repositories. Snapshots are byte-exact: `<shadow>/info/attributes` holds `* -text -filter -ident -working-tree-encoding`, because the repository's own `.gitattributes` applies whatever `core.autocrlf` says. Every checkpoint commit has a ref, and one process at a time uses a shadow repo.
- **Fail-closed safety boundaries:** Non-retryable provider errors and `Retry-After > 60s` fail fast; `fail_closed` `tool_result` hooks withhold output on crash/timeout; `decision_model` selectors resolve fail-closed against `ModelRegistry`; scoped `bash` session approvals reject shell control operators for generalization. What an MCP server says about its own tools never lowers an approval requirement: `readOnlyHint` allows parallel execution and nothing else.
- **Commits and reviews:** Work on one branch per release (`m3a`, `m3b`). The commit at the end of each task goes on that branch after `/sized-review` of the staged diff. Nothing is merged to `main`, tagged, or pushed until both `anthropic/claude-opus-5-6:xhigh` and `google/gemini-4-carbon:xhigh` have independently reviewed the whole release and every finding is fixed via TDD.
- **Before Task 1:** check that both reviewers answer. On 2026-12-23 the Google account's free-tier quota for `gemini-4-carbon` was 0, so this gate can't pass until billing is enabled there, or until another second reviewer is named here and in `AGENTS.md`.
- **File size:** 600 lines soft, 800 hard, tests included. `packages/tui/state.blood` (564), `packages/tui/tui_tests.blood` (543), `packages/llm/llm_tests.blood` (541), and `packages/ext/mcp.blood` (501) have no room, so new tests go in the new files named in each task, and `state.blood` and `mcp.blood` are split before anything is added to them.

## Contracts Since `ea4ab36`

- The UI sends commands with `ask(cmd_ch, jobs, cmd)`. A new `WorkerCmd` that waits for a model, an extension, or an external process runs inside `run_job`, so `Esc` can end it. The UI is busy until `WorkerIdle`.
- `HookBus.fire` takes a cancel token. Hooks whose answer counts go through `ExtensionHost.ask_hooks`, one extension after another. The others go through `tell_hooks`, which tells all extensions at once and ignores the answers. `tool_result` and `pre_compact` move to the first group in Tasks 3 and 6.
- Queued prompts (`InboxEvent`, `QueuedPrompt`, `HeldPrompt`) carry `typed`. A typed prompt that `Esc` kept from being sent comes back through `PromptUnsent` or `ReturnPrompt` and ends in `AppState.take_back`.
- `freeze_prefix` adds agent-level tools such as `call_tool` to the registry's list.
- `sanguine docs` and the built-in skill come from `packages/cli/bundled_docs.blood`, which `python3 scripts/bundle_docs.py` writes. A test fails when it is out of date.

## Review Focus

1. **Partial-stream retry duplication, non-retryable 429 quota, & `Retry-After > 60s`:** Retrying after >=1 streamed output delta would duplicate tokens and corrupt tool calls; HTTP 429 with a quota or billing error code or HTTP 400/401/403 must stop on attempt 1; `Retry-After: 90` must report immediately instead of sleeping; a rate limit whose text happens to mention billing must still be retried; `Esc` during retry wait must abort promptly → pinned in **Task 1**.
2. **Parallel tool batch deadlock, result-order scrambling, & mid-wave cancellation:** Executing >16 consecutive parallel-safe calls (mixing built-ins, MCP tools across servers, and extension tools across extensions) followed by a mutating barrier must cap active concurrency at 16, avoid outer-mutex serialization across MCP/extension hosts, emit `ToolResult`s in exact model request order, and record a result for every call on mid-wave `Esc`. An MCP server that declares `readOnlyHint` must still ask in manual mode → pinned in **Task 4**.
3. **Scoped `bash` session approval bypass & `tool_result` `fail_closed` leak:** Approving `./scripts/check.sh foo` for session must allow `./scripts/check.sh bar` only while `check.sh`'s SHA-256 is unchanged, and must re-prompt if `check.sh` changes by 1 byte, if the command includes `;`, `&&`, `||`, `|`, `` ` ``, `$(...)`, or `<`/`>`, or for bare PATH commands (`rm foo` must never approve `rm bar`); a failing `fail_closed` `tool_result` hook must withhold both text and `diff_preview` from the model, and no artifact may hold output that the hook hasn't seen → pinned in **Task 3**.
4. **Signed-thinking corruption, multi-compaction survival under a pasted-log flood, & lossless recall:** Tier 0 masking must drop `Thinking`/`RedactedThinking`/`ProviderItem` from the earliest edited message onward and leave the prefix alone; one long autonomous turn must be maskable; a failed, vetoed, or insufficient compaction must not run again at every step; Tier 1/2 compaction must preserve every user prompt (proportional budget so one 50 KB pasted log cannot crowd out earlier prompts), every user-attached image, and all loaded skill names across **two consecutive compactions**, snap invalid/mid-tool `cut_after_entry_id` boundaries safely, keep pre-compaction nodes navigable via `/tree`, and allow the model to search/expand compacted entries via `recall_session` (still passing through `tool_result` redaction hooks) → pinned in **Task 5**, **Task 6**, and **Task 7**.
5. **Partial `/rewind` failure rollback & shadow-git isolation:** If restoring files fails partway (e.g., an unwritable/read-only path during restore) or session persist fails, all restored files, the session's active leaf, and the user's in-progress prompt text must roll back cleanly to exact pre-rewind state; a rewind must land before the prompt of the turn, not inside it; shadow-git snapshots must be byte-exact, survive `git gc`, skip nested untracked git repos, and leave `<repo>/.git` untouched → pinned in **Task 8** and **Task 9**.

---

## Acyclic Package DAG (Milestone 3 Additions)

```text
sanguine.core (caps: [])
  ├── tool_types.blood     (+parallel_safe on ToolSpec, +ToolOutput.spill, +ToolRunner.is_parallel_safe)
  ├── events.blood         (+HookDecision.ReplaceOutput, HookDecision.CompactHints, HookBus.wants; images on queued prompts)
  ├── session.blood        (+EntryKind.ObservationMask, +before_id on EntryKind.Checkpoint)
  ├── checkpoints.blood    [NEW] (CheckpointStore service + Noop layer, RewindScope, CheckpointError)
  └── clipboard.blood      [NEW] (ClipboardImage service + Noop layer, ClipboardImageResult)
sanguine.llm (caps: [])
  ├── transport.blood      (+retry_after & error_code on TransportError.HttpStatus; shared build_stream_request)
  ├── retry.blood          [NEW] (RetryDecision, wait parsers, error classifier, backoff+jitter, stream_with_retry for agent and compaction)
  └── sanguine.curl        (capture Retry-After header + JSON error code on HTTP >= 300 in Live.stream_into)
sanguine.compaction [NEW]  (deps: core, llm; caps: [.Clock, .Scheduler])
  ├── package.blood        (auto-discovered by workspace.blood `members: ["packages/*"]`)
  ├── schema.blood         (@derive(std.Json) CompactionExtraction, CompactionState, fair user-prompt budgeter)
  ├── tier0.blood          (single-pass lossless observation + stale tool-image masking + ArtifactStore spill)
  ├── tier1.blood          (pre_compact hooks + decision model structured extraction + cache-reusing prefix)
  ├── recall.blood         [NEW] (pure `recall_branch` search & expand over pre-compaction SessionTree entries)
  └── pipeline.blood       (Tier 0 -> Tier 1 -> Tier 2 CompactionCheckpoint + post_compact hook)
sanguine.tools             (+Dep { name: "git", source: .Blood })
  ├── fs_tools.blood       (remove line-number prefixes in run_read; add run_read_artifact)
  ├── bash_tool.blood      (returns full output; the agent stores what is too long)
  ├── registry.blood       (parallel_safe: true on read/grep/find/read_artifact; is_parallel_safe_tool)
  ├── checkpoint.blood     [NEW] (LiveCheckpoints: shadow git, pkg/git+pkg/diff preview, non-git blobs, rollback)
  └── clipboard.blood      [NEW] (MacOsClipboardImage: JXA AppKit NSPasteboard PNG/TIFF -> ArtifactStore)
sanguine.ext               (per-ext/per-server Shared<Mutex<...>> lock split; readOnlyHint; parallel_safe_tools; replace_output; pre_compact hints)
sanguine.agent             (+dep sanguine.compaction, +cap .Random; parallel 16-wide pool, bash_approval.blood, tool_output.blood, recall_session spec + branch dispatch, compaction triggers + checkpoint hooks, multimodal turns)
sanguine.tui               (+dep sanguine.compaction; /compact, /rewind overlay + rollback, Ctrl+V & /paste image chips, /context thresholds)
sanguine.cli               (CompositeTools lock-free parallel dispatch, read_artifact, LiveCheckpoints, MacOsClipboardImage, decision_model target, docs)
```

---

## Phase 3a — Loop & Tool Refinements (Release `v0.3.0-m3a`)

### Task 1: Transport Retries with `Retry-After`, Provider Error Classification & Pre-Stream Guard

**Files:**
- Modify: `packages/llm/transport.blood`
- Create: `packages/llm/retry.blood`
- Modify: `packages/curl/curl.blood`
- Modify: `packages/agent/package.blood` (add `.Random` to `caps` and `test_caps` for retry jitter)
- Modify: `packages/agent/model_step.blood`, `packages/agent/engine.blood`, `packages/tui/turn.blood`, `packages/tui/worker.blood`, `packages/tui/app.blood`, `packages/cli/print_run.blood` (propagate `std.sys.Random` in `needs` clauses)
- Test: `packages/llm/retry_tests.blood` [NEW], `packages/curl/curl_tests.blood`, `packages/agent/engine_tests.blood`

**Interfaces:**
- Produces (`sanguine.llm`):
  - `TransportError.HttpStatus { status: u16, body: str, retry_after: Option<str> = .None, error_code: Option<str> = .None }`
  - `pub const MAX_RETRY_ATTEMPTS: u64 = 5`
  - `pub const MAX_RETRY_WAIT_MS: u64 = 60_000`
  - `pub enum RetryDecision { Retry { delay_ms: u64, reason: str }, Stop { message: str } }`
  - `pub fn extract_provider_error_code(body: str) -> Option<str>` (parses JSON `error.code` when it is a string, `error.type`, `error.status` as Gemini sends it, or top-level `code`/`type`)
  - `pub fn body_retry_delay_ms(body: str) -> Option<u64>` (Gemini puts the wait in the body: `retryDelay` of the `google.rpc.RetryInfo` detail, such as `"39048s"`)
  - `pub fn parse_retry_after_ms(raw: str, now_wall_ms: u64) -> Option<u64>` (supports both integer seconds and RFC 9110 IMF-fixdate HTTP-date strings, clamped to `>= 0`)
  - `pub fn classify_retry(err: TransportError, attempt: u64, now_wall_ms: u64, jitter_unit_u16: u16) -> RetryDecision`
  - `pub fn is_retryable_sse_error(kind: str, message: str) -> bool` (true for `overloaded_error`, `rate_limit_error`, `api_error`, `server_error`, `internal_error`; false for quota/billing/auth/invalid_request)
  - `pub fn is_context_overflow(err: TransportError) -> bool` (the request is longer than the model's window; Task 7 answers it with a compaction. Look up each provider's code and message when implementing)
  - `pub fn stream_with_retry(...) needs { LlmTransport, std.sys.Random, std.sys.Clock, std.tasks.Tasks }` (the attempt loop, shared by `run_model_step` and the Tier 1 extraction, with a notice sink for the status line. `packages/llm` keeps `caps: []`, since the function only asks for these services)
- Produces (`sanguine.curl`):
  - `Live.stream_into` reads response headers via `read_response_headers(tr.handle)` on `code >= 300`, extracts `Retry-After` (case-insensitive) and `sanguine.llm.extract_provider_error_code(body_txt)`, and populates all four `TransportError.HttpStatus` fields.
- Consumes (`sanguine.agent`): `stream_with_retry`.

- [ ] **Step 1: Write failing tests for retry classification, `Retry-After` parsing, header capture, and pre-stream retry loop**
  - `packages/llm/retry_tests.blood`:
    - `"parse_retry_after_ms parses integer seconds and IMF-fixdate HTTP-date"` — verifies `"7"` -> `7000`, `"Wed, 21 Oct 2015 07:28:10 GMT"` against `07:28:00 GMT` -> `10000`, and malformed strings -> `.None`.
    - `"classify_retry retries 429 5xx network and honors Retry-After floor with backoff and jitter"` — verifies attempt 1..4 produce `.Retry { delay_ms >= retry_after_ms }`, attempt 5 stops (`MAX_RETRY_ATTEMPTS = 5`).
    - `"classify_retry fails fast on non-retryable quota billing auth invalid_request and Retry-After over 60s"` — pins **Review Focus #1**: HTTP 429 with `insufficient_quota` / `billing_hard_limit_reached`, HTTP 401/400/403, and HTTP 429 with `Retry-After: 90` all return `.Stop` on attempt 1 (reporting the 90s server wait without sleeping).
    - `"classify_retry goes by the error code and reads Gemini's wait from the body"` — a 429 with `status: "RESOURCE_EXHAUSTED"`, a message that says `check your plan and billing details`, and `retryDelay: "14s"` retries after at least 14 s; the same body with `"39048s"` stops and reports the wait.
  - `packages/curl/curl_tests.blood`:
    - `"curl Live stream_into captures Retry-After header and provider error_code on HTTP 429"` — loopback mock server replies `429 Too Many Requests` with `Retry-After: 3` and JSON `{"error":{"type":"rate_limit_error","message":"slow down"}}`; verifies `TransportError.HttpStatus` carries `status: 429`, `retry_after: .Some("3")`, `error_code: .Some("rate_limit_error")`.
  - `packages/agent/engine_tests.blood`:
    - `"model step retries pre-stream 429 and 503 with status notice and succeeds on attempt 3"` — `LlmTransport.Stub` returns `429` (`Retry-After: 0`), `503`, then valid SSE stream; asserts 3 requests sent, `StatusNotice` mentions attempt `1/5` and `2/5`, and final assistant text is intact.
    - `"model step never retries after any output delta has streamed"` — pins **Review Focus #1**: `Stub` streams one `TextDelta` then fails with `TransportError.Network`; asserts `seen_requests.len() == 1` (zero retry, no duplicate output).
    - `"model step aborts retry backoff promptly when cancel token fires"` — pins **Review Focus #1**: `Stub` returns `429` with `Retry-After: 10`; cancel token fires after 30ms; asserts `TurnOutcome.Cancelled` and `seen_requests.len() == 1`.

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/llm/ packages/curl/ packages/agent/`
  - Expected: FAIL (missing `retry.blood` symbols / `HttpStatus` fields).

- [ ] **Step 3: Implement `packages/llm/retry.blood`, `TransportError.HttpStatus` fields, and `packages/curl/curl.blood` header extraction**
  - Backoff formula in `classify_retry`: exponential base `500ms * 2^(attempt - 1)` capped at `30_000ms` + uniform jitter in `[0, base / 2]` from `jitter_unit_u16`; wait = `max(backoff_with_jitter, retry_after_ms)`. If `retry_after_ms > 60_000`, return `.Stop` immediately with a message stating the requested delay exceeds the 60s cap.
  - Non-retryable check: HTTP `400`, `401`, `402`, `403`, `404`, `422`, or any status (including `429`) whose `error_code` contains `insufficient_quota`, `billing`, `credit_balance`, `authentication`, `invalid_api_key`, `invalid_request`, or `context_length_exceeded` returns `.Stop`. Only a body without a code has its message text searched, and then for these names except `billing`, which Gemini's message for per-minute limits contains too.
  - The server's wait is `Retry-After`, or `body_retry_delay_ms` when that header is missing.
  - Retryable statuses: `408`, `429` (non-quota/non-billing), `500`, `502`, `503`, `504`, `520..=529`, plus `TransportError.Network` and `TransportError.Timeout`.

- [ ] **Step 4: Implement `stream_with_retry` in `packages/llm/retry.blood` and use it in `packages/agent/model_step.blood`**
  - Track `emitted_any_output: bool` (set true on first `TextDelta`, `ThinkingDelta`, `RedactedThinking`, `OutputItem`, or `ToolCallStart`).
  - `stream_with_retry` runs the `1..=MAX_RETRY_ATTEMPTS` loop. `run_model_step` calls it after the `PreRequest` hook, so lease hooks wrap the full logical model step once via `defer fire_post_request_quiet`.
  - On pre-output `TransportError` or retryable pre-output SSE `StreamEvent.Error`, consult `classify_retry` (sampling 2 bytes from `std.sys.Random.bytes(2)` for `jitter_unit_u16`, defaulting to `0` on `Errno`). Emit `.StatusNotice { text: "retrying (${attempt}/${MAX_RETRY_ATTEMPTS}) in ${wait_label} (${reason})..." }` and sleep in `25ms` cancel-checked slices until `delay_ms` elapses or `cancel.is_cancelled()`.
  - If `emitted_any_output == true`, never retry—fail immediately.

- [ ] **Step 5: Run tests to verify GREEN and commit**
  - Run: `blood test packages/llm/ packages/curl/ packages/agent/`
  - Expected: PASS (all new and existing tests pass).
  - Commit: `git commit -m "feat(llm,curl,agent): add Retry-After aware pre-stream transport retries"`

---

### Task 2: Prefix-Free `read` & `read_artifact` Built-In Tool

**Files:**
- Modify: `packages/tools/fs_tools.blood`
- Modify: `packages/tools/registry.blood`
- Modify: `packages/cli/runtime.blood` (dispatch `"read_artifact"` in `CompositeTools.execute`)
- Test: `packages/tools/tools_tests.blood`

**Interfaces:**
- Consumes: `sanguine.core.ArtifactStore`, `sanguine.core.is_safe_session_id`, `sanguine.tools.detect_image`.
- Produces (`sanguine.tools`):
  - `run_read(cwd, session_id, args_json)` emits raw text lines without `"N: "` line-number prefixes (preserving `offset`, `limit`, `256 KiB` cap + truncation footer, `(nothing to show: ...)`, image attachment, binary rejection, and `protected_reason`).
  - `pub fn run_read_artifact(session_id: str, args_json: str) -> sanguine.core.ToolOutput needs { sanguine.core.ArtifactStore }`
  - `default_specs()` includes `read_artifact` (`{ artifact_id (required), offset?, limit? }`, `mutating: false`). `recall_session` is not in this list: it joins the tool list at the first compaction (Task 7).

- [ ] **Step 1: Write failing tests for prefix-free `read`, CRLF `write` regression, and `read_artifact` (text paging, image re-load, traversal rejection)**
  - `packages/tools/tools_tests.blood`:
    - Update existing `run_read` line-range assertions to expect raw lines (`"alpha\nbeta\n"`, NOT `"1: alpha\n2: beta\n"`).
    - `"run_read emits raw lines without line-number prefixes across offset and limit"` — verifies exact byte-for-byte content match with source lines and confirms `edit` matches read text directly.
    - `"run_read_artifact reads text artifact with offset and limit without line prefixes"` — stores multi-line text in `ArtifactStore`, reads slice `offset: 2, limit: 2`, asserts raw lines returned.
    - `"run_read_artifact reloads image artifact as ContentBlock.Image and rejects traversal ids"` — stores valid PNG in `ArtifactStore`, reads back `.Image { media_type: .Png, width, height }`; asserts `artifact_id: "../secret"` returns `is_error: true`.
    - Verify existing CRLF-preserving `run_write` test still passes (or add `"run_write preserves CRLF when overwriting a CRLF file"` if not already present).

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/tools/`
  - Expected: FAIL (`run_read` still emits `"1: "`, `run_read_artifact` undefined).

- [ ] **Step 3: Remove line-number prefixes in `run_read` and implement `run_read_artifact`**
  - In `packages/tools/fs_tools.blood`: factor a shared `priv fn slice_utf8_text_lines(text: str, label: str, offset: u64, limit: u64) -> sanguine.core.ToolOutput` used by both `run_read` and `run_read_artifact` (DRY: same 1-indexed `offset`/`limit`, `MAX_TEXT_READ_BYTES = 262_144`, UTF-8 floor boundary, zero line-number prefixes).
  - In `run_read_artifact`: validate `artifact_id` via `sanguine.core.is_safe_session_id`, fetch via `ArtifactStore.get_bytes(session_id, artifact_id)`, check `detect_image` -> return `.Image` block if valid image (`<= 10 MiB`), reject non-image binary via `looks_binary`, else delegate to `slice_utf8_text_lines`.
  - Register `read_artifact` in `default_specs()`, `LiveTools.execute`, and `CompositeTools.execute` (`packages/cli/runtime.blood`).

- [ ] **Step 4: Run tests to verify GREEN and commit**
  - Run: `blood test packages/tools/ packages/cli/`
  - Expected: PASS.
  - Commit: `git commit -m "feat(tools): drop read line-number prefixes and add read_artifact tool"`

---

### Task 3: `tool_result` Hook Output Replacement & Scoped `bash` Session Approvals

**Files:**
- Modify: `packages/core/events.blood`, `packages/core/tool_types.blood`
- Modify: `packages/ext/manifest.blood`, `packages/ext/host.blood`, `packages/ext/mcp_decode.blood`
- Modify: `packages/tools/bash_tool.blood`
- Create: `packages/agent/bash_approval.blood`, `packages/agent/tool_output.blood`
- Modify: `packages/agent/session.blood`, `packages/agent/tool_calls.blood`
- Modify: `packages/tui/overlays.blood` (clarify `bash` manual prompt wording)
- Test: `packages/ext/tool_result_tests.blood` [NEW], `packages/agent/tool_output_tests.blood` [NEW], `packages/agent/bash_approval_tests.blood` [NEW]; `packages/tools/tools_tests.blood` and `packages/ext/mcp_tests.blood` (their 32 KB spill assertions move to `tool_output_tests.blood`)

**Interfaces:**
- Produces (`sanguine.core`):
  - `HookDecision.ReplaceOutput { text: str }` added to `HookDecision`.
  - `HookBus.wants(point: HookPoint) -> bool` (whether any extension subscribes, a guard that failed to start included).
  - `ToolOutput.spill: SpillPolicy = .Never` (`Never`, `KeepStart`, or `KeepEnd`: whether the agent stores text over 32 KB as an artifact, and which end stays visible. `bash` sets `KeepEnd` and MCP tools `KeepStart`, as today. `read` and `read_artifact` page their own output and may return 256 KB, so they stay `Never`).
- Produces (`sanguine.ext`):
  - `ExtensionHost.fire_hook(.ToolResult, payload_json)` parses `{"action":"replace_output","text":"..."}`, chains updated `output` text into subsequent `tool_result` hooks, and returns `.ReplaceOutput { text }` (or `.Deny { reason }` if a `fail_closed` extension denies, crashes, or times out, or if a failed-guard manifest blocks `tool_result`).
  - `failed_guard_blocks` adds `hk_name == "tool_result"` under `deny_all_security_hooks`.
- Produces (`sanguine.agent`):
  - `pub const MAX_HOOK_OUTPUT_BYTES: u64 = 524_288` (the payload is JSON inside JSON, where one control character takes 7 bytes, and a frame may hold 4 MiB)
  - `pub fn spill_oversized(session_id: str, move out: sanguine.core.ToolOutput) -> sanguine.core.ToolOutput needs { sanguine.core.ArtifactStore }` (follows `out.spill` and leaves an `.ArtifactRef` with today's previews. Replaces the spilling in `bash_tool.blood` and `push_text_or_spill`, which ran before any hook)
  - `pub struct ApprovedScript { pub canonical_path: str, pub sha256_hex: str }`
  - `pub struct BashSessionApprovals { pub exact_commands: Set<str>, pub scripts: Vec<ApprovedScript> }`
  - `pub fn BashSessionApprovals.new() -> BashSessionApprovals`
  - `pub fn extract_simple_script_target(cwd: str, command: str) -> Option<str> needs { std.sys.Fs }`
  - `pub fn BashSessionApprovals.record(mut a: BashSessionApprovals, cwd: str, command: str) needs { std.sys.Fs }` (stores a script command only under `scripts` and any other command only under `exact_commands`; in both, an edited script would still match by its command line)
  - `pub fn BashSessionApprovals.is_approved(a: BashSessionApprovals, cwd: str, command: str) -> bool needs { std.sys.Fs }`
  - `AgentSession.bash_approvals: BashSessionApprovals`

- [ ] **Step 1: Write failing tests for `tool_result` output replacement / fail-closed withholding and scoped `bash` session approvals**
  - `packages/ext/tool_result_tests.blood`:
    - `"tool_result hook receives name args output is_error and replaces model-visible output"` — spawns test extension subscribing to `tool_result`, verifies it receives full `{name, args, output, is_error}` and returns `{"action":"replace_output","text":"[REDACTED]"}`; verifies chained second `tool_result` hook receives `"[REDACTED]"`.
    - `"fail_closed tool_result hook crash withholds tool output from model"` — pins **Review Focus #3**: extension exits non-zero during `tool_result` (`fail_closed`); verifies `fire_hook` returns `.Deny`.
  - `packages/agent/tool_output_tests.blood`:
    - `"a hook sees all of a long output before any of it is stored"` — pins **Review Focus #3**: a tool returns 100 KB with a secret in the first KB; the hook gets all of it and redacts; asserts that neither the `ToolResult` nor any artifact in the `ArtifactStore` stub contains the secret, and that `.Deny` stores nothing.
    - `"output past MAX_HOOK_OUTPUT_BYTES is cut off when a hook subscribes and kept when none does"` — also sends 512 KB of control characters and asserts that the frame stays under `EXT_MAX_FRAME_BYTES`.
    - `"spill_oversized keeps the end of bash output, the start of MCP output, and all of a 200 KB read"`
    - `"tool_result ReplaceOutput replaces text and clears diff_preview; fail_closed Deny withholds output"` — pins **Review Focus #3**: verifies `ToolResult` content sent back to model contains ONLY replaced text (and `ToolCallEnd.diff_preview == .None`), and `.Deny` emits error `ToolResult` withholding raw output and `diff_preview`.
  - `packages/agent/bash_approval_tests.blood`:
    - `"manual mode bash AllowSession scopes to exact command or unchanged script SHA-256"` — pins **Review Focus #3**:
      1. Approving `"echo hi"` for session approves `"echo hi"` again, but re-prompts on `"echo bye"` and `"rm -rf /tmp/x"`.
      2. Approving `"./scripts/check.sh --fast"` approves `"./scripts/check.sh --all"` and `"bash ./scripts/check.sh --v"` while `check.sh` bytes are unchanged.
      3. Editing `check.sh` by 1 byte invalidates the approval and triggers `ApprovalGate.check` again!
      4. Commands with shell control operators (`"./scripts/check.sh; echo pwn"`, `"./scripts/check.sh && id"`, `"./scripts/check.sh | cat"`, `"./scripts/check.sh $(whoami)"`, `"./scripts/check.sh > /tmp/out"`, `"python3 -c 'print(1)'"`) NEVER generalize via script approval (only exact string equality matches).

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/ext/ packages/agent/`
  - Expected: FAIL (`ReplaceOutput` / `spill_oversized` / `BashSessionApprovals` undefined).

- [ ] **Step 3: Implement `HookDecision.ReplaceOutput` in `core`, `ext`, and `agent`**
  - `run_bash_with_env` and the MCP decoder return the whole text (`bash` still stops capturing at 4 MiB). One function in `tool_calls.blood`, `finish_tool_output`, fires the hook on it, applies the answer, and only then calls `spill_oversized`, so an artifact never holds more than the hook allowed. `run_tool_call` and the parallel waves of Task 4 both use it.
  - `packages/agent/tool_calls.blood`: when `HookBus.wants(.ToolResult)`, assemble the payload `{"name":..., "args":..., "output":..., "is_error":...}` with the full text. Text past `MAX_HOOK_OUTPUT_BYTES` is cut off for the hook and for the model alike, with a note, because nobody has checked it. `KeepEnd` cuts the start, everything else the end. Apply `HookDecision`:
    - `.ReplaceOutput { text }` -> `tool_out.blocks = [.Text { text }]`, `tool_out.diff_preview = .None`
    - `.Deny { reason }` -> `tool_out = sanguine.core.ToolOutput.error("tool output withheld by hook: $reason")`
  - `packages/ext/host.blood`: `fire_hook` sends `.ToolResult` through `ask_hooks` instead of `tell_hooks`, and still clears the `tool_renderer` widgets afterwards.
  - `packages/ext/host.blood`: handle `action == "replace_output"` on `.ToolResult`, updating `current_payload` with the rewritten `"output"` while preserving `name`, `args`, `is_error` for any downstream hook.

- [ ] **Step 4: Implement `packages/agent/bash_approval.blood` and wire `AgentSession.bash_approvals`**
  - Tokenize `command` with strict POSIX quote scanning (single & double quotes, backslash escapes outside single quotes). Immediately return `.None` from `extract_simple_script_target` if ANY unquoted `;`, `&`, `|`, `<`, `>`, `(`, `)`, `` ` ``, `\n`, `\r`, or unquoted/double-quoted `$(`, `` ` ``, `${`, or leading `VAR=val` env assignment appears.
  - Script target resolution:
    - If token 0 contains `/`: candidate is token 0.
    - Else if token 0 is a known interpreter (`sh`, `bash`, `zsh`, `dash`, `python`, `python3`, `node`, `bun`, `ruby`, `perl`) and token 1 exists and does NOT start with `-` (rejecting `-c`/`-e`/`-m`/flags): candidate is token 1.
    - Else: return `.None` (bare PATH commands like `rm`, `git`, `cargo` match ONLY exact command strings!).
  - Resolve candidate relative to `cwd` via `std.sys.Fs.resolve`, verify `Fs.stat` is `.File`, and hash contents with `std.enc.hex_32(std.crypto.sha256(bytes))`.
  - In `run_tool_call`: when `req.name == "bash"`, check/record `sess.bash_approvals` instead of `sess.session_approved_tools`. Update `packages/tui/overlays.blood` banner for `bash` to say `[a] this command/script for session`.

- [ ] **Step 5: Run tests to verify GREEN and commit**
  - Run: `blood test packages/core/ packages/tools/ packages/ext/ packages/agent/ packages/tui/`
  - Expected: PASS.
  - Commit: `git commit -m "feat(agent,ext,tools): let tool_result hooks replace output and scope bash session approvals"`

---

### Task 4: Parallel-Safe Tool Execution (Up to 16 Concurrent) & Per-Server / Per-Extension Lock Splitting

**Files:**
- Modify: `packages/core/tool_types.blood`
- Modify: `packages/tools/registry.blood`
- Modify: `packages/ext/manifest.blood`, `packages/ext/host_rpc.blood`, `packages/ext/host.blood`, `packages/ext/mcp_decode.blood`, `packages/ext/mcp.blood` (first move `LiveMcpServer` and its connection and RPC functions to `packages/ext/mcp_conn.blood`), `packages/ext/mcp_http.blood`
- Modify: `packages/cli/runtime.blood`
- Modify: `packages/agent/tool_calls.blood`, `packages/agent/engine.blood`
- Modify: `packages/tui/state.blood`, `packages/tui/draw.blood` (first move the question and queue functions of `state.blood` to `packages/tui/queue.blood`)
- Test: `packages/ext/parallel_tests.blood` [NEW], `packages/agent/parallel_tests.blood` [NEW], `packages/tui/tools_tests.blood` [NEW]

**Interfaces:**
- Produces (`sanguine.core`):
  - `ToolSpec.parallel_safe: bool = false`
  - `ToolRunner` (like `ArtifactStore`, it is `shareable` already) with added `fn is_parallel_safe(name: str) -> bool;`
- Produces (`sanguine.tools`):
  - `default_specs()` sets `parallel_safe: true` on `"read"`, `"grep"`, `"find"`, `"read_artifact"`; `false` on `"write"`, `"edit"`, `"bash"`.
  - `pub fn is_parallel_safe_tool(name: str) -> bool`
- Produces (`sanguine.ext`):
  - `ExtensionManifest.parallel_safe_tools: Vec<str> = []` (parsed from `extension.toml`; a tool is `parallel_safe` iff listed in `parallel_safe_tools` AND `!mutating`).
  - `parse_mcp_tools_page` reads `annotations.readOnlyHint == true` (and `annotations.destructiveHint != true`) -> sets `parallel_safe: true` and nothing else. MCP tools stay mutating for manual mode, because the hint is the server's own claim and the MCP specification calls it untrusted.
  - `McpManager.is_parallel_safe_tool(name) -> bool`.
  - Lock-split execution API (strict lock hierarchy: outer `McpManager`/`ExtensionHost` mutex is NEVER held during blocking RPC; `HostOutbox` wrapped in its own short-lived `Shared<Mutex<HostOutbox>>`; never acquire outer lock while holding a per-child lock):
    - `pub fn McpManager.prepare_tool_call(m: McpManager, qualified_tool: str) -> std.Result<PreparedMcpCall, str>`
    - `pub fn execute_prepared_mcp_call(move plan: PreparedMcpCall, session_id: str, args_json: str, cancel: std.tasks.CancelToken) -> sanguine.core.ToolOutput needs { ... }` (stdio locks ONLY that server's `Shared<Mutex<LiveMcpConn>>`; Streamable HTTP acquires per-server session-id lock only to snapshot/store `Mcp-Session-Id` and performs `sanguine.curl.post_json_response_cancellable` lock-free!)
    - `pub fn ExtensionHost.is_parallel_safe_tool(h: ExtensionHost, qualified_name: str) -> bool`
    - `pub fn ExtensionHost.prepare_tool_call(h: ExtensionHost, qualified_name: str) -> std.Result<PreparedExtCall, str>`
    - `pub fn execute_prepared_ext_call(move plan: PreparedExtCall, args_json: str, cancel: std.tasks.CancelToken) -> sanguine.core.ToolOutput needs { ... }` (locks ONLY that extension's `Shared<Mutex<LiveExtConn>>`, pushing UI/signal callbacks via the short-lived `Shared<Mutex<HostOutbox>>`).
- Produces (`sanguine.agent`):
  - `pub const MAX_PARALLEL_TOOL_CALLS: u64 = 16`
  - Batch scheduler in `engine.blood` / `tool_calls.blood` grouping consecutive parallel-safe calls (post-`unwrap_dispatch`) into concurrent waves of up to 16 workers while treating non-parallel-safe calls as barriers and preserving exact request order. In manual mode a call that needs approval is a barrier too, even when it is parallel-safe.

- [ ] **Step 1: Write failing tests for parallel concurrency cap, barrier ordering, mid-wave cancellation, and lock-split MCP/extension concurrency**
  - `packages/agent/parallel_tests.blood`:
    - `"parallel-safe batch runs up to 16 calls concurrently preserves request order and honors barriers"` — pins **Review Focus #2**: stub `ToolRunner` tracks `in_flight` and `max_in_flight` atomics with a rendezvous barrier/sleep for 20 consecutive parallel-safe calls followed by 1 mutating call and 2 more parallel-safe calls; asserts `max_in_flight > 1 && max_in_flight <= 16`, mutating call starts strictly after all 20 prior calls finish, and all 23 `ToolResult`s appear in exact `[id_0 .. id_22]` order.
    - `"parallel-safe wave cancelled mid-flight records results for every call in request order"` — pins **Review Focus #2**: 4 parallel calls + 1 trailing barrier; cancel fires while wave is running; asserts all 5 `ToolUse` IDs have matching `ToolResult`s in order and turn returns `.Cancelled`.
    - `"a readOnlyHint tool still asks for approval in manual mode"` — pins **Review Focus #2**: three calls to an MCP tool with `readOnlyHint: true` in manual mode; asserts `ApprovalGate.check` runs for each, one after another.
  - `packages/ext/parallel_tests.blood`:
    - `"parse_mcp_tools_page marks readOnlyHint tools parallel_safe and leaves mutating alone"`
    - `"two enabled MCP servers execute parallel-safe calls concurrently without blocking each other"` — pins **Review Focus #2**: two stdio or loopback HTTP MCP servers where server A blocks until server B's request arrives (or two overlapping HTTP calls on one server); asserts both finish without deadlocking/timing out.
    - `"extension manifest parallel_safe_tools marks read-only tools parallel_safe and runs two extensions concurrently"` — pins **Review Focus #2**: two extensions where ext A and ext B overlap via lock-split `prepare_tool_call` + `execute_prepared_ext_call`; asserts concurrent completion and verifies `mutating: true` overrides `parallel_safe_tools` to `false`.
  - `packages/tui/tools_tests.blood`:
    - `"AppState tracks overlapping parallel tool calls cleanly until all finish"` — emits 3 `ToolCallStart`s before their `ToolCallEnd`s; asserts `active_tools` tracks all 3 and clears cleanly to empty when all 3 end.

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/core/ packages/tools/ packages/ext/ packages/agent/ packages/tui/`
  - Expected: FAIL (`parallel_safe`, `is_parallel_safe`, `prepare_tool_call` undefined).

- [ ] **Step 3: Upgrade `ToolSpec`, `ToolRunner`, `sanguine.tools`, `McpManager`, `ExtensionHost`, and `CompositeTools`**
  - Add `parallel_safe: bool = false` on `ToolSpec` and `is_parallel_safe` on `ToolRunner` (update all test stub `ToolRunner` layers across `agent`/`cli`/`tui`).
  - Refactor `McpManager` (`LiveMcpServer` -> metadata + `conn: Shared<Mutex<LiveMcpConn>>`) and `ExtensionHost` (`LiveExtension` -> metadata + `conn: Shared<Mutex<LiveExtConn>>`, `outbox: Shared<Mutex<HostOutbox>>`). Keep existing `call_tool` methods delegating to `prepare_tool_call` + `execute_prepared_*_call`; update `CompositeTools.execute` to run `prepare_*` inside `with_mutex` and `execute_prepared_*` OUTSIDE `with_mutex`, and delegate `CompositeTools.is_parallel_safe` to `mcp` and `ext`. `CompositeTools.is_mutating` stays `true` for every `mcp__` tool.
  - Use `Shared.release_mutex_with` on `LiveMcpConn` / `LiveExtConn` so `/reload` or `shutdown` never closes a child process while an in-flight call holds a shared handle.

- [ ] **Step 4: Implement bounded 16-wide parallel wave scheduler in `packages/agent/tool_calls.blood` & `engine.blood` + TUI parallel tool display**
  - In `engine.blood`: unwrap all `step_res.tool_requests` via `unwrap_dispatch` BEFORE partitioning (so late-enabled `readOnlyHint` MCP tools or `parallel_safe` extension tools invoked through `call_tool` also join parallel waves!), then walk index `i`:
    - If `!ToolRunner.is_parallel_safe(req.name)`, or `req.problem is .Some(_)`, or the call needs approval in manual mode: run single barrier call via existing sequential `run_tool_call`.
    - Otherwise collect consecutive parallel-safe calls `wave = [i..j)`:
      1. On main task: sync `live_mode`, run `HookBus.fire(.ToolCall, ...)` sequentially for each item (handling `RewriteArgs` and `Deny`), emit `ToolCallStart` for every item, and collect runnable `(wave_idx, req)` items.
      2. Inside `scope { ... }`: spawn `worker_count = min(MAX_PARALLEL_TOOL_CALLS, runnable.len())` `fork` tasks pulling `(wave_idx, req)` from a bounded work channel, calling `ToolRunner.execute(...)`, and sending `(wave_idx, ToolOutput)` into a result channel.
      3. On main task: as each `(wave_idx, ToolOutput)` arrives, run `finish_tool_output` (Task 3) and `drain_hook_signals`, and emit `ToolOutputDelta` + `ToolCallEnd`, so a fast `read` doesn't show as running until the slowest call ends. After the wave, push the `.ToolResult`s in request order.
  - In `packages/tui/state.blood` & `draw.blood`: track `active_tools: Vec<(str, str)>` (`(id, name)`) alongside `active_tool` so parallel calls show `[running 3 tools: read, grep, find]` and remove by `id` on `ToolCallEnd`.

- [ ] **Step 5: Run tests to verify GREEN and commit**
  - Run: `blood test`
  - Expected: PASS across the entire workspace.
  - Commit: `git commit -m "feat(agent,ext,tools): execute up to 16 parallel-safe tools concurrently with split host locks"`

---

### Release Gate 3a (`v0.3.0-m3a`)

- [ ] **Step 1: Docs.** Update `docs/extension-protocol.md` (`replace_output`, full `tool_result` payload, `parallel_safe_tools`), `docs/architecture.md`, `skills/sanguine/SKILL.md`, `README.md`, and `CHANGELOG.md`, then run `python3 scripts/bundle_docs.py`.
- [ ] **Step 2: Checks.** `blood check`, `blood lint` (0 findings), `blood test`, thread sanitizer on the new `parallel_tests` files, `blood build sanguine.cli.main -o ./target/sanguine`, and a headless smoke test with that binary.
- [ ] **Step 3: Reviews.** Both reviewers read `ea4ab36..HEAD` against the spec and Review Focus 1-3, independently and read-only. Fix every finding test-first and run Step 2 again.
- [ ] **Step 4: Release.** Fast-forward `main`, tag `v0.3.0-m3a`, and push `main` and the tag. Start the `m3b` branch from there.

---

## Phase 3b — Smart Compaction, Native Decision Model, Checkpoints & Clipboard Paste (Release `v0.4.0-m3b`)

### Task 5: `packages/compaction` Package & Tier 0 Lossless Observation + Stale-Image Masking

**Files:**
- Modify: `packages/core/session.blood` (add `EntryKind.ObservationMask`)
- Modify: `packages/llm/transport.blood` (move pure `build_stream_request` here from `packages/agent/model_step.blood` so `agent` and `compaction` share one encoder)
- Modify: `packages/agent/model_step.blood` (call `sanguine.llm.build_stream_request`)
- Create: `packages/compaction/package.blood`
- Create: `packages/compaction/schema.blood`
- Create: `packages/compaction/tier0.blood`
- Create: `packages/compaction/compaction_tests.blood`

**Interfaces:**
- Produces (`sanguine.core`):
  - `pub struct MaskedPart { pub entry_id: str, pub block: u64, pub part: u64, pub replacement: ContentBlock }` (points at one content block inside a tool result; `replacement` is the short `.ArtifactRef` or text)
  - `EntryKind.ObservationMask { masks: Vec<MaskedPart>, edited_from_id: str, tokens_freed: u64 }` (references only, so the session file doesn't get a second copy of the conversation at every pass)
- Produces (`sanguine.llm`):
  - `pub fn build_stream_request(spec: ModelSpec, thinking: ThinkingLevel, api_key: str, req: ChatRequest, remaining_ctx: u64, images: Map<str, Vec<u8>>) -> StreamRequest`
- Produces (`sanguine.compaction`):
  - `pub const TIER0_KEEP_PCT: u64 = 20` (the newest messages that together fill this much of `n_ctx` are left alone, and always the newest tool message. Counted in tokens, because one autonomous turn can fill the whole window)
  - `pub const TIER0_MIN_GAIN_PCT: u64 = 10` (a pass that would free less than this much of `n_ctx` isn't worth the lost cache and reasoning)
  - `pub const TIER0_MASK_TEXT_BYTES: u64 = 2_048`
  - `pub const TIER0_PREVIEW_BYTES: u64 = 256`
  - `pub enum Tier0Outcome { NoOp, Masked { masks: Vec<sanguine.core.MaskedPart>, edited_from_id: str, tokens_freed: u64 } }`
  - `pub fn apply_masks(move branch: Vec<sanguine.core.SessionEntry>) -> Vec<sanguine.core.SessionEntry>` (the same entries with every `ObservationMask` on the branch applied, and without reasoning between each mask's `edited_from_id` and the mask itself)
  - `pub fn strip_reasoning_blocks(msg: sanguine.core.Message) -> sanguine.core.Message` (drops `.Thinking`, `.RedactedThinking`, `.ProviderItem`)
  - `pub fn run_tier0_mask(session_id: str, branch: [sanguine.core.SessionEntry], n_ctx: u64) -> Tier0Outcome needs { sanguine.core.ArtifactStore }`

- [ ] **Step 1: Write failing tests for Tier 0 single-pass masking, diff preservation, user-image preservation, and signed-thinking stripping**
  - `packages/compaction/compaction_tests.blood`:
    - `"tier0 masks bulky older tool text and stale tool images while preserving recent output and edit diffs"` — builds a 4-turn branch with a 10 KB `read` output, an `edit` unified diff preview (`--- a/x\n+++ b/x\n@@ ...`), and a tool-returned CUA `.Image` in turns 1–2 plus active tool output & image in turns 3–4, with an `n_ctx` whose newest 20% covers turns 3–4; asserts:
      - turns 1–2 bulky text is spilled to `ArtifactStore` and replaced by `.ArtifactRef` (`preview <= 256 B`),
      - turns 1–2 `edit` diff text stays intact,
      - turns 1–2 stale tool `.Image` becomes `.Text { text: "[image 1280x800 image/png -> artifact:...; call read_artifact to re-inspect]" }`,
      - turns 3–4 outputs and images stay untouched.
    - `"tier0 preserves user-attached images and strips signed reasoning from earliest edited message onward"` — pins **Review Focus #4**: places a user `.Image` in turn 1, signed `.Thinking` + `.ProviderItem` in turns 1, 2, 3, and a bulky tool result in turn 2; asserts turn 1's user `.Image` AND turn 1's reasoning survive intact, while turns 2 and 3 have all `Thinking`/`RedactedThinking`/`ProviderItem` stripped.
    - `"tier0 masks inside one long turn"` — pins **Review Focus #4**: one user prompt followed by 40 tool steps of 10 KB each; asserts that the older steps are masked and the newest 20% of the window is not.
    - `"tier0 returns NoOp when a pass would free less than the minimum gain"` — covers a branch with nothing eligible and one with a single 3 KB output.
    - `"a mask entry holds references and survives a JSONL round trip"` — asserts that a 100 KB output adds less than 2 KB to the session file when it is masked.

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/compaction/`
  - Expected: FAIL (`packages/compaction` missing).

- [ ] **Step 3: Create `packages/compaction/package.blood`, `schema.blood`, and `tier0.blood`, plus `EntryKind.ObservationMask` and shared `sanguine.llm.build_stream_request`**
  - `packages/compaction/package.blood`: `deps: [Dep { name: "sanguine.core" }, Dep { name: "sanguine.llm" }]`, `caps: [.Clock, .Scheduler]`, `test_caps: [.Fs, .Clock, .Scheduler, .Random]` (`.Random` for the retry test in Task 6).
  - In `run_tier0_mask`: start after `compacted_up_to_id` of the latest `CompactionCheckpoint` (or at the branch start) and skip parts that an earlier `ObservationMask` covers; walk back from the newest message until `TIER0_KEEP_PCT` of `n_ctx` is protected; scan all earlier `.Tool` messages in one pass for bulky text (`> TIER0_MASK_TEXT_BYTES`, skipping diff previews) and stale tool `.Image` blocks. If the parts found free less than `TIER0_MIN_GAIN_PCT` of `n_ctx`, return `.NoOp` without storing anything. Otherwise store the texts in `ArtifactStore` and return `.Masked`. Images are in the store already.
  - Tier 0 writes no `PromptPrefix`. Reasoning from before the first edited message stays valid only under the exact prefix it was produced with, and that prefix may be older than the current skills, tools, or mode.
  - Ensure `SessionTree` JSONL round-trip tests in `packages/core/core_tests.blood` cover `EntryKind.ObservationMask`.

- [ ] **Step 4: Run tests to verify GREEN and commit**
  - Run: `blood test packages/core/ packages/llm/ packages/compaction/ packages/agent/`
  - Expected: PASS.
  - Commit: `git commit -m "feat(compaction): add packages/compaction and Tier 0 observation and image masking"`

---

### Task 6: Tier 1 `pre_compact` Hooks, Native `decision` Model Extraction & Survival Invariants

**Files:**
- Modify: `packages/core/events.blood` (add `HookDecision.CompactHints { pinned_items: Vec<str>, guidance: str }`)
- Modify: `packages/ext/host.blood` (parse `pre_compact` hook `action == "continue"` / `"pin"` / `"hints"` carrying `pinned_items` and `guidance`, merging across multiple hooks, and `action == "deny"` to veto)
- Modify: `packages/compaction/schema.blood`
- Modify: `packages/llm/config.blood` (`decision_model` defaults to empty, which means the session's own model. Today's default, `anthropic/claude-haiku-5-5:off`, makes compaction fail without an Anthropic key and sends the transcript of a Codex or local session to Anthropic with one)
- Create: `packages/compaction/tier1.blood`
- Test: `packages/compaction/tier1_tests.blood` [NEW], `packages/ext/tool_result_tests.blood`

**Interfaces:**
- Produces (`sanguine.core`):
  - `HookDecision.CompactHints { pinned_items: Vec<str>, guidance: str }`
- Produces (`sanguine.compaction`):
  - `@derive(Eq, Show, std.Json) pub struct CompactionExtraction { pub cut_after_entry_id: str, pub goal: str, pub active_decisions: Vec<str> = [], pub touched_files: Vec<str> = [], pub verified_facts: Vec<str> = [], pub open_tasks: Vec<str> = [], pub failing_checks: Vec<str> = [], pub artifact_refs: Vec<str> = [], pub narrative_summary: str = "" }`
  - `@derive(Eq, Show, std.Json) pub struct CompactionState { pub extraction: CompactionExtraction, pub preserved_user_prompts: Vec<str> = [], pub preserved_attachments: Vec<sanguine.core.ContentBlock> = [], pub loaded_skills: Vec<str> = [], pub pinned_items: Vec<str> = [], pub tokens_before: u64 = 0, pub tokens_after: u64 = 0 }`
  - `pub struct DecisionModelTarget { pub spec: sanguine.llm.ModelSpec, pub thinking: sanguine.llm.ThinkingLevel, pub api_key: str }`
  - `pub fn allocate_user_prompt_budget(prompts: [str], total_budget_bytes: u64) -> Vec<str>` (water-filling proportional allocator: short prompts kept verbatim, long prompts share remaining budget equally with explicit `...[truncated]` marker so one pasted log never crowds out earlier prompts)
  - `pub fn collect_survival_bundle(branch: [sanguine.core.SessionEntry], cut_after_entry_id: str, n_ctx: u64) -> (Vec<str>, Vec<sanguine.core.ContentBlock>, Vec<str>)` (carries forward prior `CompactionCheckpoint` preserved prompts/attachments/loaded skills PLUS new ones up to `cut_after_entry_id`!)
  - `pub struct CutCandidate { pub entry_id: str, pub label: str }` and `pub fn cut_candidates(branch: [sanguine.core.SessionEntry]) -> Vec<CutCandidate>` (the entries after which no tool call is open, each with the start of its text. Messages carry no entry IDs, so without this list the model has nothing to answer with)
  - `pub fn snap_valid_cut_point(branch: [sanguine.core.SessionEntry], candidate_id: str, n_ctx: u64) -> Option<str>` (ensures `cut_after_entry_id` exists in `branch` and NEVER lands between a `ToolUse` and its matching `ToolResult`. An unknown ID becomes the last candidate before the newest `TIER0_KEEP_PCT` of the window. `.None` means there is no clean cut, and Tier 1 returns `.Failed`)
  - `pub enum Tier1Outcome { Vetoed { reason: str }, Cancelled, Failed { message: str }, Extracted { cut_after_entry_id: str, state: CompactionState } }`
  - `pub fn run_tier1_extract(session_id: str, trigger: str, branch: [sanguine.core.SessionEntry], request: sanguine.llm.ChatRequest, session: DecisionModelTarget, decision: Option<DecisionModelTarget>, total_tokens: u64, instructions: str, cancel: std.tasks.CancelToken) -> Tier1Outcome needs { sanguine.llm.LlmTransport, sanguine.core.ArtifactStore, sanguine.core.HookBus, std.sys.Random, std.sys.Clock, std.tasks.Tasks }` (`request` is what `build_request` made for the session's next step, so that the extraction sends the same bytes; `session` holds the session's model, thinking level, and key; `decision: .None` means the session's model)

- [ ] **Step 1: Write failing tests for proportional prompt survival, multi-compaction carryover, mid-tool cut snapping, same-model prefix cache reuse, `pre_compact` veto/pins, and no `max_tokens` cap**
  - `packages/compaction/tier1_tests.blood`:
    - `"allocate_user_prompt_budget keeps all earlier prompts when one prompt is a 50 KB pasted log"` — pins **Review Focus #4**: passes 4 prompts (`"fix auth"`, `"check tests"`, 50 KB log, `"now ship"`) with 4096 B budget; asserts prompts 1, 2, and 4 survive 100% verbatim and prompt 3 is truncated within budget.
    - `"collect_survival_bundle carries forward user prompts attachments and loaded skills across two consecutive compactions"` — pins **Review Focus #4**: constructs a branch with an existing `CompactionCheckpoint` (holding prompt 1, user PNG attachment 1, skill `"blood"`) followed by prompt 2, user JPEG attachment 2, and `ContextUpdate` `skill:sanguine`; asserts all 2 prompts, 2 image attachments, and both skill names survive!
    - `"snap_valid_cut_point never splits a ToolUse from its matching ToolResult"` — pins **Review Focus #4**: passes the `Assistant` `ToolUse` entry ID as `candidate_id`; asserts it snaps back to the preceding clean turn boundary rather than leaving an orphaned `ToolResult`.
    - `"the extraction request lists the cut points the model may choose"` — asserts that every ID from `cut_candidates` is in the last user message, that a valid answer is used as given, and that an unknown ID falls back to a clean cut.
    - `"tier1 retries an overloaded provider"` — `Stub` answers 529, then a valid extraction; asserts two requests and `.Extracted`.
    - `"without decision_model the session's model is used"` — a session on a local model with an Anthropic key in the environment; asserts that no request goes to another provider.
    - `"tier1 reuses exact session PromptPrefix and tools when decision model matches session model"` — uses `LlmTransport.Stub` with `decision: .None`, and again with `decision.spec == session.spec`; asserts the HTTP request body has the exact frozen `system` + `tools` prefix and appends the no-tools JSON extraction prompt, with NO artificial `max_tokens` field on OpenAI Chat/Responses.
    - `"tier1 uses lean standalone prompt without tools when decision model differs from session model"` — uses a distinct `decision.spec`; asserts `tools` is omitted/empty and `CompactionExtraction` JSON decodes cleanly (including fenced ```` ```json ```` stripping).
    - `"tier1 honors pre_compact hook veto and injects pinned_items into CompactionState"` — verifies `.Deny` returns `.Vetoed` without calling `LlmTransport`, and `.CompactHints` carries `pinned_items` into `CompactionState.pinned_items`.
  - `packages/ext/tool_result_tests.blood`:
    - `"pre_compact hook merges pinned_items and guidance across extensions and supports deny veto"`

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/compaction/ packages/ext/`
  - Expected: FAIL (`tier1.blood` / `CompactHints` missing).

- [ ] **Step 3: Implement `HookDecision.CompactHints` in `core` and `ext`, and implement `packages/compaction/tier1.blood`**
  - `packages/ext/host.blood`: send `.PreCompact` through `ask_hooks`; accumulate `pinned_items: Vec<str>` and `guidance` across all subscribed extensions (if any returns `action == "deny"`, return `.Deny`; if any fails with `fail_closed`, return `.Deny`). Return `.CompactHints` if any items/guidance were collected, else `.Continue`.
  - `packages/compaction/tier1.blood`:
    - Fire `HookBus.fire(.PreCompact, ...)` first; stop immediately on `.Deny`.
    - Build `ChatRequest`:
      - If `decision` is `.None` or names the session's model: send `request` unchanged with the session's thinking level (another level misses the message cache), appending a single user message instructing *"Do not call any tools. Respond with a single JSON object matching CompactionExtraction..."* plus the `cut_candidates` list, user `instructions`, hook `guidance`, and `pinned_items`.
      - Otherwise, or when the request above doesn't fit the window: build a concise compaction-only `system` prompt + serialized transcript labeled with entry IDs and `tools: []`. In the second case tool outputs are cut to `TIER0_PREVIEW_BYTES`.
    - Stream via `sanguine.llm.build_stream_request` + `sanguine.llm.stream_with_retry` + provider SSE decoder (respecting `cancel`), strip optional Markdown code fences from the model's text, parse `@derive(std.Json)` `CompactionExtraction` (with one clean fallback error if malformed JSON), validate/snap `cut_after_entry_id`, run `collect_survival_bundle`, and return `.Extracted`.

- [ ] **Step 4: Run tests to verify GREEN and commit**
  - Run: `blood test packages/core/ packages/ext/ packages/compaction/`
  - Expected: PASS.
  - Commit: `git commit -m "feat(compaction,ext): add Tier 1 pre_compact hooks, decision model extractor, and survival invariants"`

---

### Task 7: Tier 2 Reversible Tree Compaction, `recall_session`, Auto-Triggers, `/compact` & Updated `/context` HUD

**Files:**
- Create: `packages/compaction/recall.blood`
- Create: `packages/compaction/pipeline.blood`
- Modify: `packages/agent/context.blood`, `packages/agent/prompt.blood`, `packages/agent/session.blood`, `packages/agent/tool_calls.blood`, `packages/agent/engine.blood`
- Create: `packages/agent/compact.blood` (triggers and brake, so that `engine.blood` only calls it)
- Modify: `packages/tui/state.blood`, `packages/tui/overlays.blood`, `packages/tui/events.blood`, `packages/tui/worker.blood`, `packages/tui/app.blood`
- Modify: `packages/cli/run.blood` (wire `DecisionModelTarget` resolved fail-closed from `cfg.decision_model`, if set, + `cfg.compaction`)
- Test: `packages/compaction/recall_tests.blood` [NEW], `packages/agent/compact_tests.blood` [NEW], `packages/tui/compact_tests.blood` [NEW]

**Interfaces:**
- Produces (`sanguine.compaction`):
  - `pub fn recall_branch(branch: [sanguine.core.SessionEntry], query: Option<str>, around_id: Option<str>, limit: u64) -> str` (pure, `caps: []`: case-insensitive substring search over `.Message`/`.CompactionCheckpoint` entries on `branch` OR verbatim expansion of entries centered around `around_id`, capped cleanly at `32 KiB` and never replaying raw base64/thinking blobs)
  - `pub fn format_compaction_briefing(state: CompactionState) -> sanguine.core.Message` (renders structured working state, pinned items, preserved user prompts, loaded skills + explicit `load_skill` reload instruction, `compacted_up_to_id` + hint to use `recall_session` to search/expand earlier turns, narrative summary, and attaches `preserved_attachments` blocks verbatim on the message!)
  - `pub enum CompactionRunOutcome { NotNeeded, Vetoed { reason: str }, Cancelled, Failed { message: str }, Tier0Applied { tokens_freed: u64, items_masked: u64 }, Tier2Applied { compacted_up_to_id: str, summary: str, state_json: str, tokens_before: u64, tokens_after: u64 } }`
  - `pub fn run_auto_compaction(...)` (takes a closure over `build_request`, which lives in `sanguine.agent`, and calls it again after Tier 0, so that Tier 1 sends the session's current bytes; checks `tier0_pct` default 55% -> Tier 0; re-checks `tier1_pct` default 75% -> Tier 1 + Tier 2)
  - `pub fn run_manual_compaction(...)` (always runs Tier 1 + Tier 2 with optional user `instructions`)
- Produces (`sanguine.agent`):
  - `AgentSession.compaction: sanguine.llm.CompactionConfig`
  - `AgentSession.decision_model: Option<sanguine.compaction.DecisionModelTarget>`
  - `AgentSession.last_compaction_note: str`
  - `AgentSession.compact_again_at: u64` (the brake: automatic compaction waits until the context holds this many tokens)
  - `recall_spec()`: `recall_session` (`{ query?, around_id?, limit? }`, `mutating: false`). `freeze_prefix` adds it when the branch has a `CompactionCheckpoint`. A new prefix is written at that point anyway, so the tool costs nothing before there is something to recall. The scheduler treats it as parallel-safe itself, because `ToolRunner` doesn't know the tool.
  - `build_request(branch, n_ctx)` handles both `EntryKind.ObservationMask` and `EntryKind.CompactionCheckpoint` (emitting `format_compaction_briefing` + uncompacted tail entries strictly after `compacted_up_to_id` + entries after the checkpoint, stripping reasoning before the fresh `PromptPrefix`!).
  - `tool_calls.blood` intercepts `"recall_session"` using an immutable `active_branch()` snapshot (inside both barrier and 16-wide parallel waves, still wrapped by `ToolCall` and `ToolResult` hooks!).
  - `pub fn compact_session_now(mut sess: AgentSession, instructions: str, out_events: std.sync.Sink<sanguine.core.AgentEvent>, cancel: std.tasks.CancelToken) -> TurnOutcome needs { ... }`
- Produces (`sanguine.tui`):
  - `/compact [instructions]` slash command (`EventOutcome.Compact { instructions }`, `WorkerCmd.Compact { instructions }`)
  - `/context` HUD displays `Tier 0: <pct>%`, `Tier 1: <pct>%`, `Decision: <model>`, and last compaction stats.

- [ ] **Step 1: Write failing tests for `recall_branch`, `build_request` after Tier 0 / Tier 2 checkpoints, `/tree` pre-compaction branching, auto-triggers, `post_compact` hook, and `/compact` TUI flow**
  - `packages/compaction/recall_tests.blood`:
    - `"recall_branch searches pre-compaction turns by keyword and expands entries around an entry id"` — pins **Review Focus #4**: searches a compacted branch for a keyword that only appeared before `compacted_up_to_id`, then expands `around_id` to retrieve exact pre-compaction message text + entry IDs while omitting encrypted thinking blobs.
  - `packages/agent/compact_tests.blood`:
    - `"build_request applies masks and keeps the prefix"` — pins **Review Focus #4**: a skill is loaded after turn 1, then Tier 0 masks an output of turn 2; asserts the same `system` and `tools` bytes as before, turn 1's reasoning present, and none from turn 2 on until the mask.
    - `"build_request starts from latest CompactionCheckpoint keeping uncompacted tail and stripping pre-prefix reasoning"` — pins **Review Focus #4**: verifies raw entries at/before `compacted_up_to_id` are omitted, briefing carries preserved user prompts + image attachments + loaded skill names (`"Call load_skill again"`) + `recall_session` hint, uncompacted tail after `compacted_up_to_id` is included without stale reasoning, and post-checkpoint assistant turns keep fresh signed thinking.
    - `"branching via select_branch to a node before CompactionCheckpoint restores raw pre-compaction history"` — pins **Review Focus #4**: proves compaction is 100% reversible on the `.jsonl` tree!
    - `"recall_session tool runs in parallel waves against compacted branch history and respects tool_result hooks"` — pins **Review Focus #4**: verifies the model calling `recall_session` retrieves pre-compaction turns and `tool_result` `ReplaceOutput` / `fail_closed` hooks still govern what the model sees.
    - `"engine auto-triggers Tier 0 at tier0_pct and Tier 1/2 at tier1_pct and fires post_compact with token delta"` — uses small `n_ctx` (`4000`), verifies Tier 0 masks first, Tier 1/2 triggers when still `>= 75%`, fresh `PromptPrefix` is appended, and `HookBus` receives `.PostCompact` with `tokens_before > tokens_after`.
    - `"a compaction that fails, is vetoed, or frees too little is not repeated at every step"` — pins **Review Focus #4**: 10 tool steps above `tier1_pct` with a `decision` stub that always answers malformed JSON; asserts one extraction request until the context has grown by 10% of `n_ctx`, and that `/compact` still runs at once.
    - `"inside a tool loop nothing is dropped below tier1_pct"` — the context passes `tier0_pct` between two tool steps; asserts that the turn's reasoning is still sent and that Tier 0 runs before the next prompt.
    - `"a request the provider calls too long is compacted and sent once more"` — `Stub` answers with a context overflow, then an extraction, then a reply; asserts `.Completed`. A second overflow in the same step ends the turn with the provider's message.
    - `"recall_session is offered only after a compaction"` — asserts that the tool list lacks it before the first `CompactionCheckpoint`, has it afterwards, and lacks it again on a branch from before the checkpoint.
  - `packages/tui/compact_tests.blood`:
    - `"slash /compact dispatches Compact outcome and /context HUD renders Tier 0 and Tier 1 thresholds"`

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/compaction/ packages/agent/ packages/tui/`
  - Expected: FAIL.

- [ ] **Step 3: Implement `packages/compaction/recall.blood`, `pipeline.blood`, and update `packages/agent/{context,prompt,session,tool_calls,engine}.blood`**
  - Update `build_request` in `packages/agent/prompt.blood`:
    - Find the latest `CompactionCheckpoint` index (`ckpt_idx`) and latest `PromptPrefix` index (`prefix_at`) on `branch`.
    - Run `apply_masks` over the branch first: replace the parts each `ObservationMask` names, and drop reasoning between its `edited_from_id` and the mask. Masks from before the checkpoint count too, since the uncompacted tail may hold parts they cover. The prefix stays the one that is there.
    - If there is a `CompactionCheckpoint { compacted_up_to_id, state_json, .. }`: decode `CompactionState` -> seed `msgs` with `[format_compaction_briefing(state)]` + append uncompacted tail entries strictly between `compacted_up_to_id` and `ckpt_idx` (with `sendable(msg, false)`, which drops reasoning) + append entries at index `> ckpt_idx` (with `sendable(msg, false)` for `i < prefix_at`).
    - Update `known_digests(branch)` in `packages/agent/context.blood` to scan `ContextUpdate` entries ONLY strictly after the latest `CompactionCheckpoint` (or after `compacted_up_to_id` for the uncompacted tail, resetting pre-compaction `"skill:<name>"` digests and `in_messages` flags baked into the fresh `PromptPrefix`), so post-compaction `load_skill` / `add_loaded_skill` and subsequent `sync_context` diffs never mistake compacted history for live context!
  - In `packages/agent/tool_calls.blood`: handle `"recall_session"` by parsing `{ query?, around_id?, limit? }` and calling `sanguine.compaction.recall_branch(branch_snapshot.view_of(), query, around_id, limit)` (capturing `branch_snapshot = sess.active_branch()` once before a parallel wave so `recall_session` executes safely alongside `read`/`grep`/`read_artifact`!).
  - In `packages/agent/compact.blood`, called from `engine.blood` before `run_model_step`:
    - Before a new prompt: Tier 0 from `tier0_pct`, then Tier 1/2 if the context is still at `tier1_pct`.
    - Between the steps of a tool loop: nothing below `tier1_pct`, then the same order. Dropping reasoning there takes away what the model was working from, and Anthropic asks for all of the running turn's thinking with the tool results.
    - Tier 1/2 refreshes `PromptPrefix` via `freeze_prefix`. Both persist the tree, fire `.PostCompact` with `{tokens_before, tokens_after, compacted_up_to_id}`, rebuild `chat_req` + `budget`, and emit `StatusNotice` + `BudgetUpdate` + `TreeUpdate`.
    - After a failure, a veto, or a result still above the threshold, set `compact_again_at` to the current tokens plus 10% of `n_ctx`, and say in the status line why the context is still full. `/compact` ignores the brake. A Tier 0 `.NoOp` doesn't set it: it cost nothing, and it must not hold Tier 1 back.
    - The budget is an estimate (bytes / 4). When the provider answers `is_context_overflow`, compact once regardless of the brake and send the step once more. If that overflows too, end the turn with the provider's message.
  - In `packages/cli/run.blood` & `packages/tui/worker.blood`: if `cfg.decision_model` is set, resolve it fail-closed against `ModelRegistry` (if credentials are missing for `decision_model` at startup, warn clearly and fail closed on Tier 1/manual `/compact` rather than silently downgrading; refresh OAuth for `decision_model` before compaction if `auth_mode == .OAuth`).

- [ ] **Step 4: Wire `/compact` and `/context` HUD in `packages/tui/`**
  - `WorkerCmd.Compact` runs inside `run_job`, so `Esc` ends it and leaves the session as it was.
  - Add `/compact [instructions]` to `handle_slash_command`, `EventOutcome.Compact`, `WorkerCmd.Compact`, and `overlays.blood` `ContextHud` (`Tier 0 / Tier 1` lines + last compaction summary).

- [ ] **Step 5: Run tests to verify GREEN and commit**
  - Run: `blood test`
  - Expected: PASS across all packages.
  - Commit: `git commit -m "feat(compaction,agent,tui): wire Tier 2 reversible tree compaction, recall_session, auto-triggers, and /compact"`

---

### Task 8: Shadow-Git Checkpoints, Non-Git Backup Blobs & Turn-Start Auto-Snapshotting

**Files:**
- Create: `packages/core/checkpoints.blood`
- Modify: `packages/core/session.blood` (`EntryKind.Checkpoint { oid: str, before_id: str, note: str }`; nothing has written this entry yet)
- Modify: `packages/tools/package.blood` (add `Dep { name: "git", source: .Blood }`)
- Create: `packages/tools/checkpoint.blood`
- Create: `packages/tools/checkpoint_tests.blood`
- Modify: `packages/agent/engine.blood`, `packages/agent/tool_calls.blood`
- Create: `packages/agent/checkpoint_tests.blood`
- Modify: `packages/tui/turn.blood`, `packages/tui/worker.blood`, `packages/tui/app.blood` (propagate `sanguine.core.CheckpointStore` in `needs`)
- Modify: `packages/cli/run.blood`, `packages/cli/print_run.blood` (provide `LiveCheckpoints` interactively and `CheckpointStore.Noop` in `-p` or tests)

**Interfaces:**
- Produces (`sanguine.core`):
  - `@derive(Copy, Eq, Show) pub enum RewindScope { ConversationOnly, FilesOnly, Both }`
  - `@derive(Eq, Show) pub struct CheckpointError { pub message: str }`
  - `pub service CheckpointStore`:
    - `fn snapshot_before_mutation(session_id: str, cwd: str, tool_name: str, args_json: str, note: str) -> Option<str> fails { CheckpointError };`
    - `fn diff_preview(cwd: str, oid: str) -> str fails { CheckpointError };`
    - `fn restore_with_rollback(cwd: str, oid: str) -> str fails { CheckpointError };` (returns `safety_oid` of pre-rewind snapshot so caller can also roll back files if subsequent session persistence fails!)
    - `fn rollback_to_safety(cwd: str, safety_oid: str) fails { CheckpointError };`
  - `pub layer CheckpointStore.Noop: CheckpointStore`
- Produces (`sanguine.tools`):
  - `pub layer LiveCheckpoints(checkpoints_root: str): sanguine.core.CheckpointStore needs { std.sys.Fs, std.sys.Process, std.sys.Clock }`

- [ ] **Step 1: Write failing tests for shadow-git snapshots, nested-repo skipping, native `pkg/git`+`pkg/diff` preview, non-git `write`/`edit` backup blobs, transactional rollback on partial failure, and turn-start auto-checkpointing**
  - `packages/tools/checkpoint_tests.blood`:
    - `"shadow git snapshot records worktree without modifying real .git and skips nested untracked git repos"` — pins **Review Focus #5**: creates temp git repo with committed file `a.txt`, uncommitted `b.txt`, and nested untracked git repo `sub/.git` + `sub/inner.txt`; snapshots via `LiveCheckpoints`; asserts `<repo>/.git/HEAD`, `<repo>/.git/refs`, and `<repo>/.git/index` are untouched, `a.txt` and `b.txt` are captured, and `sub/inner.txt` is excluded.
    - `"a snapshot is byte-exact whatever .gitattributes says"` — pins **Review Focus #5**: the repository has `* text=auto`, a CRLF file, an executable script, and a symlink; changes all three after the snapshot; asserts that the restore brings back the exact bytes, the mode bits, and the link target.
    - `"a checkpoint outlives git gc"` — runs `git gc --prune=now` on the shadow repository after a snapshot and restores from it.
    - `"two sessions in one repository take turns"` — two overlapping snapshots; asserts that both succeed.
    - `"shadow git diff_preview uses pkg/git and pkg/diff to format unified diff against current worktree"` — modifies `a.txt` and adds `c.txt` after snapshot; asserts `diff_preview` contains unified diff headers and changed hunks.
    - `"shadow git restore_with_rollback reverts modified and added files and rolls back cleanly on unwritable path"` — pins **Review Focus #5**:
      1. Normal restore reverts `a.txt`, removes `c.txt`, leaves nested `sub/inner.txt` and `.git` untouched.
      2. Failure case: makes a target file's parent dir read-only (`0555`) after modifying two other files; calls `restore_with_rollback`; asserts `.Err(CheckpointError)` AND asserts ALL other modified files were rolled back to their exact pre-rewind contents via `safety_oid`!
    - `"non-git directory falls back to per-file backup blobs for write and edit including delete-on-rewind for newly created files"` — runs in a plain non-git temp dir; snapshots before `edit` on `existing.txt` and before `write` on brand-new `created.txt`; edits/creates both; `restore_with_rollback` restores `existing.txt` and deletes `created.txt`.
  - `packages/agent/checkpoint_tests.blood`:
    - `"engine takes one checkpoint before first approved mutating tool in a turn and skips checkpoint on denied tool or read-only turn"` — uses stub `CheckpointStore`; asserts read-only turn calls `snapshot_before_mutation` 0 times, manual-denied `write` calls it 0 times, and a turn with 3 `write`/`edit` calls records one `EntryKind.Checkpoint { oid, before_id, note }` before the first mutation, whose `before_id` is the entry before the turn's prompt.

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/core/ packages/tools/ packages/agent/`
  - Expected: FAIL (`CheckpointStore` / `LiveCheckpoints` missing).

- [ ] **Step 3: Implement `packages/core/checkpoints.blood` and `packages/tools/checkpoint.blood`**
  - Git path: detect repo via `git.discover(cwd)` (read-only `pkg/git`). Shadow repo lives at `${checkpoints_root}/${sha256(canonical_root)[0..16]}.git`.
  - Always invoke external `git` with isolated env: `GIT_DIR=<shadow>`, `GIT_WORK_TREE=<root>`, `GIT_INDEX_FILE=<shadow>/index`, `GIT_CONFIG_NOSYSTEM=1`, `GIT_CONFIG_GLOBAL=/dev/null`, fixed author/committer name/email, and `-c core.autocrlf=false -c commit.gpgsign=false`.
  - On creation, write `* -text -filter -ident -working-tree-encoding` to `<shadow>/info/attributes`. Without it, a repository with `* text=auto` stores CRLF files as LF (tried on 2026-12-23), and a rewind would change every one of them.
  - Give each snapshot commit a ref, `refs/sanguine/<session-id>/<n>`. `git gc` deletes commits that no ref reaches.
  - Hold an exclusive lock on `<shadow>.lock` during a snapshot or restore, as `lock_session` does for sessions, because the index is shared by every Sanguine in the repository. If the lock isn't free within 10 seconds or the snapshot fails, the tool runs without a checkpoint and the status line says so.
  - Before `git add -A`, scan `<root>` for nested `.git` entries and write them + `/.git` to `<shadow>/info/exclude`.
  - Diff preview: open `<shadow>` read-only with `git.open_bare` + `git.object.Store.open` + `peel_to_tree`, compare tree blobs against current worktree files, and render via `diff.format_unified`.
  - Restore with rollback: first create `safety_oid` snapshot of current worktree; compute file additions/modifications/deletions from `safety_oid` tree -> `target_oid` tree; apply writes/unlinks cleanly, with the recorded executable bit and symlinks as symlinks (never touching `.git` or nested repos); on ANY `IoError`, restore every touched path from `safety_oid` and return `.Err`.
  - Non-git path: when `git.discover(cwd)` fails, store per-file pre-mutation backup blobs + JSON manifest under `${checkpoints_root}/nogit-${sha256(cwd)[0..16]}/` for `write` and `edit` target paths (recording `existed: false` for new files so restore removes them cleanly; transactional safety backup before restore).

- [ ] **Step 4: Hook turn-start checkpointing in `packages/agent/engine.blood` & `tool_calls.blood`, and wire layers in `cli`**
  - Remember the active leaf after `sync_context` and before the prompt is appended. That is the checkpoint's `before_id`. The checkpoint entry itself comes after the model's tool call, so it can't be the place a rewind returns to.
  - Track `turn_checkpointed: bool = false` per prompt in `run_turn_live` (in non-git directories, allow recording additional `write`/`edit` target backups onto the active turn's manifest before each mutation!).
  - Right after approval succeeds and before `ToolRunner.execute` on a mutating tool, invoke `CheckpointStore.snapshot_before_mutation(...)`; when `.Some(oid)` is returned, append `EntryKind.Checkpoint { oid, before_id, note }` onto `sess.tree` and persist. A parallel wave with a call that `is_mutating` (any MCP tool) takes its checkpoint before the wave starts.

- [ ] **Step 5: Run tests to verify GREEN and commit**
  - Run: `blood test`
  - Expected: PASS.
  - Commit: `git commit -m "feat(tools,agent): add shadow-git checkpoints, non-git backup blobs, and turn auto-snapshotting"`

---

### Task 9: Transactional `/rewind` Overlay & Atomic Failure Rollback

**Files:**
- Create: `packages/tui/rewind.blood` (overlay state and the worker's side of a rewind)
- Modify: `packages/tui/state.blood`, `packages/tui/overlays.blood`, `packages/tui/events.blood`, `packages/tui/worker.blood`, `packages/tui/app.blood`
- Test: `packages/tui/rewind_tests.blood` [NEW]

**Interfaces:**
- Produces (`sanguine.tui`):
  - `OverlayKind.Rewind`
  - `pub struct CheckpointRow { pub entry_id: str, pub before_id: str, pub oid: str, pub note: str }`
  - `EventOutcome.PreviewRewind { entry_id: str, oid: str }`, `EventOutcome.ConfirmRewind { entry_id: str, oid: str, scope: sanguine.core.RewindScope, saved_prompt: str }`
  - `WorkerCmd.PreviewRewind { entry_id: str, oid: str }`, `WorkerCmd.ExecuteRewind { entry_id: str, oid: str, scope: sanguine.core.RewindScope, saved_prompt: str }`
  - `UiMsg.RewindDiffLoaded { oid: str, diff: str }`, `UiMsg.RewindApplied { leaf_id: str, scope: sanguine.core.RewindScope, transcript: Vec<TranscriptItem>, prompt: Option<str> }`, `UiMsg.RewindFailed { message: str, restore_prompt: str }`
  - Slash commands: `/rewind` (opens checkpoint list + live unified diff preview for highlighted row) and `/rewind <node_id>` (pre-selects matching checkpoint/entry).

- [ ] **Step 1: Write failing tests for `/rewind` overlay navigation, diff preview, scope execution, `extension_state` replay, and atomic rollback on failure**
  - `packages/tui/rewind_tests.blood`:
    - `"slash /rewind opens Rewind overlay with checkpoints Up/Down requests diff preview and keys 1 2 3 pick scope"`
    - `"UiMsg.RewindFailed restores user in-progress prompt text and leaves transcript untouched"` — pins **Review Focus #5**: verifies `st.input.text()` equals `restore_prompt`, `st.status_notice` displays the failure reason, and `st.transcript` is unchanged.
    - `"a conversation rewind lands before the prompt and gives it back"` — pins **Review Focus #5**: a turn with a prompt, a steer, and two edits; asserts that the next request contains neither the prompt nor the tool calls, and that the prompt (not the steer) is in the input line.
    - `"a files-only rewind tells the model"` — asserts that the next request ends with a `<context-update>` that names the restored files.
    - `"worker ExecuteRewind Both restores files moves branch and replays extension_state"`
    - `"worker ExecuteRewind rolls back files active_leaf and restores prompt when file restore or session persist fails"` — pins **Review Focus #5**:
      1. Stub `CheckpointStore.restore_with_rollback` fails -> verifies `sess.active_leaf` did NOT move, `extension_state` was NOT replayed, and `UiMsg.RewindFailed { restore_prompt }` was sent.
      2. Stub `CheckpointStore` succeeds on restore (`safety_oid = "safe1"`) then `sess.persist()` fails (unwritable `session_path`) -> verifies worker calls `CheckpointStore.rollback_to_safety(cwd, "safe1")`, reverts `sess.active_leaf` back to its pre-rewind leaf, and emits `UiMsg.RewindFailed { restore_prompt }`!

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/tui/`
  - Expected: FAIL (`OverlayKind.Rewind` / `ExecuteRewind` missing).

- [ ] **Step 3: Implement `/rewind` overlay, diff preview, and transactional worker execution in `packages/tui/`**
  - Populate `st.checkpoint_rows` whenever `TreeUpdate` arrives (or via dedicated `CheckpointRows` update from `AgentSession.tree`).
  - Save any draft prompt text (e.g., if `/rewind` was opened cleanly or user typed text before confirming) in `st.rewind_saved_prompt` and pass it in `ConfirmRewind`.
  - In `worker.blood` `.ExecuteRewind { entry_id, oid, scope, saved_prompt }`:
    1. Snapshot `prev_leaf = s.active_leaf.clone()`, `prev_mode = s.mode`, and take `before_id` from the checkpoint entry `entry_id`.
    2. If `scope` is `.FilesOnly` or `.Both`: run `CheckpointStore.restore_with_rollback(cwd, oid)` -> on `.Err(e)`, emit `.RewindFailed { message: e.message, restore_prompt: saved_prompt }` immediately (session untouched).
    3. If `scope` is `.ConversationOnly` or `.Both`: move `s.select_branch(before_id, ts)` and call `s.persist()`; if `persist()` returns `.Some(err_warn)`: restore `s.active_leaf = prev_leaf`, `s.mode = prev_mode`, remove the `BRANCH_MARK` entry that `select_branch` appended (with it, a resume would open the rewound branch), call `CheckpointStore.rollback_to_safety(cwd, safety_oid)` when `scope == .Both`, and emit `.RewindFailed { message: err_warn, restore_prompt: saved_prompt }`!
    4. If `scope` is `.FilesOnly`: append a `ContextUpdate` that says the user restored the working tree and names the files, so the model doesn't go on as if its edits were there. If `persist()` fails, drop that entry and roll the files back as in 3.
    5. On full success: replay `s.extension_states_on_branch()` on `ext_host` (when conversation changed), rebuild transcript/tree rows, and send `.RewindApplied` + `.TreeUpdate` + `.StatusNotice`. `RewindApplied.prompt` is the turn's prompt, the first message after `before_id`; the UI hands it to `take_back`.
  - `ExecuteRewind` runs inside `run_job`. The file restore itself isn't interrupted by `Esc`; only the wait for `state.restore` is.
  - The overlay says that files ignored by git, such as `.env`, are neither saved nor restored.

- [ ] **Step 4: Run tests to verify GREEN and commit**
  - Run: `blood test packages/tui/ packages/cli/`
  - Expected: PASS.
  - Commit: `git commit -m "feat(tui): add /rewind diff-preview overlay with transactional failure rollback"`

---

### Task 10: macOS Clipboard Image Paste, Multimodal User Turns, Docs & Release Gate 3b (`v0.4.0-m3b`)

**Files:**
- Create: `packages/core/clipboard.blood`
- Create: `packages/tools/clipboard.blood`
- Modify: `packages/agent/engine.blood` (add `run_turn_live_blocks` accepting `user_blocks: Vec<sanguine.core.ContentBlock>`; keep `run_turn_live` delegating to it)
- Create: `packages/tui/attachments.blood` (pending images: chips, clearing, and taking them back)
- Modify: `packages/core/events.blood` (images on `InboxEvent.UserSteer` / `UserFollowUp` and `AgentEvent.PromptUnsent`)
- Modify: `packages/tui/state.blood`, `packages/tui/queue.blood`, `packages/tui/draw.blood`, `packages/tui/events.blood`, `packages/tui/worker.blood`, `packages/tui/turn.blood`, `packages/tui/app.blood`
- Modify: `packages/cli/run.blood`
- Modify: `docs/extension-protocol.md`, `docs/architecture.md`, `skills/sanguine/SKILL.md`, `README.md`, `CHANGELOG.md`
- Test: `packages/tools/clipboard_tests.blood` [NEW], `packages/tui/attachments_tests.blood` [NEW], `packages/agent/engine_tests.blood`

**Interfaces:**
- Produces (`sanguine.core`):
  - `@derive(Eq, Show) pub enum ClipboardImageResult { Attached { block: ContentBlock }, NoImage, UnsupportedPlatform, Error { message: str } }`
  - `pub service ClipboardImage { fn read_image(session_id: str) -> ClipboardImageResult; }`
  - `pub layer ClipboardImage.Noop: ClipboardImage` (returns `.UnsupportedPlatform`)
- Produces (`sanguine.tools`):
  - `pub layer MacOsClipboardImage(tmp_dir: str): sanguine.core.ClipboardImage needs { std.sys.Fs, std.sys.Process, sanguine.core.ArtifactStore }` — runs `/usr/bin/osascript -l JavaScript` with JXA `ObjC.import('AppKit')` checking `NSPasteboardTypePNG` then `NSPasteboardTypeTIFF` (converting TIFF -> PNG via `NSBitmapImageRep`), writing atomically to a `0600` temp file passed as argv (zero shell interpolation), verifying `<= 10 MiB` + PNG/JPEG/WebP magic/dimensions via `detect_image`, persisting via `ArtifactStore.put_bytes`, and unlinking the temp file in `defer`.
- Produces (`sanguine.agent`):
  - `pub fn run_turn_live_blocks(mut sess: AgentSession, move user_blocks: Vec<sanguine.core.ContentBlock>, ...) -> TurnOutcome`
- Produces (`sanguine.tui`):
  - `Ctrl+V` (`code == 'v' && (mods & 4u8) != 0`) and `/paste` dispatch `EventOutcome.PasteImage` -> `WorkerCmd.PasteImage` -> `UiMsg.ImageAttached { block }` (non-blocking off the UI thread!).
  - `AppState.pending_images: Vec<sanguine.core.ContentBlock>` rendered as chips above input; `/clear-images` clears them; pressing `Enter` sends typed text AND `pending_images` as one multimodal `.User` message (also allowing image-only submission when `pending_images` is non-empty and text is empty, and warning cleanly if pinned model has `supports_images == false`).
  - `EventOutcome.StartTurn { text: str, images: Vec<sanguine.core.ContentBlock> }` and `WorkerCmd.RunTurn { text: str, images: Vec<sanguine.core.ContentBlock> }`.
  - `EventOutcome.QueueSteer` / `QueueFollowUp`, `QueuedPrompt`, `HeldPrompt`, `UiMsg.ReturnPrompt`, and `AppState.take_back` carry `images` as well. Images attached while a turn is running go with the queued prompt, and a prompt that `Esc` gives back brings its images back as chips.

- [ ] **Step 1: Write failing tests for clipboard image decoding/validation, non-image/oversized errors, pending image chips, and multimodal user turns**
  - `packages/tools/clipboard_tests.blood`:
    - `"validate_and_store_clipboard_image stores valid PNG in ArtifactStore and rejects invalid or >10 MiB payloads"`
  - `packages/tui/attachments_tests.blood`:
    - `"Ctrl+V and /paste dispatch PasteImage, ImageAttached renders pending chip, /clear-images drops it, and Enter sends multimodal StartTurn"` — uses `tui.TestApp` + `tui.audit_frame` to confirm chip visibility, clean submit clearing `pending_images`, and no crash on `.NoImage` / `.UnsupportedPlatform`.
    - `"images go with a prompt queued mid-turn and come back with it on Esc"` — attaches an image while busy and queues a steer, then a follow-up; asserts that both reach the model with their images, and that `Esc` before that restores text and chips.
  - `packages/agent/engine_tests.blood`:
    - `"run_turn_live_blocks persists multimodal user message and hydrates image into provider request"` — verifies `LlmTransport.Stub` receives base64 image block on Anthropic/OpenAI Chat/OpenAI Responses.

- [ ] **Step 2: Run tests to verify RED**
  - Run: `blood test packages/tools/ packages/tui/ packages/agent/`
  - Expected: FAIL (`ClipboardImage` / `run_turn_live_blocks` / `pending_images` missing).

- [ ] **Step 3: Implement `packages/core/clipboard.blood`, `packages/tools/clipboard.blood`, multimodal `run_turn_live_blocks`, and TUI/CLI wiring**
  - Keep JXA script strictly argument-driven (pass temp file path via argv after `--`, never string-interpolating paths into JavaScript source). Delete temp file via `defer` regardless of validation outcome.
  - Check `std.os.OS == "macos"` (or `/usr/bin/osascript` availability) so Linux cleanly returns `.UnsupportedPlatform`.
  - Provide `MacOsClipboardImage` in `packages/cli/run.blood` (interactive) and `ClipboardImage.Noop` in headless/tests.

- [ ] **Step 4: Update self-awareness docs & bundled docs text**
  - Update `docs/extension-protocol.md` (`pre_compact` `pinned_items`/`guidance`/`deny`, `post_compact`), `docs/architecture.md` (add `sanguine.compaction`, `CheckpointStore`, `ClipboardImage`, updated 11-package DAG), `skills/sanguine/SKILL.md`, `README.md` (Milestone 3 shipped features), and `CHANGELOG.md`, then run `python3 scripts/bundle_docs.py`.

- [ ] **Step 5: Run full verification suite & binary smoke tests**
  - Run: `blood test`
  - Run: `blood check` / `blood lint` (confirm `0 lint findings`)
  - Run: `blood build sanguine.cli.main -o ./target/sanguine` and smoke-test `./target/sanguine docs architecture`, `./target/sanguine docs extension-protocol`, and headless `--print` smoke test.

- [ ] **Step 6: Dual-Model Independent Review Gate (`Claude Opus 5.6 xhigh` + `Gemini Carbon High/xhigh`)**
  - Dispatch two independent read-only reviewers covering the full 3b diff (`v0.3.0-m3a..HEAD`) against the spec and Review Focus items 3 to 5:
    1. `anthropic/claude-opus-5-6` (`--effort xhigh`)
    2. `Gemini Carbon` (`High`/`xhigh`)
  - Resolve every confirmed finding, whatever its severity, via strict RED→GREEN TDD, re-run full `blood test` + `blood lint` + binary rebuild, and verify zero regressions.

- [ ] **Step 7: Final Commit, Tag `v0.4.0-m3b`, and Push**
  - Commit final clean state on `m3b`, fast-forward `main`, tag `v0.4.0-m3b`, and push `main` + `v0.4.0-m3b` to `origin` (`slb350/sanguine`).
