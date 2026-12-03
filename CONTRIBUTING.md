# Contributing

Thanks for your interest in PG2Mod. Before you open a PR or an issue, please read
`DISCLAIMER.md`. This is a research/engineering project; contributions must respect
that framing.

## Getting started

- Fork the repository and clone your fork.
- Build with MSVC x64 (see `README.md`).
- Work on a topic branch: `git checkout -b fix/thing`.

## Coding style

- Each tool is a single self-contained `.cpp` — keep it that way.
- C++17, MSVC x64. Use `uint64_t` from `<cstdint>` for widths.
- Comments explain *why*, not *what*.
- Keep dependencies to the Windows SDK only (no external libs).

## What to submit

- Fixes to the build commands or launcher are very welcome.
- Offset/analysis notes have a dedicated section — keep them build-specific and dated.
- Do **not** commit compiled `.exe`/`.dll` binaries, dumps, or logs (they are gitignored).

## Pull requests

1. Keep changes small and focused.
2. Add a concise PR description.
3. Make sure it builds clean with the commands in `README.md`.

## Reporting issues

Use the issue templates. Include: the PG2 build/version you're on, the tool involved,
and any log output.
