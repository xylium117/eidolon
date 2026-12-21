## Summary

<!-- Describe what this PR changes and why. Ensure the PR title follows .gitmessage: <type>(<scope>): <summary> -->

## Type of Change

- [ ] `feat`: New simulation, rendering, genetics, or UI feature
- [ ] `fix`: Bug fix, numerical stability, or balance correction
- [ ] `perf`: Performance optimization (SIMD, SoA, spatial grid, GPU)
- [ ] `refactor`: Code restructuring without behaviour change
- [ ] `docs`: Documentation, mathematical models, or `CHANGELOG.md` update
- [ ] `test`: CTest unit, integration, or ecological tests
- [ ] `build` / `ci`: CMake, vcpkg, or GitHub Actions workflow changes

## Verification Checklist

- [ ] Built cleanly with zero new compiler warnings (`/W4` on MSVC or `-Wall -Wextra -Wpedantic` on GCC/Clang)
- [ ] All 9 CTest suites pass (`ctest --test-dir build_tests -C Release --output-on-failure`)
- [ ] Single-threaded vs. multi-threaded determinism verified (`test_simulation`)
- [ ] Updated `CHANGELOG.md` and `docs/` if user-facing behaviour or checkpoint format changed
