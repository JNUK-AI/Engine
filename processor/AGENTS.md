# Working on Engine Processor

These instructions apply to the `processor/` tree. It has its own CMake project,
SysML model and tests. Run commands from this directory. The parent Engine
presets do not build or test Processor.

Read [the architecture](ARCHITECTURE.md) for ownership and data flow and the
[README](README.md) for the supported media profile and example.

## Change workflow

1. **Start with the model.** Identify the affected `Pxx` requirement in
   [Processor.sysml](model/Processor.sysml). For changed behaviour, update the
   contract, allocation and verification objective first. Record design decisions,
   compatibility and failure modes in the [design authority record](docs/DesignAuthority.md).
   For a regression, use the existing requirement when it already covers the case.
2. **Write the failing test.** Run the focused suite and confirm the intended
   failure. Use the local [test helpers](tests/Test.h). Match suite names to
   SysML verification definitions. Register new executable suites in
   [Main.cpp](tests/Main.cpp) and [CMakeLists.txt](CMakeLists.txt), and update
   the verification map.
3. **Implement and refactor.** Make the smallest coherent change that passes the
   test. Keep public contracts, the model, the documented profile and the example
   consistent. Recheck malformed input and state transitions where applicable.
4. **Verify and report.** Run focused and full tests, then the relevant checks
   below. Report requirement IDs, commands, failures and unverified cases.
   Record only observed evidence. The project owner decides release acceptance.

For documentation-only changes, check claims, commands and relative links
against the current tree. Leave the verification record unchanged unless there
is new evidence to record.

## Implementation rules

- Use C++23 with extensions disabled and WebKit style from [.clang-format](.clang-format).
  Prefer small functions, descriptive names, RAII and explicit ownership.
  Use Doxygen for contracts, units, lifetimes, failure behaviour and state changes.
  Explain non-obvious bit layouts and timing decisions inline.
- Keep the library and tests standard-library-only. The sole permitted third-party
  library is `libOpenCL`, currently unused. If adding acceleration, model the
  change first and retain CPU verification. Keep the dependency check meaningful.
- Use only project media code for fixtures, processing and verification. Do not
  invoke external encoders, decoders, players or probes. Include literal vectors
  or analytically expected values so paired implementations cannot conceal the
  same mistake.
- Bound lengths, counts and offsets before allocation or access. Test truncation,
  unsupported features and recovery after rejected input. Keep generated files,
  new fixture outputs and build products under `build/`. Preserve existing media.

## Build and verify

```sh
cmake -S . -B build/dev -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/dev --parallel
ctest --test-dir build/dev --output-on-failure
```

Choose a focused check for the area you changed.

```sh
# QuickTime tables, bounds and writing
ctest --test-dir build/dev -R '^Processor[.](Input|Bounds|OutputMovie)$' --output-on-failure
# AVC, AAC and codec state
ctest --test-dir build/dev -R '^Processor[.](Pictures|Sound|Lifecycle)$' --output-on-failure
# Filters and selective processing
ctest --test-dir build/dev -R '^Processor[.](Filtering|Processing)$' --output-on-failure
# Language level and dependencies
ctest --test-dir build/dev -R '^Processor[.]Independence$' --output-on-failure
```

CMake registers `Processor.Model` when it finds the SysML CLI. In this checkout
the parent build supplies it at `../build/model-tools/bin/sysml`. For another
installation, set `-DPROCESSOR_SYSML=/path/to/sysml` at configure time and use
that executable for both model commands.

```sh
../build/model-tools/bin/sysml check model
../build/model-tools/bin/sysml validate --profile sysml-2.0-requirements-structure-v1 model
clang-format --dry-run --Werror include/processor/*.h src/*.h src/*.cpp tests/*.h tests/*.cpp examples/*.cpp
doxygen Doxyfile
```

For implementation changes, also run the [instrumented build](README.md#design-and-verification).
The model checker validates requirements structure. Executable assertions
provide the evidence for media behaviour.
