# Changelog

## Unreleased

### 2026-12-24: commit hook

- `bandage` runs before each commit and stops it on an error, such as dead code or an unused dependency. `AGENTS.md` says how to install the hook.

### 2026-12-24: crimson theme

Look:

- Sanguine is crimson: `crimson` on a dark terminal, `crimson-light` on a light one, and `neutral` for the colors it had before. `[theme]` in `config.toml` sets the preset and any of 12 colors, and `/theme` switches for the run.
- Prompts are tinted blocks. Replies keep their Markdown styling, and tables fit the window. Each tool call is a title line with the first five lines of its output under it, or the last five for `bash`. An edit shows a colored diff, and a file that was read only its number of lines. `Ctrl+O` shows the rest; inline, turns that have ended stay as they are.
- Mode, model and thinking level are in the prompt panel, whose bar has the color of the mode. The folder, status widgets and the use of the context window are in a footer. The top bar is gone.
- While Sanguine works, a slow wave flows along the top of the prompt. It lies flat while an approval question waits. `animations = false` under `[theme]` stops all motion. Nothing moves with 16 colors or fewer, nor inline in xterm, rxvt, unknown terminals or a slow tmux.
- In windows of 70 columns or more, the footer has a gauge for the use of the context window.
- Text wraps to the window, and a long prompt scrolls to where you type.
- Inline scrollback has the colors of the screen, except that plain text keeps the terminal's own color unless `text` is set.
- A notice has the color of its level, so failures stand out, those of extensions included.
- `/help` opens a panel.
- In widgets, a badge's `tone` sets its color, `text` wraps, and the children of a `row` keep the columns they need. Where they have no room side by side, they go under each other.
- The window gets its own title back when Sanguine ends.

Transcript and sessions:

- Unfolded tool output is what the model got. It used to end after 360 bytes, before the line that says why a command failed. What a command printed shows as a terminal has it in the end, without window titles and overwritten text such as a progress bar.
- In fullscreen, a streaming reply scrolls with the rest of the transcript. It used to show only its last 8 rows. `Ctrl+O`, `Ctrl+F` and a new window width keep the place you scrolled to, and sending a prompt goes to the end.
- Prompts sent during a turn wait above the input, steers first, until the model gets them. Every steer now goes into the next request, the first one of a turn included. Steers that waited when a turn failed or while `/compact` ran go into the next turn together, follow-ups keep their order, and `Esc` gives back in order what was not sent.
- The text of a reply that broke off, after `Esc`, a lost connection or a context overflow that a compaction did not solve, stays in the session, so the model knows what it had said.
- A resumed session shows its tool calls, diffs and whole replies, and its use of the context window from the start. A call that never finished says so. Inline, `--continue`, `/tree` and `/rewind` show the last exchange.
- `/tree` rows for tool messages name the tools called or show the first line returned. They were blank.
- With follow-ups waiting, each turn goes to the scrollback when it ends, not all of them after the last.

Command line:

- `-p` separates the replies of different steps with a blank line and sends warnings to stderr, each one once. It exits with 1 when the model refuses, and when it ends without a reply and no tool call worked. If one did, it exits with 0 and says on stderr that there was no reply.
- `sanguine doctor` exits with 1 when the config can't be used or names a model that doesn't exist.

Fixed:

