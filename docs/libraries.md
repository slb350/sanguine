# Blood libraries

Three parts of Sanguine are useful to any Blood program, so they are becoming libraries under [github.com/sanguine-blood](https://github.com/sanguine-blood), together with a fourth that records HTTP conversations for tests. Milestone 3.5 moves Sanguine onto all four before Milestone 4 builds on them. The steps are in [its plan](superpowers/plans/2026-12-24-sanguine-milestone-3.5.md).

| Library | Package | What it does | What it replaces here |
| --- | --- | --- | --- |
| [blood-curl](https://github.com/sanguine-blood/blood-curl) | `curl` | Blood's `http.Client` over the system's libcurl, with its TLS, HTTP/2, proxies and kept connections | All of `packages/curl`, and with it all C code |
| [blood-cassette](https://github.com/sanguine-blood/blood-cassette) | `cassette` | Records HTTP conversations to files without their secrets and replays them in tests | Nothing. It adds tests on what providers really send |
| [blood-checkpoint](https://github.com/sanguine-blood/blood-checkpoint) | `checkpoint` | Checkpoints of a working tree, previews and restores that never touch the repository's `.git` | `packages/tools/checkpoint*.blood` |
| [blood-login](https://github.com/sanguine-blood/blood-login) | `login` | OAuth sign-in for command-line programs, the token store and refreshes | `packages/auth/oauth.blood`, `packages/auth/store.blood`, and the code for signing in and refreshing in `packages/cli` and `packages/ext` |

## Status

None of them is released as of December 24, 2026. blood-curl is furthest along: a trial build of Sanguine talked to six providers and to ChatGPT over it that day. The other three are specified and follow in the order of the table. Each repository becomes public with its `v0.1.0`, and until then the links above work for members of the organisation only.

Whoever releases a library updates this section.

## Until a library is in

Fix bugs in the code that it replaces, but build nothing new there. What is missing goes into the library's `ROADMAP.md`, gets a release, and comes in from there. That holds after the move too: Sanguine keeps no patched copies and no second implementation beside a library.

## Rules for using them

- `packages/core` and `packages/llm` have `caps: []`, and Blood refuses all four libraries in the `deps` of such a package. `CheckpointStore` and `LlmTransport` stay the interfaces that the agent sees, and adapters in `packages/tools` and `packages/net` put them over the libraries. Blood doesn't refuse the names, though: code that needs `http.Client` passes `blood check`, `blood lint` and `bandage` in a package that doesn't list `http`. Only a search or a review keeps it out of the two.
- Name a library in as few packages as possible. All of them have to carry the same tag, or Blood refuses the workspace. A package that only provides a library's layers, or passes its services on, doesn't have to list it. That is why `packages/cli` is missing below for `checkpoint`, and `packages/tui` for `login`.
- Requests go through the `http.Client` that the function `main` provides from blood-curl. Never provide `http.Client.Live`, `http.Client.Host`, `http.Client.Reactor` or `http.ClientFetch`: they use Blood's own TLS, which is unaudited.
- A library's repository has to be public before a `package.blood` on the branch `main` names it. For somebody who can't read it, `blood check` and `blood build` stop in every package, even if only tests use the library.

## Adding a library

`curl`, `cassette` and `login` build on Blood's `http`. Before the first of them, put these grants into `workspace.blood`:

```blood
grants: [
    Grant { via: ["http", "schedule"], caps: [.Clock] }
    Grant { via: ["http", "tls"], caps: [.Fs] }
    Grant { via: ["http", "tls.io"], caps: [.Fs, .Net] }
]
```

Then list `http` in the package that will use the library. Every command below runs in the directory of that package.

```sh
blood pkg add http --caps Clock,Fs,Net,Process,Random,Scheduler
```

Without the grants and this entry, adding the library fails and changes nothing. Don't take over the other grants that Blood proposes then: with those, no package can list `http` itself any more.

Give the package the capabilities from the table, in its own `caps`, or in `test_caps` if only its tests use the library, and in every `Dep` that leads to it. Then add the library:

```sh
blood pkg add github:sanguine-blood/blood-curl@v0.1.0 --name curl --allow-ffi --caps Clock,Env,Fs,Net,Process,Random,Scheduler
```

| Library | Used by | Capabilities | Further flags |
| --- | --- | --- | --- |
| `curl` | `packages/net`, `packages/cli`, tests of `packages/ext` and `packages/recorded` | Clock, Env, Fs, Net, Process, Random, Scheduler | `--allow-ffi`, and `--test` for the last two |
| `cassette` | `packages/recorded` | Clock, Fs, Net, Process, Random, Scheduler | `--test` |
| `checkpoint` | `packages/tools` | Clock, Env, Fs, Process, Scheduler | `--allow-ffi` |
| `login` | `packages/ext`, `packages/cli` | Clock, Env, Fs, Net, Process, Random, Scheduler | |

`--name` is always needed, because `blood-curl` is no valid package name. Commit the first code that uses the library together with the dependency, since `bandage` reports a `Dep` that nothing uses.

Every `Dep` that leads to `curl` needs `allow_ffi: true`. With that, `main` and tests can provide `curl.Native` if `curl` is in `deps`. If it is in `test_deps`, the package needs `ffi: Ffi {}` too. `blood pkg lock` notices a missing `allow_ffi` only on the `Dep` of `curl` itself, and `blood check` notices all of these.

`checkpoint` needs `Grant { via: ["checkpoint", "git"], caps: [.Env, .Fs] }` as soon as the package that lists it no longer lists Blood's `git` itself. Before that, Blood refuses the grant.

## Taking a newer version

Nothing reports that a newer version exists, so look at the four repositories before each milestone. Read what changed between the two tags. Change the tag wherever a `package.blood` names the library, run `blood pkg lock`, and check in the diff of `package.lock` that nothing else moved. Don't use `blood pkg update` for this: it does nothing as long as the manifest names the old tag, and it also accepts a tag that somebody has moved. After a new `checkpoint`, run `python3 scripts/check_terminal.py` too, the only test in Sanguine that kills a rewind half-way.

Each version says in its changelog which Blood release it was tested with. When Blood itself moves, the libraries go first and Sanguine follows in one commit: `toolchain` in `workspace.blood`, `BLOOD_VERSION` in `packages/core/version.blood`, the tags, and the release that the documents name (`rg -F <old version> -g '*.md'`). `blood pkg lock` then writes the new `package.lock`, although Blood's error message asks for `blood pkg update`. Run `python3 scripts/bundle_docs.py` at the end.
