# Contributing to Orion

Follow [the engine workflow](AGENTS.md) when changing the model, implementation or tests.

## Build and test

Install the [build dependencies](README.md#dependencies) and GoogleTest. The `headless` preset uses Mesa software rendering. The format target requires clang-format.

Use Python 3.11+ and the Vanguard submodule at `tools/vanguard` (`git submodule update --init --recursive`) with `vanguard_register_gtest`. To use another location, configure with `cmake --preset dev -DVANGUARD_DIR=/path/to/Vanguard`.

Vanguard reads the [project profile](vanguard.toml) and lists active suites from the built test programs. Run `cmake --build --preset dev --target trace` to check links and pinned declarations. The `check-format` target passes the same source list as `check-source` to Vanguard. CTest runs the behavioural tests separately.

### Formal verification

Use [Vanguard](https://github.com/JNUK-AI/Vanguard.git) with the code-standards command and `clang++` on `PATH`. Run `python3 tools/vanguard/vanguard.py code-standards . build/dev --json-out build/dev/standards.json` for file and line diagnostics. The same rules apply during sysml-verify. Check both file counts against the first-party source inventory. A successful trace alone establishes only the model links.

Run `cmake --build --preset dev --target verify_all` after configuration to check compiled links and run Vanguard’s formal pipeline. CTest also runs `sysml_verify`. The [verification boundary](verification/TCB.md) describes the proved transitions and assumptions. Every requirement needs a distinct `verification/smt/Rnn.py` module. Put the precise model property in both its docstring and the corresponding SysML `proofScope`. Keep the GoogleTest objective in the same verification definition.

Use the pinned Vanguard driver for four Z3 queries per requirement.
Keep the scope in the proof module and model identical.
The checker rejects a counterexample to the claim and requires a valid witness.
It also requires a failing case and a passing case for the mutation.

Use `mutant` for a faulty rule within the original domain.
Use `mutant_domain` to test the original claim after relaxing a specific assumption.
Retain the original domain and document the relaxed guard.
Do not add unrelated switches to make a mutant feasible.

Missing evidence, unknown results and timeouts fail verification.
The report records all four queries in `smt2`, including `mutant_feasible`.
Replay an individual query with `z3 -in -smt2`.

Run individual obligations through the driver with the pinned interpreter. Running an obligation directly only constructs expressions.

```sh
"${VANGUARD_TOOLS_DIR:-.cache/verify-tools}/z3-venv/bin/python" tools/vanguard/verification/check_obligation.py verification/smt/R01.py
```

The [lock](verification/toolchain.lock) pins Syster, Z3, TLC and ESBMC. The current Linux lock uses the Python 3.14 Z3 environment. Use `VANGUARD_TOOLS_DIR` to point at a provisioned cache, or link `.cache/verify-tools` to it. For a new sibling setup, install the pinned Syster and ESBMC binaries on `PATH`, Java and Python 3.14. Set `SYSTER_STDLIB_PATH` to the `sysml.library` directory from `syster-base-0.5.1-alpha`. Set up the shared cache once from either project.

```sh
export VANGUARD_TOOLS_DIR="$(realpath tools/vanguard)/.cache/verify-tools"
python3.14 tools/vanguard/scripts/provision_tools.py
ln -s "$(command -v esbmc)" "$VANGUARD_TOOLS_DIR/bin/esbmc"
ln -s "$SYSTER_STDLIB_PATH" "$VANGUARD_TOOLS_DIR/sysml.library"
```

Keep the environment variable set in subsequent shells or use the local cache link. Review tool upgrades against both project locks. The report and matrix go to `build/dev/verification/`. A passing file audit covers the configured implementation files. It does not establish functional correctness of every symbol.

### Planned utility requirements

Run `python3 -B verification/check_utility_proposals.py` with the [SysML CLI](docs/Verification.md) and the `tools/vanguard` submodule. It checks the [promotion map](ARCHITECTURE.md#verification-map) for `U01`–`U116` against 231 active utility requirements through Phase 26. The repository promoted all current proposals.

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

Run these commands once from the repository root to install the pinned Vanguard Git hooks (`pre-commit`, `commit-msg`, `pre-push`). Also configure the commit editor template.

```sh
git submodule update --init --recursive
cmake --preset dev
cmake --build --preset dev --target install-hooks
git config --local commit.template .gitmessage
```

The hooks use the `[hooks]` policy in [vanguard.toml](vanguard.toml). The installation target installs Vanguard’s hooks and then copies Orion’s pre-push launcher. Run it again to update an existing installation.

The pre-push hook reads the Python and Vanguard paths from `build/dev/pre-push.paths`. CMake refreshes this file whenever you configure the dev preset. Select a Python environment with NumPy and Shapely for the feature tests. For example, run `cmake --preset dev -DPython3_EXECUTABLE=/path/to/venv/bin/python`. You can then push from any shell without activating that environment.

Use the Vanguard CLI commands directly during development.

```sh
python3 tools/vanguard/vanguard.py format .
python3 tools/vanguard/vanguard.py dag .
python3 tools/vanguard/vanguard.py code-standards . build/dev
python3 tools/vanguard/vanguard.py ste100 . build/dev
python3 tools/vanguard/vanguard.py commit-report . --init --staged --slug <topic>
python3 tools/vanguard/vanguard.py commit-report . --staged --commit-msg-file .git/COMMIT_EDITMSG
python3 tools/vanguard/vanguard.py sysml-verify . build/dev
```

Review the staged changes with `git diff --cached --check` and `git diff --cached` before committing.
