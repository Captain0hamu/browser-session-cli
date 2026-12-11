# seshpeek

![seshpeek](assets/brand/logo.svg)

[日本語](README.md) · [Build](BUILDING.md) · [Architecture](ARCHITECTURE.md) · [Contributing](CONTRIBUTING.md)

**Follow browser tabs, cookie scopes, and session candidates without leaving your terminal.**

`seshpeek` is a native C17 CLI for inspecting persisted browser data and dedicated managed instances.
Its built-in TUI, `seshui`, takes you from browser → profile → tab → session candidates or cookies.

## See the TUI

![Real seshui interaction with synthetic data only](assets/demo/tui.gif)

The demo uses only `.test` domains and dummy cookies—not a real browser profile or credentials.
Values are hidden by default in the TUI. Press `?` for controls.

After cloning, try it without a real profile (Nix):

```bash
./dev test --nix --test integration
./dev demo --nix -- --binary build-dev/nix/normal/seshpeek --run
```

## Use cases

- **Find tabs:** list persisted Firefox tabs or pipe their URLs into another tool.
- **Understand scope:** inspect cookies without losing domain, path, container, or partition distinctions.
- **Inspect candidates:** see session / CSRF candidates and the naming rules behind them.
- **Automate:** choose readable terminal output, JSON, or NDJSON.

```bash
seshpeek tabs
seshpeek urls
seshpeek session --pick
seshpeek cookies https://example.test/ --name sessionid
seshpeek session https://example.test/ --json --redact
```

## Design, not promises

- **Native C17:** no Python runtime or external picker required by the CLI / TUI.
- **Candidates are not authentication:** extraction does not prove server acceptance.
- **Scope stays intact:** equal names do not collapse distinct cookies; unknown metadata stays unknown.
- **Typed selection and classification:** shared Cookie metadata and explicit domain ownership, with JSON handled at the boundary.
- **A short development path:** `./dev test` handles local testing; immutable SHA pairing belongs to CI / releases.

`fetch` extracts data. It does not send authenticated HTTP requests, refresh tokens, or collect DOM / browser storage.
Offline inspection sees persisted disk records, not necessarily private, memory-only, or unflushed state.
See [Architecture](ARCHITECTURE.md) for the typed / JSON migration boundary.

## Install

### Linux x86_64 — latest published release

```bash
curl -fLo seshpeek-install.sh https://github.com/Captain0hamu/seshpeek/releases/latest/download/install.sh
sh seshpeek-install.sh --prefix "$HOME/.local" --path auto --shell bash
export PATH="$HOME/.local/bin:$PATH"
seshui
```

Requires Linux 5.3+, curl, GNU-compatible tools, flock, and timeout.

### Nix — Linux x86_64 / aarch64

```bash
nix profile install github:Captain0hamu/seshpeek
seshui
```

One-off use:

```bash
nix run github:Captain0hamu/seshpeek -- --help
nix run github:Captain0hamu/seshpeek#seshui
```

Linux builds support Firefox and conditional Chrome inspection. Experimental macOS support is Firefox offline only.
Real Google Chrome on aarch64 is unverified; Windows is unsupported. Chrome offline support depends on key storage and encryption format.
See [Build](BUILDING.md) for dependencies and source builds, and `seshpeek --help` for commands.
The development branch and latest published release may differ: check [Releases](https://github.com/Captain0hamu/seshpeek/releases).

Uninstall an installer-managed installation:

```bash
sh seshpeek-install.sh --prefix "$HOME/.local" --uninstall
```

[MIT License](LICENSE)
