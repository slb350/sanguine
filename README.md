# Sanguine

**A fast, extensible, daily-driver terminal coding agent harness written natively in [Blood](https://blood-lang.org).**

[![Built with Blood](https://img.shields.io/badge/built%20with-Blood%200.0.19-b91c1c?style=flat-square)](https://blood-lang.org)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)

> Sanguine is one of the first real-world developer tools built natively in [Blood](https://github.com/anomalyco/blood) (`0.0.19`), Anomaly's zero-GC, memory-safe systems programming language with typed effects, incremental compilation, and a batteries-included standard library.

---

## Why Blood?

Modern AI coding agent harnesses spend most of their time juggling concurrent streams, PTY processes, terminal diff rendering, structured state transitions, and deterministic testing of non-deterministic LLM loops. Blood's design fits an agent harness like a glove:

- **Native speed, zero GC, zero `unsafe` in Blood code:** Instant startup, predictable memory footprint, and compiled native binaries on Apple Silicon macOS and Linux.
- **Typed effects (`needs` / `provide`) for deterministic agent testing:** Every external boundary—LLM HTTP streaming (`LlmTransport`), filesystem (`std.sys.Fs`), clock (`std.sys.Clock`), artifacts (`ArtifactStore`), tools (`ToolRunner`), approval gates (`ApprovalGate`), and extension hooks (`HookBus`)—is a compile-time Blood service. Full multi-step tool loops, steering, and cancellation tests run deterministically offline via `provide { std.sys.MemFs, std.sys.Clock.Fixed, sanguine.llm.Stub }`.
- **Batteries-included first-party packages:** Built directly on Blood's native `pkg/tui` (retained-frame inline + fullscreen terminal UI with virtualized `VList`), `pkg/terminal` (Kitty keyboard protocol + SIMD escape sanitization), `pkg/pty` (linear pseudo-terminal handles), `pkg/diff` (line-ending-preserving edits & unified patches), `pkg/git` (pure-Blood read-only Git object/tree/status reader), `pkg/md` (GFM Markdown rendering), `pkg/fuzzy`, `pkg/regex`, `pkg/walk`, and `pkg/toml`.
- **Sub-second incremental feedback:** Blood's definition-addressed store re-checks edits and re-runs affected tests in fractions of a second.

*(Security note: Because Blood's pure-Blood `pkg/tls` is still pre-alpha and unaudited, Sanguine puts outbound HTTPS behind a Blood `LlmTransport` service backed by audited system `libcurl` via a tiny C11 shim in `packages/curl`, so real cloud and OpenRouter credentials always travel over verified OS TLS.)*

---

## Highlights (Milestones 1, 2 & 3)

- **Multi-provider streaming, retries & OAuth 2.0/2.1:** Anthropic Messages (with adaptive thinking + `output_config.effort`, signed thinking replay, prompt-cache breakpoints, and base64 image hydration), OpenAI Chat Completions & Responses, Google Gemini 4 (`GEMINI_API_KEY`), OpenRouter, Kimi/Z.ai/MiniMax coding plans, file-locked `0600` `~/.sanguine/auth.json` with RFC 7636 PKCE OAuth (`sanguine auth login openai-codex`), and local inference servers (Strata, oMLX, llama.cpp, Ollama — probed & cached via `sanguine models refresh`) with custom per-model `extra_body` fields, exact `provider/model:thinking` fail-closed selectors, configurable `max_steps_per_turn`, strict mid-session pinning, **`Retry-After` / Gemini `RetryInfo`-aware pre-stream transport retries** (up to 5 attempts, fast-fail on quota/billing/auth or >60s wait, never retrying after output starts), and **zero artificial `max_tokens` caps**.
- **Three-tier smart reversible compaction (`packages/compaction`):**
  - **Tier 0 (55% `n_ctx`):** Zero-LLM lossless masking of older bulky tool outputs and tool images into `ArtifactStore` (`read_artifact` pointers), preserving diffs, user images, and the frozen `PromptPrefix`.
  - **Tier 1 (75% `n_ctx`):** Awaited `pre_compact` hooks (`pinned_items` / `guidance` / `deny` veto), cut-point snapping, and structured JSON extraction via an optional native `decision_model` (fail-closed on missing credentials) or the active session model.
  - **Tier 2 + `recall_session`:** Reversible `CompactionCheckpoint` on the `.jsonl` tree (branching before it via `/tree` restores raw verbatim history), survival of verbatim user prompts + image attachments + loaded skill reload hints, +10% growth brake, automatic provider-overflow recovery, `/compact [focus]`, and parallel-safe `recall_session` search/expansion over pre-compaction turns.
- **Shadow-git checkpoints & transactional `/rewind`:** Automatic byte-exact pre-mutation snapshots per turn in an isolated bare shadow repo (`$GIT_DIR/info/attributes` overrides `.gitattributes`, GC-pinned refs, `<shadow>.lock` cross-session locking, nested git repos skipped, never touching `.git`), with content-addressed per-file backup blobs outside git. `/rewind [node_id]` renders live `pkg/git` + `pkg/diff` unified previews, restores Conversation / Files / Both, emits `<context-update>` on files-only rewinds, and rolls back files + `active_leaf` + draft prompt atomically on any failure.
- **macOS clipboard image paste & multimodal turns:** Press `Ctrl+V` or run `/paste` to attach PNG/TIFF screenshots from macOS `NSPasteboard` (validated `<= 10 MiB`, persisted to `ArtifactStore`, shown as removable chips above the prompt via `/clear-images`), send multimodal user turns (including image-only prompts, mid-turn steers, and follow-ups), and get images back as chips if `Esc` cancels a queued prompt.
- **Full-duplex Tier A JSON-RPC extensions & declarative TUI widgets:** Isolated subprocess extensions in any language over Blood's linear `std.sys.IoChild` + pure-Blood `pkg/jsonrpc`, with lifecycle hooks (`fail_open` vs `fail_closed`, output-replacing `tool_result` hooks before artifact spilling, and `pre_compact`/`post_compact`), `parallel_safe_tools`, per-extension lock splitting, `scope = "infra"` survival under `--no-extensions`, re-entrancy cycle blocking (`-32001`), live declarative `pkg/tui` widgets (`Panel`, `Row`, `Col`, `Badge`, `Progress`, `Button`, `List`, `Markdown`), branch-scoped `state.restore` replay on `/tree`, `/rewind`, and `/reload`.
- **SHA-256 repository trust gate:** Untrusted or modified repo-local `.sanguine/extensions/`, `.pi/`, and `.codex/` executables, and the repository files they name in their commands, require one-time content-hashed approval (interactive modal or `--trust-repo`; headless `-p` fails closed).
- **Lazy Markdown skills & lazy CUA-ready MCP client:** Turn-1 static prompt indexes keep zero full skill bodies or MCP tool schemas in context until requested (`load_skill`, `/skill:<name>`, `mcp_search`, `mcp_enable`). Supports both stdio and lock-free concurrent Streamable HTTP/SSE MCP transports (`Mcp-Session-Id`, Bearer/OAuth, per-server lock splitting, `readOnlyHint` parallel scheduling without lowering manual approval) plus base64 PNG/JPEG/WebP image tool outputs hydrated directly into `ArtifactStore` (ready for `cua-driver`).
- **Strictly read-only cross-harness interop:** Opt-in `[interop]` discovery for Antigravity (`~/.gemini/`, `~/.agents/skills/`), `pi` (`~/.pi/agent/`), and Codex (`~/.codex/`) with compile-time capability isolation (`caps: [.Fs, .Env]` — zero Net/Process/FFI), `sanguine interop inspect` / `/interop`, and explicit snippet import (`sanguine interop import`).
- **Self-aware out of the box:** Bundled [skills/sanguine/SKILL.md](skills/sanguine/SKILL.md), [docs/extension-protocol.md](docs/extension-protocol.md), [docs/architecture.md](docs/architecture.md), `sanguine docs`, and working starter extension [extensions/examples/hello-widget-python/](extensions/examples/hello-widget-python/).
- **Three execution modes:**
  - `auto` *(default)* — frictionless autonomous daily-driver execution
  - `sdd` — Spec-Driven Development + software-factory mode (multi-process orchestration lands in Milestone 4)
  - `manual` — interactive confirmation gate before mutating tools (`write`, `edit`, `bash`, MCP tools), enforceable immediately mid-turn via `/mode manual`, with **command/script SHA-256 scoped `bash` session approvals**
- **Multimodal & parallel core tools:** Up to 16 concurrent parallel-safe tool calls per wave with barrier ordering; prefix-free `read` (raw text ranges + PNG/JPEG/WebP base64 image attachment), `read_artifact` (paged text & image artifact reload), `recall_session`, `write` & `edit` (atomic, preserving symlinks, modes, and CRLF line endings, powered by Blood's `pkg/diff`), `bash` (secret-stripped `pkg/pty` with `PAGER=cat`, idle-stall timeout, post-hook `>32 KiB` artifact spilling, and `SIGTERM -> SIGKILL` process-group `Esc` kill), `grep` (`.gitignore`-aware `pkg/regex` + `pkg/walk` with `CancelToken`), and `find`.
- **Tree-structured `.jsonl` sessions & Inline-first TUI:** Project-scoped branchable session history (`--continue` / `--session ID`) with byte-level UTF-8 crash recovery, `/tree`, `/context`, `/compact`, `/rewind`, `/paste`, `/clear-images`, `/model`, `/mode`, `/theme`, `/reload`, `/skill:<name>`, `/interop`, `/fullscreen`, `/help`, `/quit`, overlapping parallel-tool indicator, inline scrollback flushing, and `Ctrl+F` real `alt_screen` fullscreen.

## Roadmap

- **Milestone 1 (shipped `v0.1.0-m1`):** Foundation & Daily-Driver Core (`core`, `auth`, `llm`, `curl`, `tools`, `agent`, `tui`, `cli`)
- **Milestone 2 (shipped `v0.2.0-m2`):** Full-duplex JSON-RPC extensions + declarative interactive TUI widgets + `/reload`, SHA-256 repo trust gate, lazy Markdown skills, lazy CUA-ready MCP client (stdio + Streamable HTTP/SSE + image tool outputs + OAuth), locked `0600` `auth.json` + Codex PKCE OAuth, strictly read-only Antigravity/`pi`/Codex interop, and bundled self-awareness skill & docs
- **Milestone 3a (shipped `v0.3.0-m3a`):** `Retry-After` / Gemini `RetryInfo`-aware pre-stream transport retries, prefix-free `read` + `read_artifact`, output-replacing & `fail_closed` `tool_result` hooks before artifact spilling, command/script SHA-256 scoped `bash` session approvals, and 16-wide bounded parallel tool execution with per-server/per-extension lock splitting & lock-free Streamable HTTP
- **Milestone 3b (current `v0.4.0-m3b`):** Three-tier smart reversible compaction (`packages/compaction`: Tier 0 lossless observation/image masking, Tier 1 `pre_compact` hooks + native `decision_model` extraction, Tier 2 reversible tree checkpoints + `recall_session` + `/compact`), shadow-git checkpoints + transactional `/rewind`, and macOS clipboard image paste (`Ctrl+V` / `/paste`) + multimodal turns
- **Milestone 3.5:** Move to the Blood libraries in [docs/libraries.md](docs/libraries.md): HTTP over `blood-curl`, checkpoints from `blood-checkpoint`, sign-in from `blood-login`, and tests on recorded provider conversations with `blood-cassette`
- **Milestone 3.75:** Code Mode: an `execute` tool runs JavaScript that calls the other tools as functions, in a child process, with the same hooks, approvals and checkpoints. It is switched on per model, and large MCP servers then take one line of context instead of every schema ([design](docs/superpowers/specs/2026-12-24-sanguine-milestone-3.75-code-mode-design.md))
- **Milestone 4:** Peer Unix-socket multi-session mesh (`~/.sanguine/run/`), blocking `spawn_session` (single/parallel/chain + SDD multi-process factory + snapshot worktrees), actionable `talk_session`, a native Gemini adapter, Vials + SQLite/FTS5 cross-session memory extension, Tier B native Blood extensions, and `pkg/verify` state-machine proofs

## Quick Start

### Prerequisites

- [Blood `0.0.19`](https://blood-lang.org) (`macOS 15+` Apple Silicon with Xcode Command Line Tools, or Linux x86-64/arm64 with Clang 16+)
- System `libcurl` development headers (`curl` ships on macOS; `libcurl4-openssl-dev` on Debian/Ubuntu)

### Build & Verify

```sh
git clone https://github.com/slb350/sanguine && cd sanguine
blood check
blood test
blood build sanguine.cli.main -o ./target/sanguine
./target/sanguine doctor
```

### Run

```sh
export ANTHROPIC_API_KEY=...        # or OPENAI_API_KEY / GEMINI_API_KEY / OPENROUTER_API_KEY / KIMI_API_KEY / ZAI_API_KEY
./target/sanguine                   # inline interactive TUI (auto mode)
./target/sanguine --mode manual     # explicit approval before mutating tools
./target/sanguine --mode sdd        # spec-driven development mode
./target/sanguine -p "inspect README.md"   # one prompt; exits with 1 if it fails, is refused or gets nothing done, and with 2 if it can't start
./target/sanguine models list
./target/sanguine models refresh    # refresh OpenRouter + local OpenAI-compatible servers
```

## Theme

![Sanguine in the crimson, crimson-light and neutral presets](docs/images/themes.png)

Set a preset, and any color you want different from it, in `~/.sanguine/config.toml`:

```toml
[theme]
preset = "auto"        # auto, crimson, crimson-light or neutral
accent = "#ff3355"     # #rrggbb or #rgb
animations = true      # false stops the motion
```

`auto` is crimson on a dark terminal and crimson-light on a light one. `/theme crimson-light` switches for the current run.

| Key | Colors |
| --- | --- |
| `background` | fullscreen, and inline if you set it, if the preset does not suit the terminal, or if the terminal does not say what its background is |
| `surface`, `selected` | your messages, the prompt and approval questions; the chosen row in a picker |
| `text`, `muted`, `faint` | replies (inline scrollback keeps the terminal's text color unless you set `text`); tool output and status; hints |
| `accent`, `highlight` | headings, bullets and the prompt's bar in auto mode; inline code, links, tool names and the bar in sdd mode |
| `success`, `warning`, `error` | finished tools and added lines; warnings, approvals and the bar in manual mode; failures and removed lines |
| `border` | rules under panel titles |

Terminals with 256 colors get the nearest match. With 16 colors or fewer, Sanguine uses the terminal's own palette and ignores the colors set here.

While Sanguine works, a slow wave flows along the top of the prompt. It lies flat while an approval question waits for your answer. In windows of 70 columns or more, a gauge in the footer shows how much of the context window is used. `animations = false` stops all motion, for example for a screen reader. Nothing moves with 16 colors or fewer, nor inline in xterm, rxvt, terminals that Sanguine doesn't know, or a tmux that answers slowly, as it can over ssh.

![A turn in Sanguine: a wave above the prompt, and the gauge filling up](docs/images/liquid.gif)

## Workspace Architecture

```text
packages/
├── core/       # Multimodal messages, .jsonl session trees, ArtifactStore, HookBus, CheckpointStore, ClipboardImage, ExecutionMode (caps: [])
├── auth/       # Env/cmd credential resolver, file-locked 0600 auth.json, RFC 7636 PKCE OAuth 2.0/2.1
├── llm/        # Fail-closed ModelRegistry, TOML config, WHATWG SSE parser, Anthropic & OpenAI/OpenRouter/Local codecs, retries (caps: [])
├── curl/       # Audited system libcurl C11 FFI shim implementing LlmTransport + header capture
├── compaction/ # Three-tier reversible compaction: Tier 0 masking, Tier 1 pre_compact + decision model, Tier 2 briefings & recall (caps: [.Clock, .Scheduler])
├── ext/        # SHA-256 repo trust gate, lazy SKILL.md index, Tier A JSON-RPC extension host, widget AST, lazy MCP client
├── interop/    # Strictly read-only Antigravity, pi, and Codex config discovery (caps: [.Fs, .Env])
├── tools/      # read (text + images), read_artifact, write, edit (pkg/diff), bash (pkg/pty), grep, find, LiveCheckpoints, MacOsClipboardImage
├── agent/      # Append-only model context, parallel tool waves, auto-compaction, auto-checkpointing, multimodal agent loop
├── tui/        # Inline-first + fullscreen pkg/tui app, /compact, /rewind overlay, image chips, widgets, /reload, /skill, /interop
└── cli/        # sanguine entrypoint binary (auth, interop, docs, models, doctor, print, interactive)
```

See [docs/superpowers/specs/2026-12-22-sanguine-design.md](docs/superpowers/specs/2026-12-22-sanguine-design.md) for the full design specification.

## License

MIT — see [LICENSE](LICENSE).
