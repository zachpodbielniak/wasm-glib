# AGENTS.md - wasm-glib

Guide for AI agents and contributors working in this repository.

## Project Overview

wasm-glib is a host-side GLib/GObject driver that reads `wasm-spec.yaml` and builds C sources into WebAssembly modules. It is not a port of GLib to WASM. A spec that lists `glib-2.0` works only when that package was already cross-built for the target runtime. The host `glib2-devel` is what this repository links against.

- Library: `libwasm-glib` (`Wg` / `wg_` / `WG_`), GIR namespace `WasmGlib-1.0`, soname `libwasm-glib-1.0.so.0`
- Executable: `gwasm`
- License: AGPL-3.0-or-later
- Docs: `docs/00_index.org`. The boundary of 0.1 is `docs/limitations.org`
- Vendored YAML loader: `deps/yaml-glib` (submodule). Linked statically with `--exclude-libs,ALL`. Do not modify it

`v0.1.0` is the first driver release. There is no milestone roadmap.

## Build Commands

```bash
make                 # libwasm-glib and gwasm
make tests           # build AND run the hermetic GTest suite ("Test binaries passed: N, failed: 0")
make gir             # WasmGlib-1.0.gir / .typelib (scanner is --warn-all)
make example         # opt-in: compile examples/hello/wasi-spec.yaml (needs clang, lld, wasi-libc)
make example-browser # opt-in: examples/hello/wasm-spec.yaml to HTML via --container (needs the image)
make container-build # opt-in: gwasm --container build examples/hello (needs the image)
make print-deps      # Fedora package names; never installs them
make DEBUG=1         # debug build in build/debug
make DEBUG=1 ASAN=1  # sanitizers; yaml-glib rebuilds into deps/yaml-glib/build/debug
make clean           # current build type; never `make -j clean all`
```

Zero warnings across `make clean all`, `make tests`, and `make gir`. Never silence a warning with `-Wno-*`; fix the code. yaml-glib's own makefile is the exception, and it is not ours.

`make build-container` and `make push-container` need a network and a registry. Do not run them unless asked. The tag is `quay.io/zachpodbielniak/wasm-glib:$(VERSION)` from `config.mk`. `.containerignore` must exclude `deps/yaml-glib/build`: that archive is arch-specific, and make will not rebuild it if the file is already in the context. The image installs emsdk `$(EMSCRIPTEN_VERSION)` from `config.mk` (Fedora has no emscripten package). `emcc` is on `PATH`. `upstream/bin` is not, so `clang` stays Fedora's clang.

## Directory Structure

```
src/
  wasm-glib.h          umbrella header (only public include)
  wg-version.h.in      generated into wg-version.h
  wg-error.* wg-enums.*
  wg-target.* wg-toolchain.* wg-spec.* wg-plan.* wg-builder.*
  wg-internal.h        constructors the scanner must not see; not installed
  main.c               gwasm. Thin; the library owns the spec and the build
tests/                 test-*.c, one GTest binary each, plus wg-test-util.h
examples/hello/        wasm-spec.yaml is the Emscripten hello.html example. wasi-spec.yaml is the WASI build of the same program.
docs/                  org-mode. docs/00_index.org links every page
deps/yaml-glib         submodule. Never edit it to silence a warning
trees/                 git worktrees for feature work (not committed)
config.mk rules.mk Makefile
Containerfile          fedora:44 image. buildah manifest, not docker
```

Sources are listed explicitly in the Makefile. A new file is added there on purpose. No wildcards.

## Workflow

- Work happens in a git worktree under `trees/<name>` on its own branch
  (`git worktree add trees/<name> -b <branch> master`), never in the main checkout; merging into
  master is the integration step's job. The initial scaffold landed on master because the
  repository had no commit to branch from. Later work still uses `trees/`.
- Commits follow Conventional Commits (`feat(scope): ...`, `fix`, `docs`, `test`, `refactor`, ...),
  without attribution or `Co-Authored-By` lines. Do not push unless asked, except that a
  version bump is always pushed with its tag (see Versioning).
- Never mutate the host system to get a package: report the Fedora package name instead.
  `make print-deps` lists them. Do not run `bootc usr-overlay`.
