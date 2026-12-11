# seshpeek

![seshpeek](assets/brand/logo.svg)

[English](README.en.md) · [Build](BUILDING.md) · [Architecture](ARCHITECTURE.md) · [Contributing](CONTRIBUTING.md)

**ブラウザーの「どのタブ・どの scope・どの Cookie？」を、ターミナルからたどる。**

`seshpeek` はブラウザーの保存済みデータや専用 managed instance を調べる C17 CLI。
自前の TUI `seshui` では、ブラウザー → profile → タブ → session 候補 / Cookie を選んで確認できます。

## 触って分かる TUI

![合成データだけを使った seshui の実操作](assets/demo/tui.gif)

デモは `.test` ドメインとダミー Cookie のみ。実 profile・実認証情報は使用しません。
TUI は値を既定で伏せ、`?` で操作説明を表示します。

clone 後、実 profile を使わず試す（Nix）:

```bash
./dev test --nix --test integration
./dev demo --nix -- --binary build-dev/nix/normal/seshpeek --run
```

## こんなときに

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

## 設計の特徴と限界

- **native C17** — CLI / TUI に Python runtime や外部 picker は不要。
- **読み取りと判定を分離** — session 候補はログイン成立の証明ではありません。
- **scope を保持** — 同名 Cookie を一つの辞書に潰さず、不明な情報を推測で埋めません。
- **型のある判定処理** — Cookie 選択と session 判定で metadata を共有し、JSON は境界で扱います。
- **通常開発は短い導線** — clone 後の tests は `./dev test`。厳密な SHA 固定は CI / 配布側の責務です。

`fetch` は抽出です。認証 HTTP request、token refresh、DOM / browser storage の取得は行いません。
offline データは disk に保存された範囲だけで、private / memory-only / 未flush の状態を含むとは限りません。
内部の型と JSON の移行境界は [Architecture](ARCHITECTURE.md) に記載しています。

## インストール

### Linux x86_64 — 公開最新版

```bash
curl -fLo seshpeek-install.sh https://github.com/Captain0hamu/seshpeek/releases/latest/download/install.sh
sh seshpeek-install.sh --prefix "$HOME/.local" --path auto --shell bash
export PATH="$HOME/.local/bin:$PATH"
seshui
```

要：Linux 5.3+、curl、GNU 系ツール、flock、timeout。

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

アンインストール（上の installer を使った導入）:

```bash
sh seshpeek-install.sh --prefix "$HOME/.local" --uninstall
```

[MIT License](LICENSE)