- Pasted text lost its line breaks and tabs before it reached the model. Several lines now stand in the prompt as a mark such as `[paste #1, 12 lines]`, and the model gets them as they were copied, without escape sequences and control characters. A prompt that comes back, after `Esc` or with `/rewind`, keeps its line breaks too (`packages/tui/pastes.blood`).
- A paste that was still arriving when a turn ended, that took longer than five seconds, or that came together with `Ctrl+F` lost its first part, and each remaining line went to the model as a prompt of its own. The terminal now stays open from one turn to the next, a switch between inline and fullscreen waits for the end of the paste, and a paste may stall for 30 seconds (`packages/tui/screen_loop.blood`).
- A paste of more than 1 MiB vanished without a word. A warning now says that it was dropped.
- Inline, the first frame after each turn moved up 15 rows before clearing, which wiped most of the turn just printed and, at startup, the shell output above the prompt.
- A letter typed for the prompt could answer an approval or trust question, even one that was not on the screen yet. Letters count only when half a second has passed since the question was drawn and since the last typing.
- A tool call whose arguments give a key twice is refused, also when an extension rewrote them. Two parameters that differ only in capitals count as the same key. An extension that guards commands could check one value while the tool used the other.
- An approval question could hide part of the command: behind control characters, or pushed out of the window by line breaks between the arguments. It now writes out what a terminal would act on or not show, counts what it has no room for, and in a window too small for it only `Esc` answers.
- Fullscreen used 12 rows until the first resize, a resize could push the prompt out of the inline region, and an open panel hid the newest text.
- Resizing the window erases the old inline frame instead of leaving pieces of it in the scrollback. Rows that the terminal has already moved out of the window stay, and so may a piece of the frame when the width changes several times in a moment.
- The status line said `working` while an approval question waited for the user.
- An answer from tmux that was late and came in two pieces was typed into the prompt, and Sanguine never asked for the size of the window again.
- A provider that reported an absurd number of tokens could end Sanguine.
- In Rex, a syllable of Hindi, Tamil or Thai counted as one column where the terminal takes two, so rows with such text ran over the edge.
- Quitting during a reply keeps what there is of it in the terminal, and names the prompts that no turn has taken.
- A line that Markdown takes for a link definition, such as `[Answer]: 42`, was missing from replies.
- Without a terminal, `sanguine` exited with 1 and no message. It now says that it needs one.
- A second `Enter` while an image was still loading from the clipboard replaced the prompt that waited for it.
- `Ctrl` shortcuts work on keyboard layouts without Latin letters, in terminals with the Kitty keyboard protocol.
- Tool output no longer replaces the notice line.
- The checkpoint before the first change of a turn went through ignored folders such as `node_modules` too. With 280,000 files in one, the tool call waited for half a minute.
- The `/rewind` preview and the diff of an edit were empty for files that are not UTF-8.
- `grep` and `find` on a single file left out its name. `grep` also said `(no matches)` for files that it had skipped. It now searches files that are not UTF-8, refuses a single file that is binary or over 2 MiB, and names the files that it left out of a folder because they are too large or unreadable, and the folders that it could not open.
- A first prompt that took up more than 75% of the context window was shortened before the model had read it. An automatic compaction now leaves alone what the model has not answered, and a briefing keeps both ends of a long prompt. If new tool results alone are too long for the window, the model gets the start of each and can read on in an artifact.
- A steer that an extension sends from `pre_compact`, `post_compact` or `pre_request` goes into the request being prepared. It used to start a turn of its own, and one sent from every `pre_request` never let the session stop.
- `/rewind` gives back all the prompts that the turn began with. It gave back only the first.
- A prompt stopped with `Esc` or by quitting while a `turn_start` hook runs no longer goes into the session. `Esc` puts it back into the input line.
- After a context overflow in the middle of a reply, the new reply is set apart from the first one. It went on in the same line, even inside a code block.
- When a reply broke off, the transcript showed a raw `TransportError` value. It now says what happened in a sentence.
- A prompt that an extension queued during `/compact` was lost, and `/compact` reported a failure when there was nothing to compact.
- An unknown setting in `config.toml`, a value of the wrong kind, a `base_url` that is no http or https address, or a model name that no model can have is an error that says where it is, without repeating what may be an API key. Most were skipped. Syntax errors have a line and a column, and `models refresh` stops at a broken config like the other commands.
- `sanguine doctor` and `sanguine interop inspect` printed escape codes from the files they read to the terminal, which let a repository hide its own entries.
- `sanguine models refresh` printed the program that `api_key_cmd` names, which is the key itself if somebody put it there, and the path of a server that it could not reach. A missing key or login now comes with the reason, such as the exit code of `api_key_cmd`.
- `sanguine interop inspect` shows only the host of an MCP address and the program of a stdio server, since the rest can have a key in it. A key variable written as `${NAME}` in `pi`'s `models.json` is found.
- `sanguine interop import` gave the same message for a missing source and a refused target. It now says what was in the way.
- A stdio MCP server gets at least 5 seconds to start, even if `timeoutMs` is shorter.

## v0.4.0-m3b (2026-12-23)

- **Three-tier reversible smart compaction (`packages/compaction/`, `packages/agent/compact.blood`):**
  - **Tier 0 lossless observation & image masking (55% `n_ctx`):** Preserves the newest 20% of `n_ctx`, diffs, user images, and the frozen `PromptPrefix` while offloading older bulky tool outputs (`>2 KiB`) and tool images to `ArtifactStore` via reversible `EntryKind.ObservationMask`. Never drops active turn reasoning inside a tool loop below `tier1_pct`.
  - **Tier 1 `pre_compact` hooks & structured `decision_model` extraction (75% `n_ctx`):** Awaited `pre_compact` hooks support `compact_hints` (`pinned_items` + `guidance`, merged across extensions) and `deny` vetoes. Snaps cut points strictly at valid turn/checkpoint boundaries and runs structured JSON extraction via configured `decision_model` (fail-closed on missing credentials, with OAuth refresh) or the active session model with zero `max_tokens` cap.
  - **Tier 2 reversible checkpoints, `recall_session`, `/compact` & updated `/context` HUD:** Appends `EntryKind.CompactionCheckpoint` + fresh `PromptPrefix` exposing parallel-safe `recall_session` (lossless keyword search & paged `around_id` verbatim expansion, capped at 32 KiB, omitting thinking/base64). Preserves verbatim user prompts chronologically via proportional water-filling (`4 KiB`–`32 KiB`), user images, and loaded skill reload hints; enforces a +10% growth brake after failure/veto/low gain; recovers once on provider context overflow; branching before a checkpoint via `/tree` restores full raw history.
