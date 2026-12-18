# Contributing to Engine

Follow [the engine workflow](AGENTS.md) when changing the model, implementation or tests.

## Build and test

Install the [build dependencies](README.md#dependencies) and GoogleTest. The `headless` preset uses Mesa software rendering. The format target requires clang-format.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target check-format api
```

Use `ctest --preset headless -LE demo` for Engine checks alone or `-L demo` for demonstration checks. Configure with `-DENGINE_BUILD_DEMO_TESTS=OFF` to omit the demonstration targets.

Top-level builds run `check-source` automatically. The [checker](cmake/CheckSource.py) reads Doxygen XML and reports incomplete documentation and ambiguous `auto` declarations across first-party projects, examples and tests. Run it separately with `cmake --build --preset dev --target check-source`. The `api` target writes the reference to `build/api/html/index.html`.

The `sanitize` preset uses `/usr/bin/clang++`. The optional SysML CLI enables two more model checks. See [verification](docs/Verification.md) for details.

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
