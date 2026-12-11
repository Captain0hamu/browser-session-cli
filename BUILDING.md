# ビルドと対応環境

[日本語 README](README.md) · [English README](README.en.md)

通常の C17 build に Python・検証 checkout・ブラウザーの同梱は不要です。

## Linux の依存

Debian / Ubuntu:

```bash
sudo apt-get update
sudo apt-get install git build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev
```

Fedora:

```bash
sudo dnf install git gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel
```

Alpine（community 有効）:

```bash
sudo apk add git build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

## Linux build

```bash
git clone https://github.com/Captain0hamu/seshpeek.git && cd seshpeek
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

`BUILD_TESTING` は既定で OFF。WebSocket API を持つ libcurl が必要です。
Ubuntu 24.04 標準 curl は runtime の WebSocket protocol 非対応なので、managed browser 接続には対応版 curl または Nix を使います。

## macOS（実験的・Firefox offline のみ）

Command Line Tools と Homebrew が必要です。

```bash
brew install git cmake ninja pkgconf sqlite lz4 jansson curl openssl@3
git clone https://github.com/Captain0hamu/seshpeek.git && cd seshpeek
export PKG_CONFIG_PATH="$(brew --prefix sqlite)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig"
```

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBSESS_EXPERIMENTAL_DARWIN=ON
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

## Nix

```bash
nix build
nix build .#portable
```

通常 package は native ELF、`portable` は材料を含まない static runtime です。
tests と配布材料の手順は [CONTRIBUTING](CONTRIBUTING.md)。

## 対応範囲

| 環境 | 範囲 |
|---|---|
| Linux x86_64 | Firefox offline / managed BiDi、Chrome managed CDP / 条件付き offline |
| Linux aarch64 | native build・合成 tests、Firefox。実 Google Chrome は未検証 |
| macOS arm64 / x86_64 | Firefox offline のみ |
| Windows | 未対応 |

Chrome offline Cookie は鍵・暗号形式・OS key service に条件があります。
合成 tests の成功は、特定サイトでの認証成功や全 browser version の互換性を意味しません。
