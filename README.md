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
- **Batteries-included first-party packages:** Built directly on Blood's native `pkg/tui` (retained-frame inline + fullscreen terminal UI with virtualized `VList`), `pkg/terminal` (Kitty keyboard protocol + SIMD escape sanitization), `pkg/pty` (linear pseudo-terminal handles), `pkg/diff` (line-ending-preserving edits & unified patches), `pkg/md` (GFM Markdown rendering), `pkg/fuzzy`, `pkg/regex`, `pkg/walk`, and `pkg/toml`.
- **Sub-second incremental feedback:** Blood's definition-addressed store re-checks edits and re-runs affected tests in fractions of a second.

*(Security note: Because Blood's pure-Blood `pkg/tls` is still pre-alpha and unaudited, Sanguine puts outbound HTTPS behind a Blood `LlmTransport` service backed by audited system `libcurl` via a tiny C11 shim in `packages/curl`, so real cloud and OpenRouter credentials always travel over verified OS TLS.)*

---

## Highlights (Milestone 1)

- **Multi-provider streaming:** Anthropic Messages (with adaptive thinking + `output_config.effort`, signed thinking replay, prompt-cache breakpoints, and base64 image hydration), OpenAI Chat Completions, Google Gemini 4 (`GEMINI_API_KEY`), OpenRouter, Kimi/Z.ai coding plans, and local inference servers (Strata, oMLX, llama.cpp, Ollama — probed & cached via `sanguine models refresh`) with custom per-model `extra_body` fields (`chat_template_kwargs`, `samplingParams`), exact `provider/model:thinking` fail-closed selectors, configurable `max_steps_per_turn`, strict mid-session pinning, and **zero artificial `max_tokens` caps**.
- **Three execution modes:**
  - `auto` *(default)* — frictionless autonomous daily-driver execution
  - `sdd` — Spec-Driven Development + software-factory mode (multi-process orchestration lands in Milestone 4)
  - `manual` — interactive `[y] once / [a] session / [n/Esc] deny` confirmation gate before mutating tools (`write`, `edit`, `bash`), enforceable immediately mid-turn via `/mode manual`
- **Multimodal core tools:** `read` (text ranges + PNG/JPEG/WebP base64 image attachment), `write` & `edit` (atomic, symlink- and mode-preserving, powered by Blood's `pkg/diff`), `bash` (secret-stripped `pkg/pty` with `PAGER=cat`, idle-stall timeout, `>32 KiB` artifact spilling, and `SIGTERM -> SIGKILL` process-group `Esc` kill), `grep` (`.gitignore`-aware `pkg/regex` + `pkg/walk` with `CancelToken`), and `find`.
- **Tree-structured `.jsonl` sessions:** Project-scoped branchable session history (`--continue` / `--session ID`) with byte-level UTF-8 truncated-tail crash recovery, interactive `/tree` navigation, and live `/context` token-budget HUD.
- **Inline-first + fullscreen TUI:** Default inline mode (`pkg/tui` `alt_screen: false`) flushing completed turns cleanly into native terminal scrollback, `Ctrl+F` switching cleanly into real `alt_screen` fullscreen, virtualized `tui.VList` scrolling (`PgUp`/`PgDn`), slash commands (`/context`, `/tree`, `/model`, `/mode`, `/fullscreen`, `/help`, `/quit`), Kitty keyboard protocol + bracketed paste support, mid-turn steering/follow-up queueing, and instant `Esc` cancellation.

## Roadmap

- **Milestone 1 (current):** Foundation & Daily-Driver Core (`core`, `auth`, `llm`, `curl`, `tools`, `agent`, `tui`, `cli`)
- **Milestone 2:** Full-duplex JSON-RPC extensions + declarative interactive TUI widgets + `/reload`, lazy Markdown skills, lazy MCP client (CUA-ready image tool results + OAuth 2.1), Codex PKCE OAuth + Moonshot/Z.ai profiles, read-only Antigravity/`pi`/Codex config interop, and bundled self-awareness skill
- **Milestone 3:** Three-tier smart compaction (Tier 0 lossless observation/image masking, Tier 1 `pre_compact` hooks + native `decision` model extraction, Tier 2 reversible tree checkpoints), shadow-git checkpoints + `/rewind`, macOS clipboard paste
- **Milestone 4:** Peer Unix-socket multi-session mesh (`~/.sanguine/run/`), blocking `spawn_session` (single/parallel/chain + SDD multi-process factory + snapshot worktrees), actionable `talk_session`, Gemini & OpenAI Responses adapters, Tier B native Blood extensions, and `pkg/verify` state-machine proofs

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
./target/sanguine -p "inspect README.md"
./target/sanguine models list
./target/sanguine models refresh    # refresh OpenRouter + local OpenAI-compatible servers
```

## Workspace Architecture

```text
packages/
├── core/   # Multimodal messages, .jsonl session trees, ArtifactStore, HookBus, ExecutionMode (caps: [])
├── auth/   # Static env / api_key_cmd credential resolution with redacted ResolvedSecret
├── llm/    # Fail-closed ModelRegistry, TOML config, WHATWG SSE parser, Anthropic & OpenAI/OpenRouter/Local codecs
├── curl/   # Audited system libcurl C11 FFI shim implementing LlmTransport
├── tools/  # read (text + images), write, edit (pkg/diff), bash (pkg/pty), grep, find
├── agent/  # Cache-stable PromptAssembler + cancellable/steerable AgentLoop
├── tui/    # Inline-first + fullscreen pkg/tui app, streaming Markdown, /tree, /context, /model
└── cli/    # sanguine entrypoint binary
```

See [docs/superpowers/specs/2026-12-22-sanguine-design.md](docs/superpowers/specs/2026-12-22-sanguine-design.md) for the full design specification.

## License

MIT — see [LICENSE](LICENSE).
