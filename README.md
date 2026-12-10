# seshpeek

![seshpeek — purple terminal wordmark with an angular bracketed eye](assets/brand/logo.svg)

**Browser session を、必要な scope だけ。**

[![CI](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml/badge.svg)](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml)
[![Release: 0.3.0](https://img.shields.io/badge/release-0.3.0-384b68.svg)](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](https://github.com/Captain0hamu/seshpeek/blob/main/LICENSE)

Firefox / Google Chrome の tab・Cookie・認証/CSRF 関連候補を調査する native C17 CLI。
自分の環境や許可されたセキュリティ検証で、profile → URL / tab / context を絞り、
候補の根拠と制限を terminal または JSON で確認します。

[Quickstart](#quickstart) · [使い方](#使い方) · [対応状況](#対応状況) · [日本語 reference](docs/CLI.ja.md)

## Features

- **Scope first** — Profile → URL / tab / context を指定。Cookie の domain / path / container / partition を保持。
- **Session recon** — 認証・CSRF 関連の候補と根拠を確認。抽出と server 上の認証成立は別扱い。
- **Offline / managed live** — Firefox の保存済み snapshot と専用 browser の BiDi、実 Google Chrome の CDP / 条件付き offline Cookie。
- **Terminal / JSON** — 短い tab ref、明示的な TTY picker、共有用 `--redact`、ANSI-free JSON / NDJSON。
- **Native C17** — Nix 不要の CMake build。Linux の検証範囲と macOS arm64 / Intel の実験的 Firefox offline は[対応状況](#対応状況)で区別。
- **Shell ready** — Bash / Zsh / Fish 補完。旧 `bsess` / flag-only / `extract` も互換入口として維持。

## Quickstart

### 1. 配布 binary → ユーザー領域

[0.3.0 — Linux x86_64](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0) を公開済み。
固定 version の installer を保存し、**内容を読んでから**実行します。`curl | sh` は使いません。

導入先は既定で `$HOME/.local`、実行ファイルは `$HOME/.local/bin/seshpeek`（旧名 `bsess` も維持）。
0.3.0 の installer は PATH を自動編集しません。現在の shell では次を実行します。

```bash
curl -fL -o seshpeek-install-0.3.0.sh \
  https://github.com/Captain0hamu/seshpeek/releases/download/v0.3.0/install.sh
less seshpeek-install-0.3.0.sh
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local" --dry-run
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

公開 assets の HTTPS 取得・checksum と実 network install を検証しました。
Unsigned checksum は署名ではありません。要件・local assets・PATH 永続化は [Install](docs/INSTALL.ja.md) へ。
**開発版 main の installer は PATH 自動設定を実装済み**（既定 `--path auto`）。
公開0.3.0の script にはないため、version を混同しないでください。
Home Manager 等で shell 設定を管理する場合は、開発版でも `--path print` / `none` と宣言的な設定を使います。

### 2. Source → native build / install — Linux

Nix は不要です。まず [Debian / Ubuntu・Fedora・Alpine の依存導入手順](docs/BUILDING.ja.md) で
C17 compiler、CMake、pkg-config、SQLite / LZ4 / Jansson / curl / OpenSSL / GIO を準備してください。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

Managed live backend には WebSocket 対応 libcurl と対象 browser、Firefox には geckodriver も必要です。
通常の native build は依存 library のある環境向けで、単体配布 binary とは別です。
Source install は shell 設定を変更しません。PATH の永続化は [手動設定](docs/INSTALL.ja.md#path-を通す) へ。
macOS は **Firefox offline 限定の実験版**。Arm64 / x86_64 の native CI で build と synthetic tests を通過しました。
[Homebrew + CMake 手順](docs/BUILDING.ja.md#macos--実験的-firefox-offline) を使います。
Live / Chrome / Keychain、Mac 向け配布 binary・installer は未提供です。

### 3. Nix — Linux の任意経路

```bash
nix run . -- --help       # Checkout から一時実行
nix profile install .    # ユーザー profile へ導入
seshpeek --help
```

開発には `nix develop` と上記の CMake 手順を使えます。NixOS の system 設定変更は不要です。
Flake の対象は Linux x86_64 / aarch64。macOS は上記 Homebrew 経路を使ってください。
通常の Nix executable を単体コピーしても portable 配布にはなりません。

### 使い方

```bash
# Profile と保存済み tab を確認（browser 省略時は Firefox）
seshpeek profiles
seshpeek tabs
seshpeek urls

# 一つの URL に関連する認証・CSRF 候補
seshpeek session https://example.test/

# tabs に表示された短 ref を指定、または明示的に対話選択
seshpeek session --tab 1:2
seshpeek session --pick

# 対象 scope の Cookie records。名前は完全一致
seshpeek cookies --url https://example.test/ --name sessionid

# 共有用の伏せ字付き構造化出力
seshpeek session https://example.test/ --json --redact
```

`1:2` は実際の `tabs` の ref に置き換えます。有効期限は300秒で、profile/context/snapshot に束縛されます。
期限切れ・snapshot 変更時は `tabs` を再実行してください。`--pick` は TTY でのみ動作します。
Profile が曖昧なら `profiles` で確認し、`--profile ID_OR_PATH` を指定します。
Target を省略しても、全サイトの抽出へ進みません。

### Google Chrome — offline

明示した profile と URL の保存済み Cookie を調査します。鍵は通常の OS API から、
既存かつ unlock 済みの Secret Service / KWallet5/6 項目を読みます。

```bash
seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --json
seshpeek cookies https://example.test/ -b chrome --backend offline \
  --profile '/path/to/profile' --key-store secret-service --redact
```

自動 unlock、鍵の作成・export、basic/空鍵への fallback は行いません。
対応 cipher と権限の条件は [Chrome offline](docs/CHROME_OFFLINE.ja.md) を参照してください。

### Managed browser — live

既存 browser には暗黙接続せず、専用 temporary profile を明示起動します。

```bash
seshpeek browser launch chrome --temporary --json
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --json
seshpeek session -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' --redact
seshpeek browser stop -b chrome --instance 'INSTANCE_ID'
```

ID は実際の出力に置き換えます。ログインはユーザーが browser UI で行い、終了後はその一時 profile の状態を失います。
Browser 自身の起動・ページ取得・ログインは通信を伴います。

## 対応状況

**0.3.0 の配布 target は Linux x86_64。次の主軸は、Nix に依存しない複数 distro / CPU / macOS への移植です。**
Version と配布 target の正は [release.json](release.json)。公開0.3.0と main の移植作業は別に管理します。

| OS / CPU | 状態 | 確認した範囲 / 次の作業 |
|---|---|---|
| Linux / NixOS x86_64 | 検証済み | Native build・tests・専用 Firefox / 実 Google Chrome |
| Linux / Debian x86_64 | 検証済み | Native build・tests・browser / keyring、0.3.0 portable binary の移設 |
| その他の Linux distro / x86_64 | **IN PROGRESS** | 複数 distro での native / runtime 検証を拡大。包括的な対応保証なし |
| Linux / aarch64 | **IN PROGRESS** | Flake 出力を実装。Native ARM CI / browser の成功は未確認、0.3.0配布対象外 |
| macOS / arm64・x86_64 | **EXPERIMENTAL** | Firefox offline 限定。Native CI の build / synthetic tests 通過、Linux と同機能ではない |
| Windows | 対象外 | 今回の移植範囲には含めない |

Debian の検証には container を使っており、別 kernel や別 CPU の実機成功を意味しません。
Linux の kernel >=5.3 は pidfd API の前提で、その最小 version での動作実測ではありません。
検証の詳細は [移植性](docs/PORTABILITY.ja.md) / [検証記録](docs/VALIDATION.ja.md)、
進行中の範囲は [移植 goal](docs/GOAL_PORTABILITY.ja.md) を参照してください。

| 機能 | Firefox offline | Firefox managed | Chrome managed | Chrome offline |
|---|---|---|---|---|
| Tab / URL | 保存済み snapshot | BiDi | CDP | 未対応 |
| Cookie | SQLite | BiDi が返す範囲 | CDP が返す範囲 | 保存済み DB + WAL |
| Memory-only Cookie | 取得不可 | Protocol の範囲 | Protocol の範囲 | 取得不可 |
| 専用 browser 起動・終了 | — | 対応 | 対応 | — |

OS / browser / key storage ごとの条件は [capability matrix](docs/CAPABILITIES.ja.md) を参照してください。
Chromium を実 Google Chrome の検証結果として扱いません。

## Scope & safety

- `session` は認証・CSRF の**候補**。Cookie の送信可否や server 上の認証成立を保証しません。
- `fetch` は抽出であり、HTTP request ではありません。認証付き HTTP 操作、token refresh、Cookie 注入、DOM/storage/header 収集は提供しません。
- 同名 Cookie、container、partition を保持します。`all` も指定 scope 内であり、全 profile / 全サイトの走査ではありません。
- `--redact` は共有用。実 Cookie・token・profile・個人 URL・秘密を含む出力を Git や通常ログへ保存しないでください。
- 旧 `bsess` / flag-only / `extract` は互換入口として維持します。[移行ガイド](docs/MIGRATION.ja.md) を参照してください。

JSON/NDJSON は ANSI-free、stdout はデータ、stderr は診断です。
Bash / Zsh / Fish の補完を提供します。詳細は `seshpeek help session` または [CLI reference](docs/CLI.ja.md) へ。

## 検証・開発

基本 tests は synthetic data のみ。Python 3 と suite ごとの依存を準備して有効化します。
実 browser smoke は専用 profile と loopback fixture による明示実行です。

```bash
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

実機 smoke・sanitizer・再現条件は [検証記録](docs/VALIDATION.ja.md)、
配布 artifact の build と依存 material は [配布資料](docs/DISTRIBUTION.ja.md) を参照してください。
既存の `firefox-local` や NixOS 設定は変更しません。

## Reference

| 資料 | 内容 |
|---|---|
| [日本語ドキュメント入口](docs/README.ja.md) | 仕様・実測・開発段階の読み分け |
| [CLI reference](docs/CLI.ja.md) | Options、出力、補完、exit codes |
| [Capabilities](docs/CAPABILITIES.ja.md) / [Chrome offline](docs/CHROME_OFFLINE.ja.md) | Backend と OS key storage の範囲 |
| [Portability](docs/PORTABILITY.ja.md) / [移植 goal](docs/GOAL_PORTABILITY.ja.md) | 対応環境・移植対象・検証条件 |
| [Install](docs/INSTALL.ja.md) / [Migration](docs/MIGRATION.ja.md) | 導入・rollback・uninstall・旧名互換 |
| [Native build](docs/BUILDING.ja.md) | Distro 別依存導入・source install・任意の Nix |
| [Validation](docs/VALIDATION.ja.md) / [Benchmark](docs/BENCHMARK.ja.md) | 実測と再現手順 |
| [Design](docs/DESIGN.ja.md) / [Roadmap](docs/ROADMAP.ja.md) | Architecture と段階ごとの gate |

本体は [MIT](LICENSE)。Static dependencies の license / notices / source / relink 条件は別です。
[Third-party policy](docs/THIRD_PARTY.ja.md) を参照してください。
