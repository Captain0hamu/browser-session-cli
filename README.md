# seshpeek

![seshpeek](assets/brand/logo.svg)

[English](README.en.md) · [Build](BUILDING.md) · [Architecture](ARCHITECTURE.md) · [Contributing](CONTRIBUTING.md)


ブラウザーの保存済みデータや専用 managed instance を調べる C17 CLI。
自前の TUI `seshui` では、ブラウザー → profile → タブ → session 候補 / Cookie を選んで確認できます。

## TUI

![合成データだけを使った seshui の実操作](assets/demo/tui.gif)

TUI は値を既定で伏せ、`?` で操作説明を表示します。

Nix向けの実profileを使わないテスト用:

```bash
./dev test --nix --test integration
./dev demo --nix -- --binary build-dev/nix/normal/seshpeek --run
```

## 使用例

- **タブを整理する** — 保存済み Firefox タブを列挙し、URL をパイプへ渡す。
- **scope の違いを調べる** — domain / path / container / partition を混同せず Cookie を確認する。
- **session 候補を調べる** — framework の既定名や汎用名による候補と根拠を確認する。
- **スクリプトへつなぐ** — 人向けの表示と JSON / NDJSON を用途で選ぶ。

```bash
seshpeek tabs
seshpeek urls
seshpeek session --pick
seshpeek cookies https://example.test/ --name sessionid
seshpeek session https://example.test/ --json --redact
```

![seshpeek CLI demo](assets/demo/cli.gif)

## インストール

### Linux x86_64

```bash
curl -fLo seshpeek-install.sh https://github.com/Captain0hamu/seshpeek/releases/latest/download/install.sh
sh seshpeek-install.sh --prefix "$HOME/.local" --path auto --shell bash
export PATH="$HOME/.local/bin:$PATH"
seshui
```

Requires：Linux 5.3+、curl、GNU 系ツール、flock、timeout。

### Nix — Linux x86_64 / aarch64

```bash
nix profile install github:Captain0hamu/seshpeek
seshui
```

一時利用:

```bash
nix run github:Captain0hamu/seshpeek -- --help
nix run github:Captain0hamu/seshpeek#seshui
```

ソース build・macOS・対応範囲は [Build](BUILDING.md)、詳細操作は `seshpeek --help`。
公開最新版と開発 branch の機能は同一とは限りません。[Releases](https://github.com/Captain0hamu/seshpeek/releases) で版を確認してください。

アンインストール:

```bash
sh seshpeek-install.sh --prefix "$HOME/.local" --uninstall
```

[MIT License](LICENSE)
