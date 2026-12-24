# Sanguine: Milestone 3.75 (Code Mode) Design

**Status:** Designed, not planned in tasks. It starts when Milestone 3.5 is on `main`, and Milestone 4 starts after it. It ships as `v0.6.0-m3.75`.

**Parent design:** [2026-12-22-sanguine-design.md](2026-12-22-sanguine-design.md), sections 5.1 to 5.5 and Phase 3.75 in section 7.

Statements about today's code are for commit `3c7aad4`. Milestone 3.5 moves some of it, so look up the functions by name.

## Intent

The model gets a tool, `execute`, that runs a JavaScript program. The program calls Sanguine's other tools as functions, and only what it returns goes into the context. That saves tokens in two places: large MCP servers no longer put every schema into the context, and results that are only an intermediate step never reach the model.

The engine is the Blood port of [psychoscript](https://github.com/anomalyco/psychoscript) (package `ps`), which its authors keep in `blood/` of the same repository. Sanguine doesn't write its own.

## What to Expect From It

| What | Estimated tokens |
| --- | --- |
| All 11 tool definitions in the first request today | 763 |
| The definition of `execute`, in every session with Code Mode | up to 700 more |
| Enabling the MCP server `cua-driver` (63 tools) today: names, descriptions, and schemas in the `ContextUpdate` | 36,380 |
| The same: the result of `mcp_enable`, which repeats names and descriptions. Step 1 of the work removes this without Code Mode. | 14,530 |

These are Sanguine's own estimates (bytes / 4, plus 16 per tool in the first row). For definitions the saving is all in MCP. A session without a large server starts with a larger request than today and has to win that back with smaller results, which nobody has measured yet.

Whether tasks get cheaper is open:

- OpenCode reports about 18% fewer tokens read at the same pass rate, on 113 repository tasks with three open models. All its tools ran through scripts in that test, which neither its releases nor this design do.
- An [independent study](https://arxiv.org/abs/2612.15434) of six models found lower cost for two of them, on one of its two test suites. One model solved 46 of 62 runs instead of 60. With the prompt cache counted, the savings of three models could no longer be told from zero. That study offered only the code tool, without direct ones.

So Code Mode is switched per model, after a trial (see "Trial").

## Goals

- A script can call every tool that the model can, apart from a short list of exceptions.
- Every call from a script goes through the same hooks, approvals, checkpoints, and limits as a direct call, under its real name.
- A script can't crash, freeze, or fill the memory of Sanguine. `Esc` ends it at once.
- Large MCP servers cost one line in the context until a script looks something up.
- After a script fails or is cancelled, the model knows which calls changed something.

## Non-Goals

- Replacing the direct tools. `read`, `edit`, `bash`, and the others stay in the tool list, because single calls are cheaper that way. pi and the released OpenCode do the same.
- Running `pi` or OpenCode extensions. The engine runs the model's scripts and nothing else. Extensions stay separate processes, as the main design decided, and the engine has no C code.
- Suspending scripts and resuming them after a restart, variables that outlive a script, background scripts, and scripts on a schedule.
- `fetch`, file access, imports, and timers inside scripts. They would go around hooks, approvals, and the protected files. Scripts have tools for that.
- Sending the script as raw text to providers that allow it. The trial shows whether escaping in JSON is a problem for a model we use.

## Approaches Considered

1. The Blood port in a child process, driven by the turn loop. Chosen.
2. The Blood port inside Sanguine's process. Less code, and a few milliseconds faster per script. But `const o = { get a() { return this.a } }; return o.a` overflows the stack and ends the process, and Blood can't catch that. Some loops also run far past the engine's own time limit.
3. Tools as a synchronous `ps.Host` layer, the engine's documented API. It runs the calls of a `Promise.all` one after another, and a layer can't hold the mutable session that approvals and checkpoints need.
4. A small interpreter of our own. The port has about 100,000 lines, tests included. Models write ordinary JavaScript, so a small subset would fail on scripts that they expect to work.

## What Has Been Tried

- The turn loop, on Blood 0.0.19 with the engine in the same process and stand-ins for the tools, the approvals, the checkpoint store, and the model. The calls of a script went through the unchanged `run_tool_batch`: four reads overlapped, a write passed the approval gate and the checkpoint store, one hook replaced a result and another refused a call, and `Esc` ended the script.
- The child process, on Blood 0.0.22 with a parent in Blood that uses unmodified copies of `rpc_transport.blood` and `rpc_frames.blood`. Calls in several rounds, `Promise.race`, and two scripts at the same time gave the right results. A script that crashed the engine took only the child with it, and an endless loop ended at the time limit. A script took 4 to 8 ms from start to result, on a busy machine.
- Two safeguards in the child: a clock that stands still while a tool runs, and a task that ends the process when its input closes, even while the engine computes (14 ms).

Not tried: the turn loop together with the child, the real tools, approval panel, checkpoint store, and terminal, a live model, and Linux.

## Entry Condition

- [ ] Milestone 3.5 is merged. It moves Sanguine to Blood 0.0.22.

## Design

### Packages

```text
sanguine.core          + ScriptRunner service; new fields on ToolSpec, ToolOutput, AgentEvent, ApprovalDecision.Deny
                         and EntryKind.ToolEvent; the approval question learns that a script asks; caps stay []
sanguine.codemode      [NEW]  signatures from JSON Schema, search, the texts for the model (deps: core; caps: [])
sanguine.script_child  [NEW]  the child: runs one script (deps: ps, jsonrpc; caps: [.Clock, .Stdio, .Scheduler])
sanguine.ext           + the parent's side: a ScriptRunner layer over RpcProc; output schemas and values from MCP
sanguine.agent         + script.blood, the loop; + codemode in deps
sanguine.tools         + values for scripts
sanguine.compaction    + nested calls in Tier 1 and recall_session
sanguine.llm           + ModelSpec.code_mode, the config keys
sanguine.tui           + nested calls on screen, in /tree and after a rewind
sanguine.cli           + the hidden command `script-engine`; + script_child in deps
```

`ToolSpec` is built in 50 places, so its new fields need defaults. `packages/agent` never sees the engine, and its tests use a `ScriptRunner.Stub` that plays back prepared steps.

`sanguine.script_child` can't open files, sockets, or processes, because Blood refuses to provide a service whose capability a package doesn't declare. It could only ask its caller for one, and `main` gives it nothing but `Stdio`, `Clock`, and tasks.

### The Child Process

`sanguine script-engine` is a second start of the same program. `main` handles it before anything else and reads no config.

The path comes from `std.sys.Process.self_path()`, asked once at startup. On macOS it was right when started by absolute path, relative path, symlink, and `PATH`. If it fails, Code Mode is off. The file can be replaced while Sanguine runs, so the child's first message carries its version. If that differs, `execute` answers that Sanguine was updated and has to be restarted.

The child gets one environment variable, `SANGUINE_SCRIPT_ENGINE=1`, and the working directory `/`. The variable matters: `RpcProc.spawn_configured` passes no environment when its lists are empty, and Blood then lets the child inherit all of the parent's, API keys included.

Each script gets its own process, so nothing is left over for the next one and killing it is always safe. If Sanguine itself is killed, a child that computes wouldn't notice. A task of its own therefore reads the input, hands each message to the engine, and stops the process with a failed assertion when the input closes.

The parent's side uses `RpcProc`, which already has framing, deadlines, cancellation, and the end of the process group. There are two requests:

| Request | Parameters |
| --- | --- |
| `script.run` | `code`, `names` (every path that the script may call), `max_calls`, `heap_bytes` |
| `script.answer` | `id`, and either `value` or `error` |

Both have the same answers:

| `state` | Meaning | Fields |
| --- | --- | --- |
| `waiting` | The script needs answers to go on. | `calls`, each with `id`, `path`, `args` |
| `done` | The script has ended. | `value`, `logs`, `unawaited` |
| `failed` | It threw, or hit a limit. | `message`, `line`, `logs`, `not_run` |

The child hands out at most 16 calls at a time, fewer if their arguments add up to more than 4 MiB, and the next ones only when all of those are answered. Until then `calls` is empty. Without this, `Promise.all` over 500 commands with 4 MiB of output each would put 2 GB into Sanguine.

If the child ends without an answer, the script has failed with "the script crashed the engine".

`names` goes along so that the child can refuse an unknown tool on the spot, with a suggestion (`tools.raed does not exist. Did you mean tools.read?`), and so that `Object.keys(tools)` works. The parent checks every name again.

The child wraps the script in an async function, so that `return Promise.all(...)` works without `await`. The start of the wrapper stays on the first line, which keeps the line numbers right. Three details came up in the trials:

- The wrapper returns the value inside an object. The engine gives `null` for a script that returns nothing.
- The text of a syntax error comes from the script without the wrapper. With it, a missing brace is reported in the wrapper's own last line.
- An error from a tool always has line 1, column 1. The message names the call instead: `tools.read({"path":"x.txt"}): no such file`.

TypeScript annotations are accepted (`rt_set_typescript`), because the model sees signatures written that way and will write them too.

### The Loop

`packages/agent/script.blood` runs `execute`, called from `run_prepared_tool_call` beside the case for `recall_session`:

1. Start the child with the script.
2. Make a `ToolRequest` of every call it hands out, with the id `<id of execute>/<call id>`, and give them to `run_tool_batch`. Parallel waves, barriers, approvals, checkpoints, and `/mode` during the turn come with it.
3. Answer the calls one by one. Stop as soon as the child reports `done` or `failed`: with `Promise.race`, or when an error is caught early, a script can end before every answer is in.
4. Go back to step 2 with the new calls. If there are none and the script isn't done, it waits for something that can't happen, and it has failed.

Calls that nobody awaited are a common mistake, as in `files.forEach(async f => { await tools.bash(...); await tools.write(...) })`. The engine drops them and reports success. So the wrapper waits until no call is open, and only then is the script done. The calls run in order, and the code after them too. `unawaited` lists the ones that were open when the script itself had returned. After an error nothing more is run, and `not_run` lists what was still open.

### Limits

| Limit | Value | At the limit |
| --- | --- | --- |
| Time in the engine, for the whole script | 30 seconds | The engine ends the script. If it doesn't, the parent kills the child 5 seconds later. |
| Calls per script, `search` included | 500, `max_calls` in `config.toml` | The script fails. A round that would go over the limit isn't started. |
| Heap of the engine | 256 MiB | The engine ends the script |
| Memory of the child process | 1 GiB | The parent kills the child |
| One result for a script | 4 MiB as JSON | Text in a value with `truncated` is cut, and `truncated` is set. For anything else the call throws "it has run, but its result of N bytes is too large for a script". |
| Arguments of one call, and the returned value | 4 MiB as JSON | The call or the `return` throws with the size |
| Console output | 64 KiB, then a note on how much is missing | The script goes on |

Time in tools or on an approval doesn't count. For the engine that takes a `Clock` layer in the child that stands still while the script waits, since the engine's `timeout_ms` would otherwise include the tools. The parent measures only while it waits for the child. Both are needed: the engine's limit keeps the console output and gives a good message, but some loops ignore it.

The heap limit doesn't cover the JSON that the engine writes. A script that returned one 16 MB string 200 times took about 5 GB in 20 seconds. The engine has to be fixed there (see "The Engine"), and the parent watches as well: when the child computes for longer than 250 ms, it asks `ps` for the child's memory four times a second.

The engine's limits for the console and for the result have to be set separately. With only the first, it also cuts the returned value. The frame limit is 16 MiB on both sides. The child has to set it for its line reader, whose default refused an answer of 1.4 MB.

A script is one step for `max_steps_per_turn`. In `-p` runs, where nobody can press `Esc`, `max_calls` holds for all scripts of a turn together. One pagination loop in OpenCode made 16,000 MCP calls in two hours.

### Safety

`execute` itself never asks for approval. Its text may be too long to judge on the panel, and which calls it makes shows only when it runs. In manual mode every mutating call asks as it does today, with its real name and arguments and a line such as `from a script, call 3`. "Allow for session" means the same as for direct calls.

When a person says no, the script ends. The child is killed, the calls of the round that haven't started aren't run, and the model learns what was declined. `ApprovalDecision.Deny` has to say for this whether a person refused, and `run_tool_batch` has to stop there if the calls come from a script. For direct calls nothing changes. A refusal by a hook or by headless manual mode is an ordinary error that the script can catch.

`tool_call` and `tool_result` hooks run for `execute` and for each call in it. The payload of a nested call has the new field `script` with the id of `execute`. `ask_prepared_hooks` builds the payload anew when a hook has changed the arguments or the output, and has to keep the field. A hook that fails counts as it does today, by its `fail_open` or `fail_closed`.

`execute`, `call_tool`, `load_skill`, `mcp_enable`, `mcp_search`, and `recall_session` can't be called from a script. A skill's text would go to the script instead of the model, and enabling a server would change the names during the run.

Checkpoints and protected files sit in `run_tool_batch` and in the tools, and the trust gate at the start of the program. None of them needs a change. A script that comes from a repository would need the trust gate. There are none in this milestone.

Descriptions from MCP servers and extensions are not to be trusted. In signatures they are cut to one line, and `*/` is taken out.

### Values

Today a tool returns text. A script needs to know what it gets: in one [study](https://arxiv.org/abs/2611.19123), leaving out the shapes of results cost two of three open models 23 and 40 points of success.

| Call | Result |
| --- | --- |
| `tools.read`, `tools.read_artifact` | `{ text, truncated }` |
| `tools.bash` | `{ output, exit_code, truncated }` |
| `tools.grep` | `{ matches: { path, line, text }[], truncated }` |
| `tools.find` | `{ paths, truncated }` |
| `tools.write`, `tools.edit` | `string` |
| MCP tool with an `outputSchema` | its `structuredContent` |
| Any other MCP or extension tool | `string` |

Notes that Sanguine adds, such as a cut, an exit code, or "nothing to show", aren't part of the value. Otherwise `JSON.parse(r.output)` would fail for every command that prints JSON and exits with 1. `ToolOutput` gets the field `notes` for them. The model sees them at the end of a direct result, as today.

`ToolOutput` also gets `value_json` and `text_key`, the name of the field that the tool's text goes into. For `read` they are `{"truncated":false}` and `text`.

What a `tool_result` hook removes must not reach the script by another way, so the hook's `output` always holds everything that the script would get:

- With a `text_key`, `output` is the text, and what the hook puts in its place goes into the field. Text over the hook limit of 512 KiB is cut, and `truncated` is set.
- Without one, `output` is the value as JSON. If a hook replaces it, the script gets the new text parsed, or as a string if it isn't JSON. A value over 512 KiB isn't cut. If a hook subscribes, the call throws that it has run and that its result is too large to check.

A call that ends with an error throws its text. The one exception is `bash` with an exit code other than 0. It returns its value, so that `if (r.exit_code !== 0)` works, and doesn't count as failed. A command that was stopped by its timeout throws.

A nested result isn't spilled before the script has it. The terminal and the session get a shortened version. Images can't go into a script: up to eight from nested calls are added to the result of `execute` in order, the script gets a line that names each, and any more are named by artifact id.

### What the Model Sees

`execute` takes one parameter, `code`. Its description is fixed, because a changed description would be announced again as a new tool. It makes these points in at most 700 estimated tokens:

- When to use it: for several calls that depend on each other, or when only part of a large result matters. For a single call to a tool whose schema you have, use the tool directly.
- The program is the body of an async function. `await` every call, run independent ones with `Promise.allSettled`, and `return` what is needed. Type annotations are allowed.
- There is no `fetch`, `setTimeout`, `import`, or file access. Every script starts from nothing.
- The signatures and results of the built-in tools.
- `search(query)` finds all other tools with their signatures.

#### Announcing servers and extensions

`context_changes` announces each tool that comes later with its whole schema. With Code Mode, a server or extension whose tools would take more than 2,000 estimated tokens is announced in one line instead: its name, the number of tools, and that `search` in `execute` finds them. Smaller ones are announced as today, since looking them up would cost a turn. In `ContextPart` a large server has one entry, `server:<name>`, with a digest of all its tools. When it goes away, that takes one line too.

A new `PromptPrefix` leaves the tools of large servers and extensions out of its list and has the same lines at the end of its system text. The index of MCP servers in that text is made anew. Today it is set at startup and on `/reload` only, so after a compaction it calls a server that was enabled in the session "not connected".

`mcp_enable` answers with the number of tools and how to find them. It stops listing them for every model, because the `ContextUpdate` or `search` does. `mcp_search` returns at most 20 tools, each with the first sentence of its description.

#### Search

`search` exists only in scripts, and the parent answers it without `run_tool_batch`. It takes a string or `{ query, namespace, limit, offset }` and returns `{ items: { path, signature, description }[], remaining }`, 10 at a time. It ranks by BM25 with field weights from OpenCode: name 3, server 2, description 1, parameter names 0.3. An empty query lists by name. `tools.search` works as well, since models write that too.

#### Names and signatures

An MCP tool is `tools.<server>.<tool>` and an extension's tool `tools.<extension>.<tool>`, with the server's name from the MCP configuration, the extension's from `extension.toml`, and brackets where a name isn't an identifier. `ToolSpec` gets the field `path` for this. A built-in name wins over a server's. Where a path fits two tools, both are listed under their full Sanguine names (`mcp__github__list_issues`), which always work.

Signatures come from the JSON Schema: enums as unions, optional parameters with `?`, and from the eighth level on `unknown`. The return type comes from `output_schema_json`, another new field of `ToolSpec`, and is `string` without one. A signature has at most 4 KiB, and the renderer stops there instead of building the rest: a schema of 5 KB whose definitions refer to each other can unfold to a billion fields. A schema that can't be read gives `args: object` and doesn't stop the others.

### The Result of a Script

The result has two text blocks. The first is there only when it has something to say:

- calls that nobody awaited, and what became of them
- calls that failed, even if the script caught the error
- after a failure, a limit, a "no", or `Esc`: every call that has run and changes something, by name, shortened arguments, and outcome, then the number of the others and "They are not undone". A list over 8 KiB becomes an artifact that the block names.

Sanguine adds this block after the `tool_result` hook of `execute` has run, and it is never spilled. Its parts have been through the hooks of the calls themselves. A hook call with a cancelled token withholds the output, so without this order the list would be missing exactly after `Esc`. In one week of OpenCode's own local sessions, 310 failed scripts had completed at least one call and didn't say so. A model that runs such a script again repeats what it did.

The second block is the returned value, a string as it is and anything else as JSON, followed by the console output. Without a `return` it says "The script returned nothing. Use `return`." After a failure it has the message instead, with the line in the script and the code around it where the engine knows them. This block goes through the hook and is spilled when it is over 32 KiB, like any other result.

### Session, Tree, Compaction

`EntryKind.ToolEvent` exists and is never written. It becomes the record of a nested call. `status` and `summary` make way for `parent`, `args_json`, `is_error`, `content` (the first 2 KiB and the length, without an artifact), `diff`, and `ran_args`. In arguments over 8 KiB the long strings are cut one by one, so that they stay valid JSON and keep every key. `parent` is the session entry with the call and the id of the call, because some local servers use the same call ids in every turn.

An entry is added and saved as each call ends, or each wave of parallel calls, so a crash leaves a record of what ran. If `execute` has no result after a crash, `answer_open_calls` adds the calls on record to its text. It reads them from the branch, so every request has the same bytes.

- Requests contain nothing else from these entries, so they cost no context.
- `/tree` shows them folded under their script, and the transcript after a rewind has them too.
- Tier 0 masks the result of `execute` like any other. Tier 1 gets a line for each nested call that changes something, because it would otherwise not know which files a script edited.
- `recall_session` finds them.

### Terminal

`ToolCallStart`, `ToolOutputDelta`, and `ToolCallEnd` get the field `parent`. The line for a running script shows how many calls are done and what runs now. Unfolded, it lists them. Today finished calls wait in `AppState.running` behind the first that still runs, so without the field all nested calls would appear at once when the script ends.

A message typed during a script goes to the model after the script, like one typed during any other tool call.

### Switching It On

```toml
[code_mode]
max_calls = 500

[models."anthropic/claude-opus-5-6"]
code_mode = true
```

`ModelSpec.code_mode` is on in the built-in list only for models that passed the trial, and `config.toml` overrides it. Both keys have to be added to `TOP_KEYS` and `MODEL_KEYS`, since unknown keys are refused.

Whether a session uses Code Mode is decided when a `PromptPrefix` is written, by the model at that moment, and holds until the next one: at the start, after a change of provider, and after a compaction. A switch between two models of one provider changes nothing until then. So the model is never told that `execute` or a server has gone while it still works, and 63 schemas aren't sent after all. `/context` shows whether Code Mode is on.

## The Engine

On December 24, 2026 the port had 19 open issues and 16 open pull requests with fixes, none merged. 14 of the issues have a fix. The port has no CI, and README and changelog don't mention it. The child process deals with crashes and endless loops. It does nothing about wrong results, and memory is only partly bounded until the engine is fixed.

Blood refuses the published package as a Git dependency. It needs five edits: `source: .Blood` on its `regex` dependency, the package name `ps` to match its namespace, `caps: [.Clock]`, and the removal of one test that provides a live clock and of one function that writes to stdout and is only used by upstream's command line. For upstream, that function has to move into `psychoscript-cli`, and the manifests of `host`, `ffi`, and `psychoscript-cli` need the new package name.

We offer these upstream. Until a release has them, a public fork under `sanguine-blood` carries them, together with the fixes that we need, and gets its own tags. The pull request goes out under Steve's name, so he opens it or says so. A copy in this repository is out: `bandage` reports 105 errors in it, and its largest file has 10,684 lines.

What the tag has to pass, as tests in `packages/script_child`:

- `map` over 100,000 elements returns all of them (issue 479, no fix yet).
- Values survive a collection that runs in the middle of a builtin: `JSON.parse` with a reviver, `for await`, `yield*` (issues 456, 467, 480).
- `Array.fromAsync` over an async generator, and `structuredClone` of a sparse array (issues 468, no fix yet, and 486).
- A string that grows beyond 2^24 characters throws and isn't cut (issue 475).
- With a heap limit of 256 MiB, a loop over three million `{ a: [1, 2, 3], s: 'junk' + i }` takes no more than twice the CPU time that it takes without, and stays under 512 MiB in the process. Today it takes 14 times the CPU time and 1.4 GB. `new Array(9_000_000).fill(7)` four times stays under 512 MiB too (issues 452, 453, 481).
- One 16 MB string that is returned, passed to a tool, or given to `JSON.stringify` 200 times ends in an error, and the process stays under 1 GiB (not reported yet).
- A text of 4 MiB full of color codes reaches the script within 5 seconds. For 8 MiB, 20 seconds weren't enough.
- `return` of a promise, `Promise.race`, a caught `Promise.all`, and calls that nobody awaited behave as described above.
- Sorting with `localeCompare` and `{ numeric: true }` puts `file9` before `file10` (not reported yet).

If a point has no fix upstream, we fix it in the fork and send it there.

The `rt_*` and `abi_*` functions that the child uses are exported, but the port calls the second group internal. Only `packages/script_child` uses them, so a change upstream stays in one package.

## Verification

- `packages/codemode`: signatures for the schemas of every built-in tool and of a recorded large MCP server, including broken, recursive, and unfolding ones. Search finds the expected tool among 63 for a list of queries.
- `packages/agent` with `ScriptRunner.Stub`: each rule under "The Loop", "Safety", "Values", and "The Result of a Script" has a test. Among them: `execute` and `call_tool` are refused inside a script, a hook that redacts `read` or an MCP result also changes what the script gets, "no" stops the rest of the round, and the calls that ran are in the result after `Esc` with a `tool_result` hook installed.
- `packages/script_child`: the list above, with the engine alone.
- The real child, started by a test: the version check, an environment with exactly one variable, the crash with the getter, endless loops in bytecode and in a builtin, `Esc`, and the limits on time, calls, and memory. After each, and after Sanguine itself is killed during `while (true)`, no process is left over.
- Two sessions that run scripts at the same time.
- A script takes less than 50 ms from start to result for `return 1`, median of 50 runs on an idle machine.
- Everything on macOS and on Linux.

### Trial

Twelve tasks: four that reduce many results to a short answer, four over an MCP server with more than 40 tools, and four ordinary edits in a repository. Each runs twice with Code Mode and twice without, in alternating order. Cost comes from what the provider reports, with cache reads and writes.

A model gets `code_mode = true` in the built-in list if it solves at least as many tasks with it and the total cost isn't higher. The sample is small, so in doubt it stays off. The trial covers the models that Steve uses. It costs real money, so he sees the list and an estimate first.

## Order of Work

1. `mcp_enable` and `mcp_search` stop repeating descriptions, and a new prefix gets a fresh index of MCP servers. This helps without Code Mode too and can go in at any time.
2. The engine: the fork, its tag, and `packages/script_child` with only the tests under "The Engine". Nothing after this starts before they pass.
3. The rest of `packages/script_child` and the parent's side, with the tests on the real child.
4. `ToolSpec.path`, output schemas, and values for scripts from the built-in tools and MCP. The MCP handshake asks for protocol version 2025-03-26 today. `outputSchema` came with 2025-06-18, so it has to ask for that one, with what it requires of HTTP clients.
5. `packages/codemode`.
6. The loop, with approvals, hooks, limits, and session entries. `agent/tool_calls.blood` has 538 lines and is split first.
7. The terminal, `/tree`, rewind, and compaction. `tui/worker.blood` (576 lines) and `compaction/tier1.blood` (534) are split before they grow.
8. Announcing large servers in one line, and the switch per model.
9. The trial, the documents (sections 5.1 to 5.5 of the main design, `docs/architecture.md`, `docs/extension-protocol.md`, `docs/libraries.md`, `README.md`), and the release.

## What It Changes for Milestone 4

- `spawn_session` is planned with a single, a parallel, and a chain form. Scripts can do the last two with `Promise.all` and a variable, so the single form may be enough. Decide that when Milestone 4 is planned. It then has to be `parallel_safe`, and its limits on tokens and agents have to hold across a script.
- `--json` and `--rpc` publish `AgentEvent`. The field `parent` is there before that format is fixed.
- A child session with a list of allowed tools needs that list to hold for calls from scripts too.
- Scripts that are kept in a repository or a vial need the trust gate.
