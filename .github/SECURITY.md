# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `2.3.x` | Yes |
| `2.0.x` – `2.2.x` | Security fixes only |
| `< 2.0.0` | No |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities.

Instead, report vulnerabilities privately via **GitHub Security Advisories** (`Security` tab &rarr; `Report a vulnerability` on `https://github.com/xylium117/eidolon`).

When reporting, please include:
- A clear description of the vulnerability and affected subsystem (e.g., `checkpoint.c` binary deserialization, `sqlite_store.c` persistence, `batch.c` JSON parsing, or `gui_app.cpp` / GLSL shaders).
- Minimal steps or a reproducible input/checkpoint/JSON file to trigger the issue.
- Compiler, OS, and sanitizer output (e.g., AddressSanitizer / UndefinedBehaviorSanitizer) if available.

## Response Timeline

- **Acknowledgment**: Within 48 hours of submission.
- **Triage & Assessment**: Within 5 business days.
- **Fix & Advisory**: Coordinated disclosure once a patch and regression test are verified.

## Security Scope & Hardening

Eidolon's C17 core is continuously tested with `-fsanitize=address,undefined` in CI and CodeQL static analysis, with strict bounds checks on `EID11` checkpoint headers, SoA pool indices, and parameterized SQLite queries.