- **Shadow-git checkpoints & transactional `/rewind` (`packages/tools/checkpoint*.blood`, `packages/tui/rewind.blood`):**
  - Automatic turn-start pre-mutation snapshots before the first approved mutating tool (or parallel wave with a mutating MCP tool), isolated in `~/.sanguine/checkpoints/<hash>.git` with byte-exact `$GIT_DIR/info/attributes`, GC-pinned refs, 10s exclusive `<shadow>.lock`, and nested git repo exclusion. Non-git directories fall back to content-addressed per-file backup blobs with delete-on-rewind manifests.
  - `/rewind [node_id]` overlay shows live `pkg/git` + `pkg/diff` unified diffs, supports `[1]` Conversation / `[2]` Files / `[3/Enter]` Both, appends `<context-update>` naming restored files on files-only rewinds, replays `extension_state`, restores the rewound turn's original prompt (not mid-turn steers), and atomically rolls back files + `active_leaf` + uncommitted tree entries on any file-restore or `sess.persist()` failure.
- **macOS clipboard image paste & multimodal user turns (`packages/tools/clipboard.blood`, `packages/tui/attachments.blood`):**
  - `Ctrl+V` and `/paste` read PNG/TIFF images from macOS `NSPasteboard` off the UI thread via argument-driven JXA (`0600` temp file, `<= 10 MiB` + magic validation, `ArtifactStore` persistence), rendering removable chips above the prompt (`/clear-images`).
  - `run_turn_live_blocks` and multimodal `InboxEvent` carry images across initial turns, mid-turn steers, follow-ups, and `Esc` take-back across Anthropic, OpenAI Chat, and OpenAI Responses.

## v0.3.0-m3a (2026-12-23)

- **Pre-stream transport retries (`packages/llm/retry.blood`, `packages/curl/curl.blood`):** Retries transient HTTP 408/429/5xx, network, timeout, and pre-output retryable SSE errors up to 5 attempts with exponential backoff + jitter, respecting `Retry-After` (seconds and RFC 9110 IMF-fixdate) and Gemini `RetryInfo.retryDelay`. Fails fast on non-retryable quota/billing/auth/invalid-request error codes and waits over 60 seconds, aborts waits promptly on `Esc`, and never retries after any output delta has streamed.
- **Prefix-free `read` & `read_artifact` (`packages/tools/fs_tools.blood`):** `read` now emits raw lines without `"N: "` prefixes; added `read_artifact` to page text artifacts and reload image artifacts safely.
- **Output-replacing `tool_result` hooks & post-hook spilling (`packages/ext/host.blood`, `packages/agent/tool_output.blood`):** `tool_result` hooks now run sequentially with full `{name, args, output, is_error}` (capped at 512 KiB when subscribed) before `>32 KiB` artifact spilling, supporting `replace_output` chaining and `fail_closed` output/diff withholding.
- **Scoped `bash` session approvals (`packages/agent/bash_approval.blood`):** Manual-mode `bash` session approvals scope either to the exact command line or to a metacharacter-free script's canonical path + SHA-256 hash (invalidated on any edit).
- **16-wide parallel tool waves & split host locks (`packages/agent/tool_calls.blood`, `packages/ext/mcp_conn.blood`, `packages/ext/host.blood`):** Consecutive parallel-safe calls (`read`, `grep`, `find`, `read_artifact`, `readOnlyHint` MCP tools after approval, and non-mutating `parallel_safe_tools` extension tools) run up to 16 concurrently in exact request order across per-server/per-extension mutexes and lock-free Streamable HTTP; TUI displays overlapping active tools.

### 2026-12-23: fixes after the M2 review

Extensions and MCP:

