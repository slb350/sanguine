# Sanguine — Milestone 3.5 (Move to the Blood Libraries) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Status:** Planned. It starts when the revision of Milestone 3 is on `main`, and Milestone 3.75 ([Code Mode](../specs/2026-12-24-sanguine-milestone-3.75-code-mode-design.md)) starts after it.

**Goal:** Replace Sanguine's own HTTP transport, checkpoint engine and OAuth code with `blood-curl`, `blood-checkpoint` and `blood-login`, and test against recorded provider conversations with `blood-cassette`. About 5,800 lines of code leave the repository, the C shim among them. It ships as `v0.5.0-m3.5`.

**Architecture:** The two services that the agent sees stay as they are: `LlmTransport` in `packages/llm` and `CheckpointStore` in `packages/core`. Both packages have `caps: []` and can't list any of the libraries, so adapters go behind the services. A new package, `sanguine.net`, puts `LlmTransport` and the requests to MCP servers and for model lists over `http.Client`, and the function `main` provides that client from `curl`. `login` sends its own requests over the same client. `sanguine.tools` puts `CheckpointStore` over `checkpoint`. `sanguine.ext` and `sanguine.cli` call `login` directly. A second new package, `sanguine.recorded`, holds only tests. It records between `sanguine.net` and the client, and replays in the client's place.

