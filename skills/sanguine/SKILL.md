---
name: sanguine
description: Self-awareness guide for extending Sanguine with JSON-RPC extensions, declarative TUI widgets, Markdown skills, lazy MCP servers, and read-only external harness interop.
---

# Sanguine Self-Awareness Skill

Use this skill whenever the user asks you to build, debug, or reload a Sanguine extension, skill, MCP server entry, or cross-harness interop setup.

## Inspect Built-In Docs Anytime
Run:
- `sanguine docs extension-protocol` — full Tier A JSON-RPC 2.0 wire spec, hooks, and widget AST
- `sanguine docs architecture` — Blood `0.0.19` 11-package DAG & capability boundaries
- `sanguine interop inspect` — strictly read-only summary of Antigravity, `pi`, and Codex configs
- `sanguine auth status` — redacted OAuth login status (`~/.sanguine/auth.json`, mode `0600`)

## Authoring a New Extension (Tier A JSON-RPC)
1. Create `~/.sanguine/extensions/<name>/` (user-global) or `<repo>/.sanguine/extensions/<name>/` (repo-local; requires one-time SHA-256 trust approval).
2. Add `extension.toml`:
   ```toml
   name = "my-ext"
   command = "python3"
   args = ["-u", "main.py"]
   scope = "user"         # set "infra" if it must stay active under --no-extensions
   commands = ["/mycmd"]
   parallel_safe_tools = ["my_read_tool"]  # non-mutating tools safe for parallel waves
   timeout_ms = 5000

   [hooks]
   tool_call = "fail_open"
   tool_result = "fail_closed"
   ```
3. Implement newline-delimited JSON-RPC 2.0 on `stdin`/`stdout` (copy `extensions/examples/hello-widget-python/main.py` as a starter).
   - Always flush `stdout` after every line (`flush=True`).
   - Write debug logs strictly to `stderr`, never `stdout`.
   - Give every tool a `schema` with `"type": "object"`. Other schemas are ignored.
   - Answer every request that has an `id`, including `ui.event` with `kind: "dismiss"`, which reports that the user closed your modal.
   - Use `ui.set_widget` notifications to render `status_item`, `above_input`, `below_transcript`, `modal`, or `tool_renderer` widgets. They appear while your tool is still running.
   - Keep reading `stdin` while you work, and stop on `$/cancelRequest` (the user pressed `Esc`).
   - Answer hooks with an `action`: `continue`, `deny`, `rewrite_args` (`tool_call`), `replace_output` (`tool_result`, with `"text"`), or `compact_hints` (`pre_compact`, with `"pinned_items"` and `"guidance"`). Anything else counts as a failure, and a `fail_closed` hook then denies (withholding raw output and `diff_preview` on `tool_result`).
   - Subscribe to `pre_compact` / `post_compact` to pin domain-specific invariants across automatic or manual `/compact` runs.
   - Keep data that changes outside the repository. Files in a repo-local extension are part of what the user approved, so a changed one asks for approval again.
   - Persist branch-scoped state via `session.append_state` and handle `state.restore` on `/tree`, `/rewind`, and `/reload`.
4. Run `/reload` inside Sanguine to hot-restart extensions and replay active-branch state without restarting your session.

## Authoring a Lazy Markdown Skill
1. Create `~/.sanguine/skills/<name>/SKILL.md` (or `<repo>/.sanguine/skills/<name>/SKILL.md`, or `<repo>/skills/<name>/SKILL.md`).
2. Start with YAML frontmatter:
   ```markdown
   ---
   name: my-skill
   description: Short one-line trigger description indexed lazily on Turn 1.
   ---
   # Full Instructions
   ...
   ```
3. Sanguine indexes ONLY `name`, `description`, and `path` on Turn 1; full bodies load on demand via `load_skill` or `/skill:<name>`.

## Adding Lazy MCP Servers (including CUA)
- Add servers under `mcpServers` in `~/.sanguine/mcp.json`: stdio with `command`, `args`, `env`, and `cwd`, or Streamable HTTP with `url`, `headers`, `bearerEnv`, and `oauthProvider`. Both take `timeoutMs`, and `"eager": true` connects at startup. A stdio server gets at least 5 seconds to start, even if `timeoutMs` is shorter.
- For `"oauthProvider": "<name>"`, list the server's host in `allowed_hosts` under `[oauth.<name>]` in `config.toml`. Tokens are not sent to any other host, except to a server on this computer.
- After a call to a server has failed, `mcp_enable` connects to it again.
- MCP servers remain lazy (zero schemas injected on Turn 1) until discovered via `mcp_search` and connected via `mcp_enable`.
- Base64 PNG/JPEG/WebP image outputs (e.g., `cua-driver` desktop screenshots) are automatically validated, stored in `ArtifactStore`, and hydrated as multimodal `ContentBlock.Image`.

## External Harness Interop (Strictly Read-Only)
Enable opt-in mounts in `~/.sanguine/config.toml`:
```toml
[interop]
antigravity = true
pi = true
codex = true
```
Sanguine NEVER mutates `~/.gemini/`, `~/.pi/agent/`, or `~/.codex/`. External global rules and `SYSTEM.md` are inspect/import-only (`sanguine interop import <src>`).

## Changing the Colors
Set these in `~/.sanguine/config.toml`; they apply the next time Sanguine starts:
```toml
[theme]
preset = "auto"        # auto (follows the terminal), crimson, crimson-light, neutral
accent = "#ff3355"     # any of the keys below, as #rrggbb or #rgb
animations = true      # false stops the wave above the prompt and the gauge's swing
```
Keys: `background`, `surface`, `selected`, `text`, `muted`, `faint`, `accent`, `highlight`, `success`, `warning`, `error`, `border`. An unknown key or a wrong value, here or anywhere else in the file, stops Sanguine from starting, with a message that says where it is. A `decision_model` that doesn't exist only gives a warning. `sanguine doctor` reports either with exit code 1.

## Built-In Interactive Power Commands
- `/theme [name]` — switch preset for this run, or show the current one
- `Ctrl+O` — unfold or fold tool output
- `/compact [instructions]` — manual Tier 1 + Tier 2 reversible compaction (automatic Tier 0 masking runs at 55% `n_ctx` and Tier 1/2 at 75%; after compaction, `recall_session` searches or expands earlier turns)
- `/rewind [node_id]` — live unified diff preview and transactional rollback (`[1]` Conversation, `[2]` Files, `[3/Enter]` Both) backed by byte-exact shadow-git snapshots (or non-git per-file backups)
- `Ctrl+V` / `/paste` and `/clear-images` — macOS clipboard PNG/TIFF image paste into multimodal user turns (including mid-turn steers and follow-ups)
- Pasted text of several lines shows in the prompt as a mark such as `[paste #1, 12 lines]`, and the model gets the text. Deleting the mark leaves the paste out, and changing it makes it ordinary text.
