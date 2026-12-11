# seshpeek

![seshpeek — purple terminal wordmark with an angular bracketed eye](assets/brand/logo.svg)

[![CI](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml/badge.svg?branch=feature%2Flean-native)](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

ブラウザーのタブ・Cookie・認証候補を調べる C17 製 CLI `seshpeek` / TUI `seshui`。

**0.5.0：`feature/lean-native`。** 本体は native ELF。Python・Firefox・geckodriver・shell wrapper を同梱しない。

## 📦 インストール

### Linux x86_64 — 公開バイナリー（Bash）

```bash
curl -fLo seshpeek-install.sh https://github.com/Captain0hamu/seshpeek/releases/latest/download/install.sh
sh seshpeek-install.sh --prefix "$HOME/.local" --path auto --shell bash
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
seshui
```

要：Linux 5.3+・curl・GNU 系ツール・flock・timeout。

### Nix — Linux x86_64 / aarch64

要：[Nix](https://nixos.org/download/)（flakes 有効）。

```bash
git clone --branch feature/lean-native https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
nix profile install .
seshpeek --help
seshui
```

一時利用：`nix run .` / `nix run .#seshui`。

### Linux — ソースからビルド

<details>
<summary>先に入れるパッケージ（自分の distro を選択）</summary>

**Debian / Ubuntu**

```bash
sudo apt-get update
sudo apt-get install git build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev
```

**Fedora**

```bash
sudo dnf install git gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel
```

**Alpine**（community 有効）

```bash
sudo apk add git build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

</details>

```bash
git clone --branch feature/lean-native https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build && cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"; seshui
```

### macOS — ソースからビルド（実験的）

要：Command Line Tools（`xcode-select --install`）・[Homebrew](https://brew.sh/)。Firefox の保存済みデータのみ対応。

```bash
brew install git cmake ninja pkgconf sqlite lz4 jansson curl openssl@3
git clone --branch feature/lean-native https://github.com/Captain0hamu/seshpeek.git && cd seshpeek
export PKG_CONFIG_PATH="$(brew --prefix sqlite)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:\
$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig"
```

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DBSESS_EXPERIMENTAL_DARWIN=ON
cmake --build build && cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshui
```

### 単体配布用 static binary — Linux x86_64

上記で取得したリポジトリ内で実行。配布物の source・notices・relink 資料は別途必要。

```bash
nix build .#portable --out-link result-portable
./result-portable/bin/seshpeek --help
./result-portable/bin/seshui --help
```

### 開発・検証用（利用者には不要）

```bash
nix develop .#tests
cmake -S . -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

### Firefox 同梱版（通常版の代わり）

```bash
nix profile install .#with-firefox
```

## ⌨️ 使い方

### CLI

```bash
seshpeek profiles
seshpeek profiles -b chrome
seshpeek session --pick
seshpeek cookies https://example.test/ --name sessionid
seshpeek session https://example.test/ --json --redact
```

### TUI

```bash
seshui
seshui --redact
seshui --help
```

| キー | 操作 |
|---|---|
| `hjkl` / 矢印、`Enter` | 移動・戻る・選択 |
| `b` / `e`、`s` / `c` | メニュー、セッション候補 / Cookie |
| `v`、`r` | 値の表示切替、更新 |
| `u` | URL を入力・変更 |
| `[` / `]`、`0`、`?` / `q` | 横スクロール、位置リセット、ヘルプ / 終了 |

### プロファイルを指定する

Firefox の `about:profiles` にあるルートディレクトリを指定。Chrome は `chrome://version` の Profile Path。

```bash
seshpeek profiles
seshpeek tabs --profile '/path/to/Firefox/profile'
seshui --profile '/path/to/Firefox/profile'
```

候補が一つなら自動選択。複数ある場合は `--profile ID` で指定。Chrome の保存済みタブは非対応で、URL を入力して抽出する。

### 専用ブラウザー — Linux

要：Google Chrome・WebSocket 対応 libcurl。ID は出力値に置換。

Firefox を専用起動する場合は、別途 Firefox と geckodriver を PATH に用意する。

```bash
seshpeek browser launch chrome --temporary --json
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --json
seshpeek session -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' --redact
seshpeek browser stop -b chrome --instance 'INSTANCE_ID'
```

Ubuntu 24.04 の標準 curl は WebSocket 非対応。対応版 curl または Nix を使用。

## 🖥️ 対応範囲

| 環境 | 導入 | 取得機能 |
|---|---|---|
| Linux x86_64 | バイナリー / ソース / Nix | Firefox、Chrome（保存済み Cookie は鍵・暗号形式に条件あり） |
| Linux aarch64 | ソース / Nix | Firefox 検証済み、実 Chrome 未検証 |
| macOS Apple Silicon / Intel | ソース | Firefox offline のみ |
| Windows | 未対応 | — |

[MIT License](LICENSE) · [Releases](https://github.com/Captain0hamu/seshpeek/releases)
