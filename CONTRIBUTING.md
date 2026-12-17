# Contributing to Engine

Follow [the engine workflow](AGENTS.md) or [the processor workflow](processor/AGENTS.md) for the area you change.

## Commit messages

Use Conventional Commits. Keep each commit focused on one change and include its tests and documentation. Write an imperative subject and aim for 72 characters or fewer.

```text
feat(editor): add camera framing
fix(processor): reject truncated sample tables
test(control): cover stale edit revisions
docs: explain the two build workflows
feat(project)!: change the world file format
```

Choose `feat` for a capability, `fix` for a correction, or `revert` for a reversal. For other work use `docs`, `test`, `refactor`, `perf`, `build`, `ci`, `style` or `chore`.

The scope is optional. Use lowercase letters and digits with hyphens or dots between words. Prefer a stable subsystem name such as `core`, `renderer`, `editor`, `player`, `control` or `processor`.

Separate the body from the subject with a blank line. Explain why the change matters and cite relevant SysML requirement IDs and checks where useful. For an incompatible change, add `!` before the colon and describe the migration in a `BREAKING CHANGE:` footer.

## Local setup

Run these commands once from the root of a fresh clone to enable the [message check](.githooks/commit-msg) and [editor template](.gitmessage) in that repository.

```sh
git config --local core.hooksPath .githooks
git config --local commit.template .gitmessage
```

The hook checks the type, optional scope, optional breaking-change marker and nonempty summary. It accepts Git's generated merge, revert and autosquash subjects. Review the staged changes with `git diff --cached --check` and `git diff --cached` before committing.