- Do not build `deps/yaml-glib` with a different `DEBUG`/`ASAN` than the wasm-glib build that
  links it, and do not run two worktrees' builds against that shared checkout at once. Pass
  `DEBUG` and `ASAN` through; the archive lands in `deps/yaml-glib/build/<type>/`.

## Versioning

The version lives in `config.mk` (`VERSION_MAJOR`, `VERSION_MINOR`, `VERSION_MICRO`) and every
release on master carries an annotated tag `v<MAJOR>.<MINOR>.<MICRO>` (e.g. `v0.1.0`) on the
commit that sets it. `v0.1.0` is the first driver release. There are no milestones.

- **Micro** (+1): every change landing on master that changes what is built: bug fixes, patches,
  small features, options, polish (`fix`, `perf`, small `feat`, `refactor`). Changes that touch
  only docs, tests or tooling (`docs`, `test`, `ci`, `chore`) do not bump; they ride with the
  next release.
- **Minor** (+1, micro back to 0): a new subsystem, or anything that breaks compatibility with
  earlier versions (wasm-spec.yaml keys, the plan YAML contract, the CLI contract, the GIR API).
- **Major**: never bumped without asking the user first.
- `API_VERSION` (GIR namespace) and `SO_VERSION` are separate and not changed by these bumps.

One bump per landing, the highest kind it contains.

- **Every landing is released at once.** Each landing on master that changes the build bumps
  micro (or minor, when that is the kind), is tagged and pushed immediately; nothing that
  changes the build waits on master untagged for a later release.

- **Merging a branch** (the usual case): bump in the merge commit itself, so the tag marks the
  merge and the branch never carries a version:

  ```bash
  git merge --no-ff --no-commit feat/x     # resolve conflicts if any
  $EDITOR config.mk                        # bump VERSION_MINOR or VERSION_MICRO
  make clean all && make tests             # the targets the change needs
  git commit                               # merge message names the new version
  git tag -a v0.1.1 -m 'v0.1.1'
  git push origin master v0.1.1
  ```

  Fast-forward merges have no commit to hold the bump; use `--no-ff`. A merge that lands only
  docs/tests may fast-forward and is not tagged.
- **Working directly on master**: bump `config.mk` in the change's own commit (or, for a run of
  commits, in the last one), then tag that commit and push it with the tag.
- Tag only a commit whose `config.mk` matches the tag, after its build and tests pass; never move
  or delete a pushed tag; a broken release is fixed by the next micro.
- Do not tag or commit unless the user asked. A version bump that was asked for is pushed with
  its tag.

## Code Style

- C, `gcc -std=gnu89`; declarations at the top of blocks; TAB indentation (4 columns).
- `/* */` comments only, never `//`. Comment the why, ownership and failure behaviour.
- Types `WgPascalCase`, functions/variables `wg_snake_case`, macros `WG_UPPER_CASE`; never camelCase.
- Return type on its own line; multi-line parameter lists close with `){`:

```c
gboolean
wg_thing_do(
	WgThing  *self,
	GError  **error
){
	g_autoptr(GBytes) data = NULL;

	return TRUE;
}
```

- Every cast names its type. `g_autoptr`/`g_autofree`/`g_steal_pointer` for ownership.
- New files start with a header comment and `SPDX-License-Identifier: AGPL-3.0-or-later`.
- Public API documentation (gtk-doc/GIR annotations) lives in the **header**; the `.c` file uses
  plain `/*` comments for the same functions, otherwise the scanner reports duplicates.
- Headers are guarded with `WASM_GLIB_INSIDE`/`WASM_GLIB_COMPILATION` and added to `wasm-glib.h`.
  `wg-internal.h` is neither installed nor scanned.

## GObject Patterns

- Leaf types: `G_DECLARE_FINAL_TYPE`. The instance struct is defined in the `.c` file
  (`struct _WgX { GObject parent_instance; };`) before `G_DEFINE_TYPE_WITH_PRIVATE`. GLib does
  not define that struct for you.
