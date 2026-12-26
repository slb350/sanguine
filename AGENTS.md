# Sanguine — Agent & Developer Guide

Development has moved to [sanguine-blood/sanguine](https://github.com/sanguine-blood/sanguine). Keep the [README](README.md) in `slb350/sanguine` as a short migration notice.

Sanguine is a Blood `0.0.19` multi-package workspace.

## Commands

```sh
blood check
blood lint
bandage
blood test
blood build sanguine.cli.main -o ./target/sanguine
python3 scripts/bundle_docs.py   # after editing docs/architecture.md, docs/extension-protocol.md, or skills/sanguine/SKILL.md
```

[`bandage`](https://github.com/anveld-dev/bandage) finds dead code, unused dependencies and cycles. A hook runs it before each commit and stops the commit on an error. Install the hook with `pre-commit install --allow-missing-config`. Where a global `core.hooksPath` is set, use `git config --local core.hooksPath "" && pre-commit install --allow-missing-config; rc=$?; git config --local --unset core.hooksPath; (exit $rc)`.

## Blood `0.0.19` Conventions

- Use `pub` on exported items/fields and `priv` on hidden helpers/fields.
- `let x: u64 = 0` is mutable by default (never write `let mut`).
- `fn f(x: T) -> U needs { S } fails { E }` (`-> U` before `needs`/`fails`).
- No `/* */` block comments; use `//` and `///`.
- Keep `.blood/` out of git.
- Keep `packages/core` and `packages/llm` pure (`caps: []`, zero FFI). Confine local C FFI strictly to `packages/curl`.
- Declare a service `shareable` if anything calls it inside `fork` or a `run_job` closure.
- `std.sys.Fs.stat` describes a symlink itself. Use `sanguine.core.real_kind`, or `resolve` first, to follow it.
- Never change `system`, `tools`, or an earlier message once a session has sent them. Append through `AgentSession.sync_context` instead (`docs/architecture.md`, Model Context).
- Color TUI text with a `Tint`, never a literal color; only `packages/tui/theme.blood` holds colors. Text in a `StyledLine` must already be through a function in `packages/tui/sanitize.blood`, because `push_ansi_line` writes it to the terminal as is: `output_text` for what a command printed, `spell_out` or one of its variants where nothing may be missing (tool titles, diffs, approval questions), and `sanitize_display_text` for the rest.
- What moves on the screen belongs in `Liquid` (`packages/tui/liquid.blood`). `draw_frame` moves it on, and `Liquid.next_at` tells the screen loop when the next frame is due. It has to be 0 when nothing moves, and when what moves is not on the screen.
- Set the notice line with `AppState.notify` and a `NoticeLevel`; its color comes from the level.
- While a screen is open, only `show_frame` in `packages/tui/screen_loop.blood` writes to the terminal. Don't close the terminal to print something: that loses keys and splits pastes.
- Put text into `AppState.input` with `put_in_prompt`, and read what the user wrote with `with_pastes` (both in `packages/tui/pastes.blood`). A paste of several lines is only a mark there.
- `ToolResult.diff` and `ToolResult.ran_args` are for display. Never send them to a model.
- `blood check` doesn't lower code; run `blood test` before calling a change done.
- Never set artificial per-request `max_tokens` caps; never log or `Show` raw API keys.
- Milestone 3.5 replaces `packages/curl`, the checkpoint engine in `packages/tools` and the OAuth code with the libraries in `docs/libraries.md`. Until then, fix bugs in that code of Sanguine's, but build nothing new in it.
- Run both a `gemini-4-neon-xhigh` review (through the `agy` CLI) and an `anthropic/claude-opus-5-6:xhigh` review before committing and pushing any milestone.
