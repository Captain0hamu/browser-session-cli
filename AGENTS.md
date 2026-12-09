# Project instructions

- This repository implements the native C17 `bsess` CLI. Read the current
  validation record before claiming build, browser, or protocol compatibility.
- Do not start implementation unless the user explicitly requests it. Submitting
  the implementation goal in `docs/GOAL_PROMPT.ja.md` is such a request.
- Read `docs/README.ja.md`, `docs/DESIGN.ja.md`, the active goal, and its
  phase-specific specification before implementing. `docs/ROADMAP.ja.md` defines
  sequencing, not permission to implement every future phase in one loop.
- The current verified baseline is native C17 on Linux/NixOS x86_64, Firefox,
  and actual Google Chrome. Add another OS/architecture only in an explicit
  porting goal. Do not silently replace Chrome with Chromium or C with Python/C++.
- Keep Japanese documentation and English code identifiers, comments, and CLI
  strings. Keep `bsess` until the roadmap's explicit branding phase; do not
  rename the executable/repository while implementing the UX phase.
- Never commit real browser profiles, credentials, cookie/token values, request
  captures, personal URLs, or secret-bearing logs. Test fixtures must be synthetic.
- Do not modify the existing `firefox-local` installation or NixOS configuration
  without a separate explicit request.
- Keep candidate identification distinct from authenticated server validation.
  `fetch` is extraction, not an HTTP request.
- Do not claim a build, speedup, browser capability, successful authentication, or
  runtime compatibility unless it was actually measured.