- `WgCommand` is a reference-counted boxed type.
- Enums are registered with `G_DEFINE_ENUM_TYPE`. Their nicks are the stable wasm-spec.yaml
  spellings (`wasi`, `emscripten`, `executable`, `library`). Use `wg_enum_from_nick()`.
- `G_PARAM_EXPLICIT_NOTIFY` means a param-spec default is not stored unless `init` or a
  `CONSTRUCT` flag sets it. Spec defaults (`0.0.0`, `build/wasm`, `wasi`) are assigned in
  `wg_spec_init()`.
- Recoverable failures return `GError` in the `WG_ERROR` domain.

## Spec and CLI

- Property names use hyphens (`output-directory`). YAML keys are the names in `docs/wasm-spec.org`.
- Unknown keys and wrong node kinds are `WG_ERROR_SPEC`. Nested target lists are walked by hand;
  yaml-glib does not fill them.
- Flags are argv elements, not shell strings. `libs` entries that start with `-` pass through;
  other entries become `-lname`.
- A WASI link passes `-nodefaultlibs` and appends `-lc` last. Fedora does not ship
  `libclang_rt.builtins.a` for wasm. Keep the triple `wasm32-wasi`: `wasm32-wasip1`
  does not search `/usr/wasm32-wasi/lib/wasm32-wasi`. clang 22 warns about the old name.
- The library does not read `WASI_SYSROOT`. `gwasm` applies it for a WASI spec whose sysroot is
  still blank, after `--sysroot` and `toolchain.sysroot`. `--cc` replaces `toolchain.cc`.
- `--container` re-execs the command with `podman run` of `quay.io/zachpodbielniak/wasm-glib:$(VERSION)`.
  Mounts use the host path on both sides (`-v PATH:PATH:Z`). `/usr` is not mounted. Host
  `WASI_SYSROOT` is not passed through. `--container` is stripped so the inner gwasm cannot recurse.
  `--container-image` replaces the image. A missing `podman` exits 2.
- `gwasm plan` prints only `wg_plan_to_yaml()`. That YAML is the machine contract.
- Exit codes: 1 usage/spec, 2 toolchain (including podman failing to start), 3 compile/link, 4 io.

## Testing

- `tests/test-<area>.c`, GTest, one binary each. `make tests` builds and runs them all.
- Tests are hermetic: `G_TEST_OPTION_ISOLATE_DIRS`, temporary directories, fake `cc` and
  `pkg-config` scripts. They must not depend on `WASI_SYSROOT`, a real compiler, or the container.
- `make example`, `make example-browser`, `make container-build`, `make build-container`, and `make push-container` are opt-in.
- A one-target `output.module` ending in `.html` is the link `-o`. `emcc` writes the shell, the `.js`, and the `.wasm`. `gwasm` does not write the page. The default with no module stays `.js`. Serve the output directory over HTTP.
- Container tests use a fake `podman` on `PATH` (`GWASM_FAKE_PODMAN_LOG`). They do not pull or run the image.
- The CLI test sets `WG_GWASM` to the built binary and unsets `WASI_SYSROOT` around the spawn.
- Cover failure paths: malformed spec, missing source, missing compiler, failing pkg-config,
  failing compiler. Sanitizers: `make DEBUG=1 ASAN=1 tests`.

## Documentation

- Org-mode under `docs/`. `docs/00_index.org` links every page. Update docs in the same change
  as the code.
- One paragraph is one line. Do not hard-wrap prose.
- New public headers get a mention in `docs/architecture.org`.
- `README.org` stays short and points at `docs/`.

## Things to Avoid

- No meson/cmake, no Dockerfile (Containerfile + podman/buildah only), no `make install` unless asked.
- No `//` comments, no mid-block declarations, no camelCase.
- Do not write markdown docs other than this file. Documentation is org-mode under `docs/`.
- Do not create `CLAUDE.md`. This file is the agent guide.
- Do not modify `deps/yaml-glib`. Do not add `-Wno-*` to this repository's flags.
- Do not claim a GLib program builds to WASM because `gwasm` exists. Read `docs/limitations.org`.
- Do not tag, commit, or push unless asked, except the version-bump landing described above
  once the user has asked for that landing.
