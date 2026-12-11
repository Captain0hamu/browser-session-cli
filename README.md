# seshpeek

![seshpeek — purple terminal wordmark with an angular bracketed eye](assets/brand/logo.svg)

[![CI](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml/badge.svg)](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml)
[![Release: 0.4.0](https://img.shields.io/badge/release-0.4.0-384b68.svg)](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.4.0)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Firefox / Google Chrome のタブや Cookie を調査し、認証や CSRF に関連する情報の候補を抽出する CLI / TUI ツール。
プロファイルと対象 URL を絞り込み、候補とその根拠をターミナルや JSON で確認できる。

[インストール](#-インストール) · [使い方](#-使い方) · [対応状況](#-対応状況)

| コマンド | 用途 |
|---|---|
| `seshpeek` | CLI。対象を指定して調査、JSON / NDJSON でスクリプト連携 |
| `seshui` | TUI。ブラウザー・調査対象・抽出項目を画面で選択 |

どちらも C17 製。実行に Python / Node.js は不要。旧名 `bsess` も CLI の互換コマンドとして利用できる。

## 📦 インストール

### Linux x86_64 — 公開バイナリー

0.4.0 の CLI / TUI を `$HOME/.local` に導入し、Bash の PATH を自動設定する。
まずインストーラーをダウンロードする。

```bash
curl -fL -o seshpeek-install-0.4.0.sh \
  https://github.com/Captain0hamu/seshpeek/releases/download/v0.4.0/install.sh
```

内容を確認してから実行する。

```bash
less seshpeek-install-0.4.0.sh
sh seshpeek-install-0.4.0.sh --version 0.4.0 --prefix "$HOME/.local" \
  --path auto --shell bash
export PATH="$HOME/.local/bin:$PATH"
seshui
```

<details>
<summary>インストーラーの要件・設定・アンインストール</summary>

- POSIX sh、curl、GNU 系の基本コマンド、`flock`、`timeout`、`sha256sum` または `shasum` が必要。Alpine の BusyBox だけでは動作しない。
- Linux カーネル 5.3 以降の API が必要。sandbox などで制限された環境は別途確認が必要。
- Zsh / Fish では `--shell zsh` / `--shell fish` を指定する。
- `--path auto` はシェル設定に追記する。設定を自分で管理する場合は `--path print`（設定コマンドを表示）か `--path none`（変更なし）を選ぶ。
- 事前確認は `--dry-run`。PATH の設定は次に開くターミナルにも反映される。
- 削除は `sh seshpeek-install-0.4.0.sh --prefix "$HOME/.local" --uninstall`。

</details>

### ソースからビルド — Linux x86_64 / aarch64

C17 コンパイラー、CMake 3.20 以降、Git と以下の開発用パッケージが必要。

<details>
<summary>依存パッケージ — Debian / Ubuntu・Fedora・Alpine</summary>

```bash
# Debian / Ubuntu
sudo apt-get update
sudo apt-get install git build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev

# Fedora
sudo dnf install git gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel

# Alpine（ninja-build は community リポジトリ）
sudo apk add git build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

専用ブラウザーからの取得には WebSocket 対応の libcurl と対象ブラウザー、Firefox では `geckodriver` も必要。
Ubuntu 24.04 の標準 curl 8.5 は WebSocket 非対応のため、保存済みデータの読み取りのみ利用できる。専用起動には WebSocket 対応の curl、または [Nix](#nix--linux-x86_64--aarch64) を使う。

</details>

```bash
git clone https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshui
```

<details>
<summary>macOS — Apple Silicon / Intel（実験的・Firefox の保存済みデータのみ）</summary>

Apple の Command Line Tools（`xcode-select --install`）と [Homebrew](https://brew.sh/) を先に導入する。Chrome / Keychain、専用ブラウザーの起動・取得は未対応。Mac 向け配布バイナリーはない。

```bash
brew install git cmake ninja pkgconf sqlite lz4 jansson curl openssl@3
git clone https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
export PKG_CONFIG_PATH="$(brew --prefix sqlite)/lib/pkgconfig:\
$(brew --prefix curl)/lib/pkgconfig:\
$(brew --prefix openssl@3)/lib/pkgconfig:\
$(brew --prefix)/lib/pkgconfig"
cmake -S . -B build-darwin -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DBSESS_EXPERIMENTAL_DARWIN=ON
cmake --build build-darwin
cmake --install build-darwin --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshui
```

</details>

<details>
<summary>ソース導入後の PATH 設定</summary>

- Bash: `~/.bashrc` に `export PATH="$HOME/.local/bin:$PATH"` を追記する。
- Zsh: `${ZDOTDIR:-$HOME}/.zshrc` に同じ行を追記する。
- Fish: `fish_add_path "$HOME/.local/bin"` を実行する（上の `export` の代わりにも使う）。

CMake とインストーラーは同じ導入先で混在させず、どちらかを選ぶ。

</details>

### Nix — Linux x86_64 / aarch64

[Nix](https://nixos.org/download/)（flakes 有効）があれば clone 不要。公開タグからビルドして利用できる。

```bash
nix run github:Captain0hamu/seshpeek/v0.4.0 -- --help
nix run github:Captain0hamu/seshpeek/v0.4.0#seshui
nix profile install github:Captain0hamu/seshpeek/v0.4.0
```

開発環境は `nix develop github:Captain0hamu/seshpeek/v0.4.0`、ブラウザー付きは末尾に `#browsers` を付ける。NixOS は不要。

## ⌨️ 使い方

### CLI

```bash
seshpeek profiles                      # プロファイル一覧
seshpeek tabs                          # タブ一覧
seshpeek session --pick                 # タブを選んで抽出
seshpeek cookies https://example.test/  # Cookie 一覧
seshpeek session https://example.test/ --json --redact
```

既定は Firefox。対象は `--tab 1:2`、プロファイルは `--profile PATH`、Cookie 名は `--name NAME` で絞り込める。
全オプションは `seshpeek --help` / `seshpeek help session`。

<details>
<summary>Linux：Google Chrome の保存済み Cookie</summary>

プロファイルと URL を指定する。復号には、ロック解除済みの Secret Service または KWallet5/6 にある既存の鍵が必要。暗号形式や鍵の状態によっては取得できない。

```bash
seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --json
seshpeek cookies https://example.test/ -b chrome --backend offline \
  --profile '/path/to/profile' --key-store secret-service --redact
```

</details>

<details>
<summary>Linux：専用ブラウザーから取得</summary>

```bash
seshpeek browser launch chrome --temporary --json
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --json
seshpeek session -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' --redact
seshpeek browser stop -b chrome --instance 'INSTANCE_ID'
```

ID は実際の出力値に置き換える。一時プロファイルはブラウザー停止後に破棄される。

</details>

### TUI

```bash
seshui
seshui --redact    # 値の表示切り替えを無効化
```

**ブラウザー → プロファイル / 起動済みインスタンス → タブ / URL → 抽出項目**の順に選択。結果は既定で伏せ字。ブラウザーは自動起動しない。

| キー | 操作 |
|---|---|
| `j` / `↓`、`k` / `↑` | 移動 |
| `l` / `→` / `Enter`、`h` / `←` | 選択、戻る |
| `b`、`e` | ブラウザー、抽出項目のメニュー |
| `s`、`c`、`r` | セッション候補、Cookie、更新 |
| `v` | 値の表示切り替え（`--redact` 時は無効） |
| `[` / `]`、`0` | JSON 行を横スクロール、位置をリセット |
| `?`、`q` | ヘルプ、終了 |

専用フォントは不要。その他の設定は `seshui --help`。

## 🖥️ 対応状況

| 環境 | 導入 | 取得機能 |
|---|---|---|
| Linux x86_64 | 公開バイナリー / ソース / Nix | Firefox 保存済み・専用起動、Chrome 専用起動・条件付き保存済み |
| Linux aarch64 | ソース / Nix | ビルド・合成テスト、Fedora 45 で実 Firefox を確認。実 Chrome は未検証 |
| macOS Apple Silicon / Intel | ソースのみ（実験的） | Firefox の保存済みデータのみ |
| Windows | 未対応 | — |

Ubuntu 26 / Fedora 45 / Alpine 3.23 の両 CPU でビルド・テスト済み。Chrome の保存済みタブと、サーバー上の認証成否の判定には非対応。

[MIT License](LICENSE) · [リリース・依存ライブラリーの資料](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.4.0)
