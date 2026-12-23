# Sanguine — Agent & Developer Guide

Sanguine is a Blood `0.0.19` multi-package workspace.

## Commands

```sh
blood check
blood lint
blood test
blood build sanguine.cli.main -o ./target/sanguine
```

## Blood `0.0.19` Conventions

- Use `pub` on exported items/fields and `priv` on hidden helpers/fields.
- `let x: u64 = 0` is mutable by default (never write `let mut`).
- `fn f(x: T) -> U needs { S } fails { E }` (`-> U` before `needs`/`fails`).
- No `/* */` block comments; use `//` and `///`.
- Keep `.blood/` out of git.
- Keep `packages/core` and `packages/llm` pure (`caps: []`, zero FFI). Confine local C FFI strictly to `packages/curl`.
- Never set artificial per-request `max_tokens` caps; never log or `Show` raw API keys.
- Run both `google/gemini-4-carbon:xhigh` and `anthropic/claude-opus-5-6:xhigh` reviews before committing and pushing any milestone.