- Writing more than a pipe buffer to an extension (64 KB on macOS) no longer kills it. Before this, a healthy `fail_closed` guard denied every large `write`.
- Non-ASCII `stderr` from an extension can't crash Sanguine any more.
- `Esc` cancels extension tools, commands, and hooks, and stdio and HTTP MCP calls. It returns right away, tells the other side, and keeps the server or extension loaded. A call the extension hadn't received yet never runs, and prompts that an extension queues from cancelled work are dropped.
- A `fail_closed` guard that gives an unclear answer, such as `{}` or `{"action": "Deny"}`, denies the call. It used to allow it.
- Widgets and toasts appear while the tool that sent them is running, and `tool_renderer` widgets go away with their tool.
- All prompts an extension queues now run. Only the first did before, and after an `Esc` it was cancelled at once.
- State saved during `session_end` is kept.
- Quitting no longer waits for a stuck extension or MCP server, or for a model that is still thinking. `session_end` hooks get 5 seconds.
- Extensions start at the same time, so the slowest one sets the startup time. A slow one doesn't use up the time of the others.
- A stray `print`, an oversized reply, or `Esc` during a large write costs one call at most, not the extension.
- Two extensions with the same name produce a warning, and a `fail_closed` guard can't be replaced by one. Tool names from different extensions can't collide.
- Extensions get a `ui.event` of kind `dismiss` when the user closes their modal.
- An MCP server that has exited or dropped its HTTP session can be reconnected with `mcp_enable`, including servers that answer 400 instead of 404. An error that such a server sends for one call reaches the model and leaves the session alone.
- Replies over SSE can be as large as other MCP replies (16 MiB), so large screenshots arrive.
- `/reload` keeps unchanged MCP servers connected and reports servers that fail to start. `Esc` skips only what it is waiting for, so a stuck MCP server doesn't cost you your extensions.

Models:

- The system prompt and tool list are fixed for the life of a session. Skills, MCP tools, and mode changes are appended as messages, and survive a resume.
- A session killed during a tool call, or resumed at one with `/tree`, works again. Providers used to reject every later request. `--continue` opens the branch last chosen in `/tree`.
- Follow-ups that a failed turn didn't reach are run, not dropped. `-p` runs them too unless the turn failed, in which case it names them, and it can't hang when an extension queues many.
- `Esc` stops what was sent before it, prompts that are still waiting included, and nothing sent after it. What you typed and wasn't sent yet goes back to the input line. A tool whose hook or approval was still pending doesn't run. `Esc` also works during `/reload`, `/tree`, a trust approval, and `turn_end` hooks.
- Kimi and Z.ai get their reasoning back with each tool call, and Gemini its thought signatures. `replay_reasoning` turns this on for other providers.
- A session can move from any provider to Anthropic: tool call IDs that Anthropic would reject are rewritten.
- Saving appends to the session file. It used to write the whole file after every step.
- A session that is open in one Sanguine can't be opened in another. The two used to overwrite each other's turns.
- A malformed extension or MCP tool schema no longer breaks every request in the session.
- Local models whose chat template needs alternating roles work after a mode change or a loaded skill.
- `/model` no longer freezes the screen while `api_key_cmd` runs.
- Empty signed thinking blocks are replayed. Encrypted OpenAI reasoning is requested and replayed.
- `openai/*` models use the Responses API, also behind a `base_url` of your own. If your server only has Chat Completions, set `kind = "openai_chat"` for that provider.
- Codex models that OpenAI retired are replaced by `gpt-6.2-sol`, `gpt-6.3-astra`, `gpt-6.2-astra`, and `gpt-6.1-terra`.
- `:off` is refused for models that can't turn thinking off.
- Replies cut off by the output limit or the context window say so, and `-p` exits with status 1.
- Cached OpenAI tokens are counted once.
- A local provider sends its API key when it names one. Local means loopback, private, link-local, and Tailscale addresses, `.local` and `.lan` names, and names without a dot.

Safety:

- File tools refuse the credential stores of Sanguine, Codex, `pi`, Gemini CLI, and Antigravity CLI, including through symlinks and where a store is itself a symlink, and refuse pipes and devices. `AGENTS.md` and repository skills can't be symlinks out of the repository.
- Keys typed just as an approval or trust question appears go to the prompt. They used to answer it, as did shortcuts such as Ctrl+A and Ctrl+Y.
- Approval questions show the whole command, or say how many bytes are missing, and fit narrow terminals. They were cut at 160 bytes.
- `bash`, extensions, and MCP servers no longer inherit API key variables that the config or an MCP server names, even one that is disabled.
- Malformed URLs can't send a token to another host, and URLs in logs lose user info, query, and fragment, even when a password contains `#` or `?`.
- Repository trust also covers files outside `.sanguine/` that a manifest or MCP config runs, including `node .`, `npm run`, `make`, `cargo run`, `go run`, and `docker compose`, and an approval applies only to the hash that was shown.
- OAuth tokens go only to hosts listed in `allowed_hosts` and to servers on this machine. A provider without that list no longer matches every host, so add it to `[oauth.<name>]` for remote MCP servers. An MCP server whose `[oauth.<name>]` section is missing is refused.
- `write` keeps CRLF line endings.

`sanguine docs` and the built-in skill show the files in this repository, bundled by `scripts/bundle_docs.py`. The manifest key `capabilities`, which nothing read, is gone from the docs. Every source file is under 600 lines. The design document has the append-only context and the features adopted from Antigravity CLI.