**Tech Stack:** Blood `0.0.22`, which Task 1 pins in `workspace.blood`, the four libraries at release tags, system libcurl 7.80.0 or newer built on OpenSSL or LibreSSL, `git` 2.32 or newer, and `bandage` built from [its repository](https://github.com/anveld-dev/bandage), which has no releases.

**Spec:** [docs/superpowers/specs/2026-12-22-sanguine-design.md](../specs/2026-12-22-sanguine-design.md) (sections 5.2 and 5.3, Phase 3.5 in section 7) and [docs/libraries.md](../../libraries.md)

Line counts and file lists are from commit `b1d3000` of the revision of Milestone 3, as of December 24, which is not on `main`. Count again before each task.

## Entry Conditions

- [ ] The revision of Milestone 3 is merged.
- [x] A person has signed in with `sanguine auth login openai-codex`, using the code from before the move. Done on December 24, 2026: the sign-in, the exchange of the code and the refresh work, a token lasts ten days, every refresh replaces both tokens, and two processes that refresh at the same moment end with one valid login. If one of these fails later, the move is the cause.
- [ ] For each task, its library has a release tag in a public repository, and that release does what the table says. Try each point against the release. If one is missing, it goes into the library first.

| Library | What Sanguine relies on |
| --- | --- |
| `curl` | A POST reaches the server once at most, whatever happens to the connection. `Connection: close` gives a request a connection of its own. The age of a kept connection counts the time that the computer sleeps. |
| `cassette` | `Control.finish()` fails with the first request that nothing matched and says what differed. Redaction covers JSON fields inside `data:` lines, and a list of headers to keep drops all others, in requests and in answers. |
| `checkpoint` | A new process learns of a restore that was cut short (`unfinished`, `settle`). `undo` goes by the log of the restore and leaves later edits alone. Files can be excluded by name in every directory. `prune` asks for the ids to keep again for each store. Git gets an environment that the program chooses. |
| `login` | A refresh that has begun ends and is stored even if its scope is cancelled, and whoever waited for it in the same process shares its failure. Nothing is sent when the store can't be written. A token that a server refused can be renewed. `Store` is `shareable`. Requests to token endpoints carry `Connection: close`. |

## Global Constraints

- The tree is green after every commit: `blood pkg fetch`, `blood check`, `blood lint packages`, `bandage --fail-on error`, `blood test`. Without `packages`, `blood lint` also reports on the libraries.
- A commit that changes `docs/architecture.md`, `docs/extension-protocol.md` or `skills/sanguine/SKILL.md` includes the output of `python3 scripts/bundle_docs.py`, because a test compares the texts.
- `packages/core`, `packages/llm`, `packages/compaction`, `packages/agent` and `packages/interop` keep their manifests and capabilities.
- A test is deleted only when the library has one for the same behaviour, or when a step below names it. Compare by name and content before deleting, and list the pairs in the commit message.
- Old files are not migrated. `~/.sanguine/auth.json` gets a new format and `~/.sanguine/checkpoints` a new layout. Both are moved to the Trash by hand at the switch, and then everybody signs in again. An old `auth.json` that is still there is refused with its path in the message and never overwritten, by `auth login` too.
- API keys, tokens, passwords and proxy credentials never reach an error text, a log, a recording or a checkpoint.
- Work on the branch `m3.5`, with `/sized-review` before each commit. Before it is merged, tagged or pushed, the whole diff gets the two reviews that `AGENTS.md` asks for.

## Review Focus

1. A tool call or token request that is sent twice, and a login that is lost because Sanguine quits during a refresh: Tasks 3 and 6.
2. An old credential that a rewind puts back, or that gets copied into a checkpoint, in a repository that holds somebody's dotfiles: Task 5.
3. A recording that names an account, an organisation or a path of whoever made it: Task 4.
4. Blood's own TLS carrying a real key, because something provides one of `http`'s network clients: Task 7.
5. Behaviour that nobody tests any more, because its test went and the library has none: Tasks 3, 5 and 6.

## Packages After Milestone 3.5

```text
sanguine.core, sanguine.llm    same services and manifests, caps: []
sanguine.net       [NEW]       LlmTransport and Sanguine's HTTP requests over http.Client (deps: core, llm, http, curl)
sanguine.curl      [GONE]
sanguine.tools                 LiveCheckpoints over checkpoint; + checkpoint, - git
sanguine.auth                  only the lookup of keys, caps: []
sanguine.ext                   model keys and MCP logins over login; + sanguine.net, http, login, - sanguine.curl; curl for its tests
sanguine.tui                   + http, - sanguine.curl; sanguine.net for its tests
sanguine.cli                   provides the client, the stores and the adapters; + sanguine.net, http, curl, login, - sanguine.curl
sanguine.recorded  [NEW]       tests only: recorded provider conversations; core, llm, agent, net, http, cassette, curl
```

---

### Task 1: Toolchain Pin, Version Test & Upgrade Rules

No library yet. `packages/cli/version_tests.blood` fails as soon as `package.lock` contains a tag that isn't Blood's, so it changes first.

**Files:** `workspace.blood`, `packages/cli/version_tests.blood`, `packages/llm/openai_chat.blood`, `packages/llm/retry_parse.blood`, `README.md`, `AGENTS.md`

- [ ] **Step 1: Rewrite the version test.** It compares `BLOOD_VERSION` in `packages/core/version.blood` with `toolchain:` in `workspace.blood`. Blood refuses a lock file from another release by itself. See it fail before Step 2.
- [ ] **Step 2: Add `toolchain: "0.0.22"` to `workspace.blood`.** Any installed `blood` then switches to that release and downloads it if necessary. `package.lock` doesn't change. Release 0.0.22 refuses two functions on `main` at `3c7aad4`, in `packages/llm/openai_chat.blood` (line 269) and `packages/llm/retry_parse.blood` (line 131). Fix them here if the revision of Milestone 3 hasn't.
- [ ] **Step 3: README and AGENTS.md.** `blood pkg fetch` goes before `blood check` under "Build & Verify"; with an empty package cache the first command fails today. In `AGENTS.md`, `blood lint` becomes `blood lint packages`, and the rule on moving to another Blood release becomes the one in `docs/libraries.md`.

### Task 2: `packages/net` & Model Requests over blood-curl

`packages/curl` stays in use for everything else until Task 3. One program can link both. On December 24 a trial of Tasks 2 and 3 passed Sanguine's tests and held a conversation with a tool call with Anthropic, OpenAI, Google, Kimi, Z.ai, OpenRouter and the ChatGPT login.

**Files:**

- Create: `packages/net/package.blood`, `net.blood`, `system.blood` (`client_config`), `offline.blood` (`Offline`)
- Port: `packages/curl/curl_tests.blood`, `curl_failure_tests.blood` and `curl_reuse_tests.blood` to `packages/net/net_tests.blood`, `failure_tests.blood` and `reuse_tests.blood`. The originals and `headers_tests.blood` go with `packages/curl` in Task 3.
- Modify: `workspace.blood` (the three grants for `http`), `packages/cli/package.blood`, `packages/cli/main.blood`, `packages/cli/cli_tests.blood`, `package.lock`; for Step 5 `packages/llm/transport.blood`, `model.blood` and `config.blood`, `packages/compaction/send.blood` and `packages/cli/config_load.blood`

**Interfaces:**

- Consumes: `http.Client`, `http.ClientRequest`, `curl.Config`, `curl.Proxy`
- Produces (`sanguine.net`):
  - `pub layer Live: sanguine.llm.LlmTransport needs { http.Client, std.tasks.Tasks }`
  - `pub struct Reply { status: u16, headers: http.ClientHeaders, body: str }` with `Reply.is_success`
  - `pub fn fetch_json(url, headers, timeout_ms, cancel) -> str`
  - `pub fn post(url, headers, body, timeout_ms, cancel)` for notices, which may be repeated and whose answer nobody needs
  - `pub fn post_until(url, headers, body, timeout_ms, can_repeat, cancel, enough) -> Reply`
  - `pub fn post_to_the_end(url, headers, body, timeout_ms) -> Reply needs { http.Client }`
  - `pub fn cancelled_by(token, work)`, which ends `work` when the `CancelToken` fires. Task 6 uses it for `login.token`.
  - `pub fn client_config(move proxy: curl.Proxy) -> curl.Config`, the one place that sets the client up: `allow_http` and `allow_private_ips` on for local model servers, `max_idle: 8`, user agent `sanguine/<version>`
  - `pub layer Offline: http.Client`, which refuses every request, for tests that need the service only for a signature

- [ ] **Step 1: Port the tests.** Servers and assertions stay, `provide` and a few names change. Two tests go. "a connection that a new one takes the place of is closed" is about the bookkeeping of the C pool. "HttpResponse Show redacts body so OAuth tokens never leak into logs" has nothing left to test: `Reply` has no `Show`, and Blood refuses to derive one, because `http.ClientHeaders` has none.
- [ ] **Step 2: Write two failing tests.**
  - A slow upload: with a limit of 1 s, an 8 MB request that the server takes 3 s to read is answered, and a small request that the server reads and never answers is given up within 5 s.
  - Error texts: with a password in the URL, a key in a header and a password in the proxy's URL, the text of a failed request contains none of them.
- [ ] **Step 3: Implement `sanguine.net`.**
  - `http.Client` listens to the scope around it and knows no `CancelToken`. `cancelled_by` runs the request in a scope with a task that looks at the token every 25 ms and cancels the scope. Waiting for the token in a `race` hangs as long as the token is silent.
  - Set all four limits of `http.ClientTimeout` for every request, because the defaults end every answer after 60 s. `connect_ms` is 15 s and `total_ms` the caller's `timeout_ms`. `headers_ms` and `idle_ms` are the `idle_timeout_ms` of a model request, and 0, which means no limit, for all others.
  - Where `headers_ms` isn't 0, add one second for every 32 KB of body. It counts the upload and the wait for the answer together, while today's transport takes an upload that makes progress for a sign of life. Several screenshots over a slow line would otherwise time out and be sent five times.
  - In `Live` and `fetch_json`, a status from 300 up is `TransportError.HttpStatus` with at most 64 KiB of the body, also when that body stalls. `post_until` and `post_to_the_end` return every status in the `Reply`, because MCP acts on 400, 401 and 404 and the message about a failed token request names the status.
  - Read whole responses with `open` and `read_body` up to 16 MiB. `execute` can't stop early, which `post_until` has to.
  - Make error texts from the `kind` of an `http.ClientError` alone, and say "invalid URL" without the text. The error prints the URL as given, passwords included.
  - The kind also decides about retries: a refused URL or header and a certificate that isn't accepted are `Misconfigured`, a limit that ran out is `Timeout`, a cancelled scope is `Cancelled`, and everything else is `Network`.
  - Set `Connection: close` where `can_repeat` is false.
- [ ] **Step 4: Provide it in `main`.** `curl.Native` goes in the outer `provide`, `curl.ClientWith(sanguine.net.client_config(curl.Proxy.from_env()))` and `sanguine.net.Live` in the inner one. They can't be wrapped in a bundle, because `curl.ClientWith` takes an argument, which Blood doesn't allow there. The layer must not choose the client itself, or no recording can go in between. The end-to-end test in `cli_tests.blood` does the same.
- [ ] **Step 5: OpenCode Go, tests first.** This subscription works with an API key in any coding agent that sends [its own user agent and a stable session id](https://opencode.ai/docs/console/go/#where-can-i-use-it). Without the header `x-opencode-session` it answers 400 `MissingSessionID`.
  - `ChatRequest` gets the id of the session, for the requests that compact it as well. `ModelSpec` and `[providers.<name>]` get `session_header`, and `build_stream_request` sends the id under that name.
  - The provider `opencode-go` takes its key from `OPENCODE_API_KEY` and has one built-in model, `glm-5.4`. `sanguine models refresh` adds the others from `https://opencode.ai/inference/go/v1/models`, which needs no key and gives each model's limits, reasoning levels and API with its address. A model whose API Sanguine doesn't speak is left out.
  - On December 24 the server accepted requests with that header as Chat Completions, Responses and Anthropic Messages. Nobody has tested an answer yet.

### Task 3: All Other Requests over blood-curl, and the End of the C Shim

`CurlSys` runs through the `needs` of `packages/ext`, `packages/tui` and `packages/cli` (44 lines in 15 files), so the callers move in one commit.

**Files:**

- Modify: `packages/ext/mcp_http.blood` (`send_cancel_notices`, `mcp_http_initialized`, `post_for_reply`), `packages/ext/credentials.blood` (`request_oauth_token`), `packages/ext/mcp_auth.blood` (`check_http_credentials`), `packages/cli/config_load.blood` (`refresh_local_providers`, `run_models_refresh`, `build_doctor_report`), and every file that `rg CurlSys packages` finds
- Create: `packages/ext/quit_refresh_tests.blood`
- Delete: `packages/curl`

- [ ] **Step 1: Write the test for quitting during a refresh.** Cancel the scope around `resolve_model_key` for a model with an expired login while the token server takes its time; the new refresh token is in the store afterwards. It passes on the old code and fails with an ordinary request over the library, because quitting cancels the scope of the worker and the server has replaced the old refresh token by then. The user would be signed out. The test stays as it is in Task 6.
- [ ] **Step 2: Move the callers.** `needs { sanguine.curl.CurlSys }` becomes `needs { http.Client }`. Token requests use `post_to_the_end`, which sends its request inside a `defer`, where cancellation from outside doesn't reach:

  ```blood
  let got: Option<Result<Reply, sanguine.llm.TransportError>> = .None
  {
      defer got = .Some(try read_reply(request, false, { _, _ => false }))
  }
  ```

  `read_reply` is the private function under `post_until` that sends one request and reads its answer, and `false` says that a status from 300 up is no error here. Nothing in it may wait on `std.tasks`, as the task that looks at the token does: such a wait is cut short in a `defer` too.
- [ ] **Step 3: Move the tests.** Of the 32 test files that name `CurlSys`, 8 send real HTTP and get `curl.Native, curl.ClientWith(sanguine.net.client_config(curl.Proxy.none()))`, 22 only fill a gap and get `sanguine.net.Offline`, and 2 are helpers. The 23 files that use only `LlmTransport.Stub` don't change.
- [ ] **Step 4: Test what is sent once.** A tool call after another request to the same MCP server arrives once, on a new connection, and fails when the server hangs up without an answer. The same holds for a token request.
- [ ] **Step 5: Name what the library refuses, tests first.** `check_http_credentials` says that a user name and password in a URL belong in `headers`. It also names `Host`, `Content-Length`, `Transfer-Encoding`, and a `Connection` that lists one of these three or isn't a list of names, if `mcp.json` sets one of them. It does so when the server is connected; otherwise the user only reads that a request failed. A user name and password in a `base_url` of `config.toml`, which work today, are refused when the file is loaded, with a pointer to `api_key_env`.
- [ ] **Step 6: Delete `packages/curl`** and take it out of the manifests. `doctor` prints `curl.version()` in place of its fixed text.
- [ ] **Step 7: Documents.**
  - "Connections" in `docs/architecture.md`: connections are kept for 90 seconds, a POST that a dying connection may have delivered fails, while a GET is sent again on a new connection, and `stream_with_retry` repeats model requests with its usual notice.
  - Items 1 and 3 of "Security & Safety Guarantees" there, which name `sanguine_curl.c` as the only C code and `CurlTransfer` as a linear type.
  - `AGENTS.md`: the repository has no C, and all HTTP goes through the `http.Client` that the function `main` provides.
  - The security note, the prerequisites and the package tree under "Workspace Architecture" in `README.md`, and section 5.2 of the design.

### Task 4: Recorded Provider Conversations with blood-cassette

Section 5.2 of the design promises tests on recorded transcripts, and none were ever made. All fixtures in `packages/llm` are written by hand. `LlmTransport.Stub` (80 uses in 31 files) and the loopback servers stay, because a recording has no faults, delays or invented answers.

**Files:** Create `packages/recorded/package.blood`, `recorded_tests.blood`, `recordings_tests.blood` and `recordings/*.json`; modify `package.lock`, `AGENTS.md` and the design

- [ ] **Step 1: The package.** `caps: []`, everything under `test_deps`, `test_caps: [.Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler]`. It needs `ffi: Ffi {}` for the client that records.
- [ ] **Step 2: The harness.** `SANGUINE_RECORD=<name>` picks `cassette.Record` over `curl.ClientWith` for that recording, and everything else replays. Never use `cassette.Auto`: a mistyped file name would send a paid request from an ordinary `blood test`.
  - Turns start from `AgentSession.new` in `/w` with `std.sys.MemFs`, without AGENTS.md, skills or MCP servers, and with a `ToolRunner` that has one `read` tool whose description belongs to the test. Then two runs send the same bytes, and a change to Sanguine's own tool texts doesn't make the recordings useless.
  - `cassette.Replay` goes in the outer `provide` with `std.sys.SystemFs`, `std.sys.MemFs` in the inner one, so the library reads its file while the turn sees an empty file system.
  - Compare the headers `anthropic-version`, `Accept`, `Content-Type`, `originator`, `HTTP-Referer` and `X-Title` as well. `keep_headers` holds these six and the response headers that Sanguine reads from a provider: `Retry-After`, `Retry-After-Ms`, `X-RateLimit-Reset` and `X-Should-Retry`. No other header is written, of requests or of answers.
  - Replace `signature`, `encrypted_content` and `thought_signature` with a placeholder. Nobody can check what these contain, and replay still proves that they are sent back. Replace `request_id` as well, which Anthropic puts into the body of every error.
  - While recording, the key comes from the variable in the model's `api_key_env`, and it goes into the `secrets` of the redaction too, so that a file that still contains it isn't written. While replaying it is a made-up text.
- [ ] **Step 3: The first recording.** A refusal by Anthropic for a made-up key needs no account and exercises recording, redaction, replay and `HttpStatus`.
- [ ] **Step 4: A test over all files in `recordings/`.** It fails on `/Users/`, `/home/`, an e-mail address, a header outside `keep_headers`, and the known beginnings of keys and ids such as `sk-`, `AIza`, `req_`, `wrkspc_` and `org-`.
- [ ] **Step 5: One conversation and one refusal per provider, a commit each.** The prompt is "Work out in your head how many days there are from March 3 to July 19 of the same year. Only then read notes.txt with the read tool. Answer with that number of days plus the number of fruits in the file.", and `notes.txt` says "one apple" and "two pears". With an easier question Claude and GLM answer without reasoning. On December 24 these gave reasoning, one `read` call and an answer in the second request:
  - `anthropic/claude-haiku-5-5:high`, `openai/gpt-5.6-luna:low`, `google/gemini-4-hydrogen:low`, `kimi-coding/k3.1-pro:low`, `zai/glm-5.4:high`, `openrouter/anthropic/claude-opus-5-6:high`

  To them come `opencode-go/glm-5.4` from Task 2, and MiniMax with `MiniMax-M4`, which nobody has tried yet. `minimax-m2.5`, the only MiniMax model in the registry on that day, was retired on November 18, 2026.
  - Each test calls `Control.finish()` right after the turn and prints its error with `std.test.fail_msg`, because `?` shows only the type and a failed assertion would hide it. The assertions come after that and are the same while recording and while replaying: reasoning in the first answer (`.Thinking`, or a `ProviderItem` with Gemini), one `read` call, some final text, the stop reason, and a usage above zero. The number in the answer is no assertion, since one of the models got it wrong.
  - OpenRouter sends the signature of Claude's reasoning in `reasoning_details` and takes it back on the assistant message. Sanguine dropped it on December 24. If it still does, fix that first, with this recording as the test.
  - This step needs an API key for each provider and a person who reads every file before it is committed. A provider for which nobody has a key gets only the refusal, which needs none. Never record with a personal login. The endpoints of Kimi, Z.ai and OpenCode Go are coding plans, so recording there uses up that plan.
- [ ] **Step 6: Prove that they catch something.** Setting `replay_reasoning: false` for `glm-5.4`, or dropping `.Thinking` blocks in `packages/agent/prompt.blood`, makes the recorded test of that provider fail with a message that shows the difference.
- [ ] **Step 7: Documents.** `AGENTS.md` gets the command that makes a recording and says when one is needed: after a change to `default_base_prompt`, to the text of `call_tool` or to the registry entry of a recorded model, the recordings that contain it no longer match and are made again with that provider's key. The rules go there too: no `cassette.Auto`, no personal login, and a person reads each file. In sections 5.2 and 6 of the design, the Stub supplies invented answers and faults, and `cassette.Replay` the recorded transcripts.

### Task 5: Checkpoints from blood-checkpoint

`packages/tools/checkpoint*.blood` is 23 files with 4,171 lines and 32 test files with 203 tests. `CheckpointStore`, `packages/agent` and `packages/tui` stay, except for the prefix in Step 5.

**Files:**

- Create: `packages/tools/open_sessions.blood`, and `packages/tools/library_checkpoints.blood` with its tests, which Step 5 renames
- Modify: `packages/cli/paths.blood` (`checkpoint_setup`), `packages/cli/run.blood` (`prepare_run`, `run_interactive`), `packages/cli/rewind_cut_tests.blood` and `rewind_real_tests.blood`, `packages/core/protected.blood` and `checkpoints.blood`, `packages/tools/fs_tools.blood`, `clipboard_reader_tests.blood` and `checkpoint_testing_tests.blood`, the tests that spell out `nogit:`, `packages/tools/package.blood`, `workspace.blood`, `package.lock`, `README.md`, `docs/architecture.md`
- Delete: the 23 engine files with their tests, `packages/core/protected_scan.blood`

- [ ] **Step 1: Take out what other code uses.** `remove_best_effort` moves to `fs_tools.blood`. `oids_of_open_sessions`, `is_held`, `is_recent` and `names_in` move to `open_sessions.blood`, with `stamp_of`, `io_err` and `ckpt_err`, which they call. `clipboard_reader_tests.blood` gets its own `change_mode` and `base64_bytes`. `assert_proc_ok` and `names_at` stay in `checkpoint_testing_tests.blood`, which loses the rest in Step 5.
- [ ] **Step 2: Write the adapter beside the engine, tests first,** through `CheckpointStore` and the real library: the layer `LibraryCheckpoints` in `library_checkpoints.blood`. The engine has the name `LiveCheckpoints` until Step 5.
  - It decides whether a call needs a checkpoint: the first one of a turn in git, every file that `write` or `edit` names outside git.
  - It maps errors: nothing to save to `.None`, a file that can't be saved to `ThisCallOnly`, changed files to `Outdated`, incomplete to `HalfDone`, the rest to `Failed`. Outside git every other error of `take` is `ThisCallOnly` too, a busy store included, because it concerns only the files that this call names. After a `Failed` the turn gets no checkpoint any more.
  - It writes the sentences for `dirs`, `left` and `skipped`, which the library returns as structs. The log of a restore travels as the text in `RestoreResult.undo`.
  - As long as the session lists a checkpoint from outside git, every file that `write` or `edit` names in a repository made since then goes there too, in every call of a turn: `take` with `extend` set to the last such id. If that fails, the turn still has its own checkpoint.
- [ ] **Step 3: Configure it.** This step and the next are one commit, because `packages/cli` hands what `checkpoint_setup` returns to the old engine until then. `checkpoint_setup` returns the library's `Config`: the store, `~/.sanguine` in `exclude`, the names of credential files in `exclude_names`, `checkpoint.user_excludes_from_env()`, and the environment without API keys. The names are `CREDENTIAL_FILES` and `TRUST_FILE` in `packages/core/protected.blood`, both private today, so one public function there returns them together. No checkpoint test covers the list of trusted repositories. A new one rewinds in a repository with `.sanguine/trusted-repos.json`, which has to stay as it is.
- [ ] **Step 4: Switch `packages/cli`.**
  - `prepare_run` calls the free function `checkpoint.unfinished`, which needs no store, and leaves out what a session open elsewhere lists.
  - `run_interactive` provides the store and the adapter. Beside the session it runs `tend_checkpoints`, which moves to `open_sessions.blood`: `prune`, then up to ten more calls a minute apart for stores that were in use, and all of it again as long as the session lasts. The `keep` of `prune` answers with `oids_of_open_sessions` and the session's own checkpoints, or with `.None` if the file of a session can't be read.
  - `run_print` keeps `CheckpointStore.Noop`. Then move `~/.sanguine/checkpoints` to the Trash, build, and run `scripts/check_terminal.py`.
- [ ] **Step 5: Delete the engine,** and give the adapter its name and file: `LiveCheckpoints` in `checkpoint.blood`, tested in `checkpoint_tests.blood`.
  - In the same commit remove the dependency `git` from `packages/tools` and add `Grant { via: ["checkpoint", "git"], caps: [.Env, .Fs] }` to `workspace.blood`. Blood refuses either change without the other.
  - `NOGIT_OID_PREFIX` in `packages/core/checkpoints.blood` becomes `files:`, which is how the library's ids from outside git begin, and the tests that spell out `nogit:` go by the constant. With the old value `checkpoint_label` cuts every such id down to the same few characters, and `/rewind <label>` opens the newest one, whichever was meant. The words on an empty plan id in that file go as well: the library takes only the plan of a preview, so `rewind_cut_tests.blood` makes a preview first.
  - These tests stay, rewritten for the adapter: three on credential files (`checkpoint_skipped_tests.blood`), five on open sessions (`checkpoint_sessions_tests.blood`), the files that `write` and `edit` name, a file beyond the directory that spoils only its own call, and both on `git init` (`checkpoint_nogit_tests.blood`), two on `~/.sanguine` (`checkpoint_place_tests.blood`), two on the clean-up beside a session, one with a session that is opened meanwhile and one that stops with its session (`checkpoint_tend_tests.blood`), the one on restores that an open session lists (`checkpoint_unfinished_tests.blood`), and `packages/cli/rewind_cut_tests.blood` and `rewind_real_tests.blood`.
- [ ] **Step 6: Documents.** "What a checkpoint holds" and "What a restore may do" in `docs/architecture.md` describe the library from now on and belong in its `docs/design.md`. What stays is when a turn gets a checkpoint, the adapter, credential files, the clean-up and `/rewind`. `README.md` no longer names `pkg/git` among the packages that Sanguine is built on directly, and its prerequisites name `git` 2.32 or newer.

### Task 6: Sign-In & Token Refresh from blood-login

It needs the `http.Client` of Task 3. About 800 lines go: `oauth.blood` (250), `store.blood` (359), `mcp_login.blood` (111) and parts of `credentials.blood` and `runtime.blood`.

**Files:** every file that `rg 'sanguine\.auth\.(AuthStore|OAuth)|auth_store_path|resolve_model_key|key_at_hand' packages` finds, among them `mcp.blood`, `mcp_conn.blood` and `mcp_auth.blood` in `packages/ext`, `run.blood` and `runtime.blood` in `packages/cli`, and `start.blood`, `turn.blood` and `worker.blood` in `packages/tui`; `packages/auth/oauth.blood` and `store.blood`, `packages/ext/mcp_http.blood`, `packages/cli/main.blood`, `packages/core/protected.blood`, `packages/tools/protected_tests.blood`, the manifests of `packages/auth`, `packages/ext` and `packages/cli`, `package.lock`, `docs/architecture.md`; create `packages/cli/auth_command_tests.blood`

- [ ] **Step 1: Test the old commands first.** `auth login`, `auth status` and `auth logout` against a scripted provider, the logout also for a login whose `[oauth.<name>]` section is gone and by the alias `codex`. Today only the parsing of their arguments has tests.
- [ ] **Step 2: Protect temporary files.** `std.sys.Fs.write` leaves `~/.sanguine/.auth.json.blood-tmp-<pid>-<n>` behind if Sanguine dies during a write, and `protected_reason` in `packages/core/protected.blood` lets the file tools read it. Skip this step if the revision of Milestone 3 has fixed it.
- [ ] **Step 3: The store.** `load_token`, `list_providers`, `change_store`, `save_token_locked` and `remove_token_locked` go through `login.FileStore`, each with the path it is given. `packages/auth` lists `login` from here to Step 7. Callers change at most in their `needs`, otherwise only the format of the file does. The library's README names the lock and temporary files that it puts beside the store. `protected_reason` has to refuse each of them, with a case in `protected_tests.blood`, whether Step 2 was skipped or not.
- [ ] **Step 4: Signing in and out.**
  - `oauth_profile_for` in `packages/ext/credentials.blood` makes a `login.Provider` from the `[oauth.<name>]` section, or else the one for ChatGPT that the library's README shows, with the ports 1455 and 1457 and four codes in `login_needed`: `invalid_grant`, `refresh_token_expired`, `refresh_token_reused` and `refresh_token_invalidated`. With the default, `invalid_grant` alone, Sanguine would send a used-up login again with every prompt and never ask for a new one. Signing in and refreshing both go through this function; today signing in ignores an `[oauth.openai-codex]` section. `allowed_hosts` has no field in `login.Provider` and stays beside it for `check_http_credentials`.
  - `run_auth_login` goes through `login.Attempt`, which opens nothing, prints nothing and saves nothing. The command opens the address with `login.Browser`, shows it, reads a pasted one from the terminal for `redeem` while `wait` runs in another task, and calls `Store.save`. The test provides a `login.Browser` that follows the redirect itself.
  - `run_auth_status` uses `Store.list` and `run_auth_logout` uses `Store.remove`. Nothing is revoked, as today. `login.logout` wants a `Provider`, which a login without a section doesn't have, and nobody knows whether revoking one ChatGPT login also ends those of Codex and pi, which use the same client id.
  - Delete PKCE, the callback listener and `callback_tests.blood`.
- [ ] **Step 5: Model keys.** `main` provides one `login.FileStore`. `resolve_model_key` calls `login.token` inside `sanguine.net.cancelled_by`, which ends the wait when the `Esc` token fires, and `key_at_hand` reads the store. First rename the local variables `login` in `no_credentials` and `key_at_hand`, because they hide the library. `chatgpt-account-id` stays in `packages/llm`, which reads it from the access token.
- [ ] **Step 6: MCP servers.** `renewed_auth` uses `login.token`, and `login.renew` after a 401. `mcp_http_rpc` keeps its order: token, request, one renewal and one repeat. `login.Authorized` doesn't fit, because it can't say whether a cancelled call was ever sent. `check_http_credentials` keeps its checks of `allowed_hosts`, plain HTTP and the ChatGPT login, none of which the library makes. A refreshed login that can't be saved is no longer used until Sanguine quits, because the library sends nothing when the store can't be written. The test for it in `mcp_login_tests.blood` becomes one that the token server gets no request and the user reads which file can't be written.
- [ ] **Step 7: Clean up.** Delete what is left of `oauth.blood`, `store.blood`, `mcp_login.blood` and `store_tests.blood`, the eight tests in `auth_tests.blood` that are about them, and `post_to_the_end` if nothing uses it any more. `packages/auth` then has `caps: []`, and the `Dep`s for it in `packages/ext`, `packages/tui` and `packages/cli` lose theirs, which no tool asks for. Change "Lock hierarchy" in `docs/architecture.md`.
  - These tests stay, rewritten for the library: all five in `mcp_refresh_tests.blood`, "a call whose login was refused uses a newer one, whatever refreshes failed meanwhile" and "a slow refresh holds up nobody who uses another login" (`mcp_login_tests.blood`), the one on parallel 401s (`parallel_tests.blood`), "OAuth tokens go only to hosts the provider lists" (`trust_tests.blood`), the one on a store that can't be written (`print_toast_tests.blood`), the three in `auth_tests.blood` on keys, commands and the words of an error, and `quit_refresh_tests.blood` from Task 3.

### Task 7: TLS Boundary, Documents & Release Gate (`v0.5.0-m3.5`)

- [ ] **Step 1: `bandage.toml`.** A `[[boundary]]` with `from = "sanguine"` and `deny = ["http.Client.Live", "http.Client.Host", "http.Client.Reactor", "http.ClientFetch"]`. Check that `bandage --fail-on error` fails when `packages/net` provides any one of the four. Without the boundary only a review would notice, because these clients compile and work. `bandage` skips tests, among them the one that records with real keys, and sees names of `http` only in packages that list it. The search under Acceptance covers both.
- [ ] **Step 2: Documents.** The package tree, the roadmap and the sentence on `pkg/git` in `README.md`, the package overview in `docs/architecture.md`, sections 3, 4, 5.1, 5.2, 5.3, 6 and 8 of the design, `skills/sanguine/SKILL.md`, `docs/libraries.md`, `CHANGELOG.md` with `VERSION` in `packages/core/version.blood`, then `python3 scripts/bundle_docs.py`. In `AGENTS.md` the line on Milestone 3.5 becomes a standing rule: what a library does is changed in its own repository, gets a release, and comes in with its tag (`docs/libraries.md`).
- [ ] **Step 3: Everything once more,** on macOS, and on Linux in a container with `git` and what `README.md` names under Prerequisites, with `python3 scripts/check_terminal.py`, and the checks below.
- [ ] **Step 4: The two reviews** that `AGENTS.md` asks for, over the whole branch. Fix every confirmed finding with a failing test first.
- [ ] **Step 5: Merge, tag `v0.5.0-m3.5`, push.**

## Acceptance

The repository:

- [ ] In a fresh clone with an empty home directory, an empty package cache and no GitHub account, `blood pkg fetch`, `blood check`, `blood test` and `blood build sanguine.cli.main -o target/sanguine` succeed.
- [ ] There is no `.c` or `.h` file.
- [ ] Each of these searches finds nothing:

  ```sh
  rg 'sanguine[._]curl|CurlSys|CurlTransfer|refs/sanguine|sanguine-tmp|unfinished\.json' packages
  rg 'http\.(Client\.(Live|Host|Reactor)|ClientFetch)' packages
  rg '\b(http|curl|cassette|checkpoint|login)\.[A-Za-z]' packages/core packages/llm
  rg 'code_verifier|with_lock|accept_nonblocking' packages/auth packages/ext packages/cli -g '!*_tests.blood' -g '!trust.blood'
  ```

  `packages/ext/trust.blood` keeps the lock for its list of trusted repositories. The third search is there because Blood lets a package use `http.Client` without listing `http`.
- [ ] `packages/core` and `packages/llm` still say `caps: []`. Every `Dep` of one library has the same tag, and `package.lock` marks `cassette` as `test_only: true`.
- [ ] `blood test` passes without a network and without a provider key in the environment.

By hand, in a terminal:

- [ ] A prompt and `sanguine models refresh` work against a model server on localhost and one in the local network over plain HTTP, the first also with `http_proxy` set to a port where nobody listens.
- [ ] The conversation of Task 4 works with every provider for which somebody has a key, and with the ChatGPT login.
- [ ] After a prompt the Mac sleeps for five minutes, and the next prompt starts at once.
- [ ] `Esc` ends a model request and an MCP call within 250 ms, and `Ctrl+C` ends `sanguine models refresh` as fast, also during a name lookup.
- [ ] After `kill -9` in the middle of a rewind, the next start in that repository says so, and `/rewind` brings back the state from before. A session that began outside git and ran `git init` can still go back to its first checkpoint.
- [ ] In a repository with `.codex/auth.json` and a copy `.codex/auth.json.bak`, the status line names both as left out, `git ls-tree -r` in the store shows neither, and a rewind leaves both alone.
- [ ] While another Sanguine works on the store, the first change of a turn waits for its checkpoint, and `Esc` ends the wait.
- [ ] `sanguine auth login openai-codex` opens the browser and signs in. Over SSH, pasting the address does.
- [ ] Against a scripted token server, never the real one: two `sanguine -p` started together with an expired login cause one refresh, and both get an answer. With `~/.sanguine` read-only, that server gets no request and the message names the file.

## What Milestone 4 Needs from the Libraries

- Children in git worktrees that start from the parent's uncommitted work need a checkpoint written into a new directory, and the store of a worktree has to go when the worktree does. `export` and `forget` are the first two items on blood-checkpoint's roadmap.
- The design has to say where worktrees go. Checkpoints inside a worktree below `~/.sanguine` don't happen, because that directory is excluded. Inside the repository, each checkpoint of the parent reports every worktree as a repository of its own, unless git ignores the place. Files that git ignores, such as `.env`, are in no checkpoint and will be missing in a worktree.
- A child that is killed between the answer of a token server and the write loses the login for every session. The parent calls `login.token` for each provider before it starts children.
- A child has nobody to ask. `LoginNeeded` with the account's name has to reach the last event of `--json` and `--rpc`.
- The Gemini adapter sends its key as `x-goog-api-key`. `is_sensitive_header` in `packages/llm/transport.blood` has to know that name first. It replaces the recording of Gemini over Chat Completions with one of its own. OpenCode Go serves Gemini's native API too, at `https://opencode.ai/inference/go/google/v1beta`.
