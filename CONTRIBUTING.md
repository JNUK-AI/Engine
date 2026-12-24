# Contributing to Orion

Follow [the engine workflow](AGENTS.md) when changing the model, implementation or tests.

## Build and test

Install the [build dependencies](README.md#dependencies) and GoogleTest. The `headless` preset uses Mesa software rendering. The format target requires clang-format.

Use Python 3.11+ and a sibling Vanguard checkout with `vanguard_register_gtest`. To use another location, configure with `cmake --preset dev -DVANGUARD_DIR=/path/to/Vanguard`.

Vanguard reads the [project profile](vanguard.toml) and lists active suites from the built test programs. Run `cmake --build --preset dev --target trace` to check links and pinned declarations. The `check-format` target passes the same source list as `check-source` to Vanguard. CTest runs the behavioural tests separately.

### Formal verification

Use [Vanguard](https://github.com/JNUK-AI/Vanguard.git) with the code-standards command and clang++ on PATH. Run `python3 ../Vanguard/vanguard.py code-standards . build/dev --json-out build/dev/standards.json` for file and line diagnostics. The same rules apply during sysml-verify. Check both file counts against the first-party source inventory. A successful trace alone establishes only the model links.

Run `cmake --build --preset dev --target verify_all` after configuration to check compiled links and run Vanguard’s formal pipeline. CTest also runs `sysml_verify`. The [verification boundary](verification/TCB.md) describes the proved transitions and assumptions. Every requirement needs a distinct `verification/smt/Rnn.py` module. Put the precise model property in both its docstring and the corresponding SysML `proofScope`. Keep the GoogleTest objective in the same verification definition.

Define four Z3 Boolean expressions. The `domain` contains input assumptions, `claim` states the invariant, `witness` exercises a valid case and `mutant` checks a weakened or faulty rule against the same property. Vanguard requires no counterexample, a valid witness and a counterexample to the mutant. Missing evidence, unknown solver results and timeouts fail the gate. The JSON report includes both concrete models and all three SMT-LIB queries in each `smt2` record. Pipe a query to `z3 -in -smt2` for independent replay.

Run individual obligations through the driver with the pinned interpreter. Running an obligation directly only constructs expressions.

```sh
"${VANGUARD_TOOLS_DIR:-.cache/verify-tools}/z3-venv/bin/python" ../Vanguard/verification/check_obligation.py verification/smt/R01.py
```

The [lock](verification/toolchain.lock) pins Syster, Z3, TLC and ESBMC. The current Linux lock uses the Python 3.14 Z3 environment. Use `VANGUARD_TOOLS_DIR` to point at a provisioned cache, or link `.cache/verify-tools` to it. For a new sibling setup, install the pinned Syster and ESBMC binaries on PATH, Java and Python 3.14. Set `SYSTER_STDLIB_PATH` to the `sysml.library` directory from `syster-base-0.5.1-alpha`. Set up the shared cache once from either project.

```sh
export VANGUARD_TOOLS_DIR="$(realpath ../Vanguard)/.cache/verify-tools"
python3.14 ../Vanguard/scripts/provision_tools.py
ln -s "$(command -v esbmc)" "$VANGUARD_TOOLS_DIR/bin/esbmc"
ln -s "$SYSTER_STDLIB_PATH" "$VANGUARD_TOOLS_DIR/sysml.library"
```

Keep the environment variable set in subsequent shells or use the local cache link. Review tool upgrades against both project locks. The report and matrix go to `build/dev/verification/`. A passing file audit covers the configured implementation files. It does not establish functional correctness of every symbol.

### Planned utility requirements

Run `python3 -B verification/check_utility_proposals.py` with the [SysML CLI](docs/Verification.md) and sibling Vanguard checkout. It checks the [promotion map](ARCHITECTURE.md#verification-map) for U01–U116 against 231 active utility requirements through Phase 26. All current proposals have been promoted.

When implementing a proposal, map its U ID to the active R IDs in the [verification map](ARCHITECTURE.md#verification-map). Move its obligations into the active workflow, update the expected proposal IDs and check downstream project references. Only active requirements have host satisfaction claims and compiled test suites.

### Routine checks

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target check-format api
```

Use `ctest --preset headless -LE demo` for Orion checks alone or `-L demo` for demonstration checks. Configure with `-DORION_BUILD_DEMO_TESTS=OFF` to omit the demonstration targets.

Top-level builds run `check-source` automatically. The [checker](cmake/CheckSource.py) reads Doxygen XML and reports incomplete documentation and ambiguous `auto` declarations across first-party projects, examples and tests. Run it separately with `cmake --build --preset dev --target check-source`. The `api` target writes the reference to `build/api/html/index.html`.

The `sanitize` preset uses `/usr/bin/clang++`. The optional SysML CLI enables two more model checks. See [verification](docs/Verification.md) for details.

## Document external sources

Document every guidance document, standard and specification used to implement or validate a feature. Cite the issuing body, title, applicable edition or date and relevant section beside the behaviour it informs. Link to the primary source where available. Explain which rules the software applies, which values are project estimates and what the checks leave unverified. Update these references in the same change as the behaviour.

## Commit messages

Use Conventional Commits. Keep each commit focused on one change and include its tests and documentation. Write an imperative subject and aim for 72 characters or fewer.

```text
feat(editor): add camera framing
fix(core): reject malformed OBJ faces
test(control): cover stale edit revisions
docs: explain how to build the player
feat(project)!: change the world file format
```

Choose `feat` for a capability, `fix` for a correction, or `revert` for a reversal. For other work use `docs`, `test`, `refactor`, `perf`, `build`, `ci`, `style` or `chore`.

The scope is optional. Use lowercase letters and digits with hyphens or dots between words. Prefer a stable subsystem name such as `core`, `renderer`, `editor`, `player` or `control`.

Separate the body from the subject with a blank line. Explain why the change matters and cite relevant SysML requirement IDs and checks where useful. For an incompatible change, add `!` before the colon and describe the migration in a `BREAKING CHANGE:` footer.

## Local setup

Run these commands once from the root of a fresh clone to enable the [message check](.githooks/commit-msg) and [editor template](.gitmessage) in that repository.

```sh
git config --local core.hooksPath .githooks
git config --local commit.template .gitmessage
```

The hook checks the type, optional scope, optional breaking-change marker and nonempty summary. It accepts Git's generated merge, revert and autosquash subjects. Review the staged changes with `git diff --cached --check` and `git diff --cached` before committing.
