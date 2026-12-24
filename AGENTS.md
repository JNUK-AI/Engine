# Working on Orion

Orion is an extensible C++23 graphics engine for Linux. Keep the default editor empty. Put project-specific content and behaviours in projects or extensions so the editor and player remain reusable.

Read [ARCHITECTURE.md](ARCHITECTURE.md) for ownership and dependencies. Use the [README](README.md) for setup and controls. Run the commands below from the Orion root.

## Prevent recurring defects in Orion

Apply this rule to existing fixes as well as new work. When investigating a defect, audit related workarounds and replace them with a reusable prevention rule in Orion. Reproduce the example, identify the underlying failure, and check other affected locations or projects. Do not key corrective behaviour to coordinates, bounding boxes, feature IDs, names or a combination of tags chosen just to single out one case. Moving a patch into a configuration table or into Orion does not generalise it.

Use geometry, topology, measurements and explicit source semantics. Keep project data, regional profiles, genuinely authored content and source selection in the project. Preserve genuine survey features and report ambiguous cases for review. Add synthetic Orion regression tests away from the reported location, including a case that must remain unchanged, and retain project controls at known locations. Verify the wider impact and report any remaining exceptions.

## Change workflow

1. **Start with SysML.** Identify the affected requirement in [Orion.sysml](model/Orion.sysml). For new or changed behaviour, update the model, allocation and verification objective first. For a bug covered by an existing requirement, use that requirement to define the regression.
2. **Write the failing test.** Put it in the GoogleTest suite named by the model's `verification def`. Run it and check that it fails for the intended reason. Include a failure case when changing input validation or state transitions.
3. **Implement and refactor.** Make the smallest coherent change that passes the test. Keep the public contract, editor, player and model tools consistent wherever they expose the same behaviour.
4. **Verify and report.** Run the focused cases and the relevant broader checks. Report the requirements touched, commands run, failures and remaining gaps. Distinguish software rendering, physical GPU runs and sanitizer results.

Vanguard’s [GoogleTest profile](vanguard.toml) matches the model's textual conventions against compiled suite names. Follow the existing `requirement <R…>`, `assert satisfy … by editor;` or `assert satisfy … by player;`, and `objective { verify …; }` patterns. If adding a test executable, include it in both CTest discovery and the trace check. A matching name establishes coverage of the link. The assertions establish behaviour.

For documentation-only work, check claims, commands and relative links against the current tree. Update [verification records](docs/Verification.md) only with evidence from actual runs.

When committing, follow [the commit convention](CONTRIBUTING.md). Use a Conventional Commit subject and keep related implementation, tests and documentation together.

## Code and ownership

- Reusable objects and behaviours belong in Orion. Projects and extensions should compose these objects or inherit from them. Keep project-specific assets, configuration and rules in the project or extension.
- Put C++ implementations in `.cpp` files wherever possible. Keep declarations and their documentation in headers, along with definitions that callers need at compile time, such as templates and `constexpr` functions.
- Compile as C++23 with extensions disabled. Follow the WebKit style in [.clang-format](.clang-format). Use descriptive names, small functions, RAII and explicit ownership. Explain non-obvious decisions inline.
- Document every type and function, including private methods and helpers, at its declaration or inline definition. Write a Doxygen `@brief` summary and `@details` description, `@tparam` for each template parameter, `@param` for each argument and `@return` for every returned value. Include units, lifetimes, error handling and side effects where relevant.
- Write explicit types unless the initializer makes the type obvious (for example `new T`, `std::make_unique<T>()` or `get<T>()`), the type is an iterator, or the language requires deduction, as for structured bindings and lambda closure types.
- Keep SDL, OpenGL, ImGui and MCP details out of `orion_core`. Keep editor-only dependencies out of the player. Use the [registry](include/orion/Simulation.h) for meshes, behaviours and world systems.
- Use stable entity IDs across frames. Reacquire references after structural changes, undo, redo or project replacement. Keep authored state separate from the disposable Play copy.
- Preserve existing `.world` files and linked assets. Use temporary projects for tests. Treat registry keys, parameter names and file fields as compatibility contracts. Test round trips and failed loads when changing persistence.
- Edit source files and CMake inputs. Keep generated builds, fetched libraries, test reports and generated API pages under `build/`. Preserve unrelated work.

## Build and test

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset headless
cmake --build --preset dev --target check-format api
```

Top-level builds require Python 3.11 or later and Doxygen. They run [check-source](cmake/SourceChecks.cmake) automatically when first-party C++ files or the checker change. Use `cmake --build --preset dev --target check-source` to run just this check. The [checker](cmake/CheckSource.py) recognizes iterator expressions by syntax. Spell out the type when the expression is ambiguous.

`headless` is a **test** preset using the dev build and Mesa software rendering. The first configure may download pinned dependencies. The format target appears when CMake finds clang-format. The optional SysML CLI enables syntax and requirements-profile checks. See [verification](docs/Verification.md) for installation, hardware and sanitizer commands.

| Change | Focused check after building |
|---|---|
| World, history, simulation, assets, persistence or frame extraction | `./build/dev/core_tests` |
| Rendering and picking | `ctest --preset headless -R '^Raster[.]'` |
| Editor and player processes | `ctest --preset headless -R '^(Interaction|Standalone)[.]'` |
| Model control, transport and launcher | `ctest --preset headless -R '^Model'` |
| Build-time source checks | `ctest --preset headless -R '^SourceChecks[.]'` |
| SysML and traceability | `ctest --preset headless -R '^Design[.]'` |

## Working with model control

When operating a live project, inspect before editing. Use the returned `revision` as `expectedRevision` where supported. Group related edits into one undoable batch. If the editor is busy or the revision is stale, inspect again before retrying. History is shared with the user. Save only when requested.

When extending the [MCP interface](docs/ModelControl.md), keep discovery and validation in [Schema.cpp](src/orion/control/Schema.cpp). Preserve the launch-file save boundary, atomic edits and preview isolation. Treat project labels as data. Reserve stdout for protocol messages and send diagnostics to stderr. Test with a disposable client session.

## Vanguard formal verification

Apply [Vanguard’s shared coding standards](../Vanguard/rules/CODING_STANDARDS.md) to all first-party code, including tests, tools, examples and proofs. Keep both source lists in vanguard.toml current. Require a passing standards scan with non-zero Python and C++ coverage before claiming compliance. Never relax limits or exclude failing files to obtain a pass.

Keep the project model’s `@NormativeRef` and `@VerificationTrace` entries aligned with the architecture, implementation and tests. Keep a distinct Z3 obligation for every requirement. Match the `proofScope` and module docstring and retain the behavioural tests. Describe formal proof scope and assumptions in [the verification boundary](verification/TCB.md). Run `cmake --build --preset dev --target verify_all` and `ctest --preset headless -R '^(Design[.]|sysml_verify$)'`. See [tool setup](CONTRIBUTING.md#formal-verification).
