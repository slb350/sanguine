# Sanguine — Agent & Developer Guide

Sanguine is a Blood `0.0.19` multi-package workspace.

## Commands

```sh
blood check
blood lint
blood test
blood build sanguine.cli.main -o ./target/sanguine
python3 scripts/bundle_docs.py   # after editing docs/architecture.md, docs/extension-protocol.md, or skills/sanguine/SKILL.md
```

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
- `blood check` doesn't lower code; run `blood test` before calling a change done.
- Never set artificial per-request `max_tokens` caps; never log or `Show` raw API keys.
- Run both `google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh` reviews before committing and pushing any milestone.
