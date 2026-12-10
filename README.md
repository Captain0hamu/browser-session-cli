# seshpeek

![seshpeek — purple terminal wordmark with an angular bracketed eye](assets/brand/logo.svg)

[![CI](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml/badge.svg)](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml)
[![Release: 0.3.0](https://img.shields.io/badge/release-0.3.0-384b68.svg)](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Firefox / Google Chrome のタブや Cookie を調査し、認証や CSRF に関連する情報の候補を抽出する CLI / TUI ツール。
プロファイルと対象 URL を絞り込み、候補が選ばれた根拠をターミナルや JSON で確認できる。

[特徴](#特徴) · [インストール](#-インストール) · [使い方](#-使い方) · [対応状況](#-対応状況)

| コマンド | 用途 |
|---|---|
| `seshpeek` | CLI。対象や出力形式を指定して調査・スクリプト連携 |
| `seshui` | TUI。ブラウザー・調査対象・抽出項目を画面上で選択（開発版） |

旧名 `bsess` も CLI の互換コマンドとして利用できる。

## 特徴

- **対象を絞って調査** — プロファイル、URL、タブを指定できる（Cookie のドメイン、パス、コンテナー、パーティションの違いも保持）。
- **保存済みデータと起動中のブラウザーに対応** — Firefox の保存済みデータを読み取れるほか、専用に起動した Firefox / Google Chrome からも取得できる（Linux では条件付きで Chrome の保存済み Cookie にも対応）。
- **候補と根拠をまとめて表示** — 認証や CSRF に関係しそうな Cookie などを抽出する。**サーバー側での認証の自動検証は行わない。**
- **スクリプトに組み込みやすい出力** — JSON / NDJSON 出力、値を伏せる `--redact` オプション、Bash / Zsh / Fish の補完機能を備える。
- **ネイティブ実行** — CLI / TUI ともに C17 製。実行に Python や Node.js は不要。Linux では CMake または Nix、実験的な macOS 版では Homebrew と CMake でビルドできる。

## 📦 インストール

> [!NOTE]
> **公開版は 0.3.0（Linux x86_64・CLI のみ）。** `seshui` を含む開発版 0.4.0 は未リリース。
> 開発版の定義は [release.json](release.json)、公開済みの配布物は [Releases](https://github.com/Captain0hamu/seshpeek/releases) で確認できる。

| 導入方法 | 対象 | 利用できるコマンド |
|---|---|---|
| 1. 公開バイナリー | Linux x86_64 | `seshpeek`（0.3.0） |
| 2. ソースからビルド | Linux x86_64 / aarch64、実験的 macOS | `seshpeek` / `seshui`（開発版）※ |
| 3. Nix | Linux x86_64 / aarch64 | `seshpeek` / `seshui`（開発版）※ |

※ TUI は Linux x86_64 / aarch64、macOS の Apple Silicon / Intel で疑似端末テストを確認済み。macOS の取得機能は Firefox の保存済みデータに限定。

### 1. 公開バイナリー — Linux x86_64

導入先は `$HOME/.local`。公開版のインストーラーは PATH を自動設定しない。

```bash
curl -fL -o seshpeek-install-0.3.0.sh \
  https://github.com/Captain0hamu/seshpeek/releases/download/v0.3.0/install.sh
less seshpeek-install-0.3.0.sh
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local" --dry-run
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

インストーラーには POSIX sh、curl、GNU 系の基本コマンド、`flock`、`sha256sum` または `shasum` が必要。Alpine Linux の BusyBox だけでは動作要件を満たさない。
アンインストールする場合は、同じスクリプトに `--prefix "$HOME/.local" --uninstall` を指定して実行する。ARM 向けの公式配布バイナリーは未提供。

<details>
<summary>開発版インストーラーの PATH 設定（ローカルの配布ファイルを使う場合）</summary>

`main` ブランチの [install.sh](install.sh) は PATH の自動設定に対応している（**公開版 0.3.0 のスクリプトにはない機能**）。
開発版 0.4.0 に一致する配布ファイル一式を手元に用意した場合は、リポジトリ内で以下を実行できる。0.4.0 のネットワーク経由の配布はまだ行っていない。

```bash
sh ./install.sh --artifact-dir /absolute/path/to/verified-assets \
  --prefix "$HOME/.local" --path auto --shell bash
```

- `--shell` には `bash` / `zsh` / `fish` を指定できる（省略時は `$SHELL` から自動判定）。
- `--path auto` はシェル設定ファイルへの追記、`--path print` は設定コマンドの表示のみ、`--path none` は設定の省略を行う。
- 実行前の確認には `--dry-run` を使用できる。設定後は新しいターミナルを開いて反映させる。
- Home Manager などでシェル設定を管理している場合は、`print` または `none` を選択する。

</details>

### 2. ソースからビルドする — Linux

**必要要件:** C17 コンパイラー、CMake 3.20 以降、および以下の開発用パッケージ

<details>
<summary>依存パッケージの導入 — Debian / Ubuntu・Fedora・Alpine</summary>

```bash
# Debian / Ubuntu
sudo apt-get update
sudo apt-get install build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev

# Fedora
sudo dnf install gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel

# Alpine（ninja-build は community リポジトリにある）
sudo apk add build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

</details>

利用するディストリビューションのコマンドを実行したあと、ソースコードを取得してビルドする。

```bash
git clone https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
seshui
```

専用ブラウザーから取得する機能には、**WebSocket 対応の libcurl** と対象のブラウザーが必要。Firefox の場合は `geckodriver` も必要になる。
Ubuntu 24.04 の標準 curl 8.5 は WebSocket に非対応のため、保存済みデータの読み取りのみ利用できる。専用ブラウザーを使う場合は WebSocket 対応の curl、または下記の Nix 環境を利用する。

<details>
<summary>macOS のビルド手順 — 実験的な Firefox 対応</summary>

対応しているのは Apple Silicon / Intel 環境の **Firefox の保存済みデータ**のみ（Chrome / Keychain、専用ブラウザーの起動・取得には未対応）。
0.3.0 ではなく `main` ブランチのソースコードを使用し、Apple のコマンドライン開発ツールと Homebrew を準備したうえで、リポジトリ内で以下を実行する。

```bash
brew install cmake ninja pkgconf sqlite lz4 jansson curl openssl@3
export PKG_CONFIG_PATH="$(brew --prefix sqlite)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig"
cmake -S . -B build-darwin -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DBSESS_EXPERIMENTAL_DARWIN=ON
cmake --build build-darwin
cmake --install build-darwin --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

CLI / TUI は両 CPU でビルド、インストール、PATH からの実行と補完ファイルの配置を確認済み。インストール後の TUI 疑似端末テストも各 21 件が成功。
Mac 向けの配布バイナリーやインストーラーは提供されておらず、Linux 用インストーラーも使用できない。

</details>

#### PATH を次回以降も有効にする

公開版 0.3.0 のインストーラーや CMake でインストールした場合は、以下の設定が必要。

- **Bash:** `~/.bashrc` に `export PATH="$HOME/.local/bin:$PATH"` を追記する（ログイン時に `.bashrc` を読み込まない構成では、`.bash_profile` や `.profile` に記述する）。
- **Zsh:** `${ZDOTDIR:-$HOME}/.zshrc` に同じ `export` 行を追記する。
- **Fish:** `fish_add_path "$HOME/.local/bin"` を実行する。

※ 上記のコマンド例は Bash / Zsh 向け。Fish では `export PATH=…` の代わりに `fish_add_path` を使用する。
※ CMake とインストーラーはそれぞれ別の導入方式のため、同じインストール先で混在させず、どちらか一方を選択する。

### 3. Nix

Linux x86_64 / aarch64 が対象。Nix を導入済みの場合は、取得したリポジトリ内で以下のコマンドを実行できる。

```bash
nix run . -- --help       # 一時的に実行
nix run .#seshui          # TUI を一時的に実行
nix profile install .    # CLI / TUI をユーザー環境にインストール
seshpeek --help
seshui
```

開発環境には `nix develop`、ブラウザー付きの環境には `nix develop .#browsers` を利用できる。
NixOS は必須ではなく、ホストのシステム設定を変更する必要もない。

## ⌨️ 使い方

### CLI

```bash
# プロファイルと保存済みのタブを確認（既定は Firefox）
seshpeek profiles
seshpeek tabs
seshpeek urls

# 指定した URL に関連する認証・CSRF の候補を取得
seshpeek session https://example.test/

# タブを指定する、または対話的に選択する
seshpeek session --tab 1:2
seshpeek session --pick

# Cookie 名を完全一致で指定
seshpeek cookies --url https://example.test/ --name sessionid

# 値を伏せて JSON 形式で出力
seshpeek session https://example.test/ --json --redact
```

- `1:2` の部分は、`tabs` コマンドで表示された参照番号に置き換える（有効期限は 300 秒）。
- 有効期限が切れた場合や保存状態が変わった場合は、`tabs` を再実行する。
- `--pick` は対話端末でのみ使用できる。
- プロファイルが複数ある場合は、`--profile ID_OR_PATH` で指定する。

### Google Chrome の保存済み Cookie

Linux 環境において、プロファイルと URL を指定して読み取る。復号には、ロック解除済みの Secret Service または KWallet5/6 に保存されている既存の鍵が必要。

```bash
seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --json
seshpeek cookies https://example.test/ -b chrome --backend offline \
  --profile '/path/to/profile' --key-store secret-service --redact
```

※ 暗号形式や鍵の利用可否によっては取得できない場合がある。

### 専用ブラウザーから取得する

```bash
seshpeek browser launch chrome --temporary --json
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --json
seshpeek session -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' --redact
seshpeek browser stop -b chrome --instance 'INSTANCE_ID'
```

- `INSTANCE_ID` や `TAB_ID` は実際の出力値に置き換える。
- ログイン操作は起動したブラウザー上で行う。一時プロファイルの状態は終了後に破棄される。
- Firefox では WebDriver BiDi、Google Chrome では CDP を使用する。ブラウザーによるページ取得やログイン時には通信が発生する。

### TUI — 開発版 0.4.0

```bash
seshui
seshui --redact                    # 値を伏せたまま調査（表示切り替えを無効化）
seshui --browser firefox --url https://example.test/
```

**ブラウザー → プロファイル / 起動済みインスタンス → タブ / URL → 抽出項目**の順に選択する。
抽出項目はメタデータ・セッション候補・Cookie。タブ一覧の表示だけでは Cookie を取得しない。
取得処理は CLI と共通で、結果はデフォルトで伏せ字になる。

| キー | 操作 |
|---|---|
| `j` / `↓`、`k` / `↑` | 下へ・上へ移動 |
| `l` / `→` / `Enter` | 選択 |
| `h` / `←` | 戻る |
| `b`、`e` | ブラウザー選択、抽出項目のメニュー |
| `s`、`c` | セッション候補、Cookie を取得 |
| `r` | 更新 |
| `v` | 結果画面で値の表示・非表示を切り替え（`--redact` 指定時は無効） |
| `[` / `]`、`0` | 長い JSON 行を左右にスクロール、位置をリセット |
| `?`、`q` | ヘルプ、終了 |

Firefox の保存済みデータ、Linux で専用起動済みの Firefox / Google Chrome を選択できる。TUI がブラウザーを自動起動することはない。
Chrome の保存済みデータにはタブ一覧がないため、プロファイルと URL を事前に指定する。

```bash
seshui --browser chrome --backend offline \
  --profile '/path/to/profile' --url https://example.test/ --key-store secret-service
```

> [!TIP]
> TUI のアイコンを Nerd Font で表示する場合は `SESHPEEK_TUI_NERD_FONT=1 seshui` を使用する。
> 通常は ASCII 表示のため、専用フォントは不要。CLI の通常出力や JSON にロゴは表示されない。

## 🖥️ 対応状況

以下は開発版の検証範囲。**公開版 0.3.0 の配布対象は Linux x86_64 のみ**。

| 環境 | CLI の検証範囲 | TUI |
|---|---|---|
| Linux / NixOS・Debian x86_64 | ビルド・テスト、Firefox / 実 Google Chrome による取得 | Linux x86_64 で確認済み※ |
| Ubuntu 26・Fedora 45・Alpine 3.23 / x86_64・aarch64 | 全 6 構成でビルド・17 スイート成功 | 各構成で疑似端末テスト 21 件成功 |
| macOS / Apple Silicon・Intel | **実験的対応**。Firefox の保存済みデータのみ。各 7 スイート、インストール後の offline テスト 8 件が成功 | 両 CPU でインストール後も疑似端末テスト 21 件成功 |
| Windows | 未対応 | 未対応 |

※ 最新の検証対象は `e438983`。Linux の [6 構成](https://github.com/Captain0hamu/seshpeek/actions/runs/48503132089)と [Release / Sanitizer](https://github.com/Captain0hamu/seshpeek/actions/runs/48503132176)、[macOS 両 CPU](https://github.com/Captain0hamu/seshpeek/actions/runs/48503132237)で成功。Linux x86_64 では static binary のインストール後も TUI 21 件、および Nix パッケージからの起動・操作を確認済み。実ブラウザーの検証範囲とは区別している。

- Fedora 45 は x86_64 / aarch64 の両方で Firefox の専用起動からの取得と保存済みデータの読み取りも確認済み。それ以外のディストリビューション別テストは、実ブラウザーや鍵管理サービスの動作まで確認したものではない。
- 専用ブラウザーの管理には Linux の `pidfd` API が必要（カーネル 5.3 以降）。

| 取得内容 | Firefox：保存済み | Firefox：専用起動 | Chrome：専用起動 | Chrome：保存済み |
|---|---|---|---|---|
| タブ / URL | 保存時の状態 | BiDi | CDP | 未対応 |
| Cookie | SQLite | BiDi が返す範囲 | CDP が返す範囲 | 保存済み DB と WAL |
| メモリー上だけの Cookie | 取得不可 | プロトコルが返す範囲 | プロトコルが返す範囲 | 取得不可 |

- 認証付き HTTP 操作、トークン更新、Cookie 注入、および DOM / storage / header の収集機能は提供していない。
- JSON / NDJSON 出力に ANSI 制御文字は含まれず、データは標準出力、診断情報は標準エラー出力に分けて出力される。
- 詳細なオプションは `seshpeek --help` または `seshpeek help session` で確認できる。

本体のライセンスは [MIT](LICENSE)。配布物の依存ライブラリーに関する通知・ソース・再リンク用資料は [リリース](https://github.com/Captain0hamu/seshpeek/releases) に同梱。
