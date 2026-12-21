# Contributing to Eidolon

Thank you for your interest in contributing to **Eidolon**.

## Principles

1. **Core engine stays in portable C17** — no C++, Python, or JavaScript replacements for simulation logic.
2. **Determinism first** — use the subsystem `eid_rng_streams_t` streams; never call `rand()`.
3. **Zero per-tick heap allocations** — pre-allocate pools, arenas, and scratch buffers during initialization.
4. **No fabricated data** — benchmarks, metrics, and test outcomes must reflect real executions.
5. **Clean separation** — simulation core must build and pass all tests in headless mode without GPU or database SDKs.

## Development Workflow

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Pull Request Checklist

- Code compiles cleanly with `-Wall -Wextra -Wpedantic` (GCC/Clang) and `/W4` (MSVC).
- All existing and newly added CTest suites pass.
- Public headers document API contracts and units.
- `CHANGELOG.md` is updated for user-facing or architectural changes.
