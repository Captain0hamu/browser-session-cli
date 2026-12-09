# Project instructions

- This initial repository contains design documents only. There is no executable,
  build, dependency lock, browser launcher, or completion implementation yet.
- Do not start implementation unless the user explicitly requests it. Submitting
  the implementation goal in `docs/GOAL_PROMPT.ja.md` is such a request.
- Read `docs/DESIGN.ja.md`, `docs/FEATURES.ja.md`, and the user's adopted-feature
  section before implementing. Unselected proposals are not requirements.
- Target native C17 on Linux/NixOS, Firefox, and actual Google Chrome. Do not
  silently replace Chrome with Chromium or C with Python/C++.
- Keep Japanese documentation and English code identifiers, comments, and CLI
  strings. Use the proposed executable name `bsess` unless the user changes it.
- Never commit real browser profiles, credentials, cookie/token values, request
  captures, personal URLs, or secret-bearing logs. Test fixtures must be synthetic.
- Do not modify the existing `firefox-local` installation or NixOS configuration
  without a separate explicit request.
- Keep candidate identification distinct from authenticated server validation.
  `fetch` is extraction, not an HTTP request.
- Do not claim a build, speedup, browser capability, successful authentication, or
  runtime compatibility unless it was actually measured.
