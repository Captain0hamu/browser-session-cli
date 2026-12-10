# Native build / source install

Nix を必須にしない Linux / 実験的 macOS 向け手順。本体は C17、build は CMake 3.20 以降と pkg-config を使う。
Main の [移植作業](GOAL_PORTABILITY.ja.md) と、[公開0.3.0の Linux x86_64 binary](INSTALL.ja.md) は別経路。
Mac は Firefox offline 限定で native CI を通過。Linux aarch64 は flake 出力を実装したが、native ARM CI の成功は未確認。
実行結果の正は [検証記録](VALIDATION.ja.md)。

## 依存 package を入れる

以下は公式 package index を参照した**導入レシピ**。
この資料作成時点では、以下の各コマンドを実行して成功確認したという意味ではない。
既存の native Debian gate と、新たな distro/version での再現結果は区別する。
Distro の管理者権限を持つユーザーが、依存導入に限り `sudo` を使う。

### Debian / Ubuntu

```bash
sudo apt-get update
sudo apt-get install build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev
```

Package 名の参照: [Debian pool](https://deb.debian.org/debian/pool/main/) /
[Ubuntu package index](https://packages.ubuntu.com/noble/devel/)。Ubuntu は Noble 系の名前を参照する。
Debian は一覧の全 package 名を確認した。Ubuntu は build-essential / ninja-build / liblz4-dev /
libjansson-dev / libcurl4-openssl-dev / libssl-dev のページを確認したが、残る4 package のページは
取得 timeout 等で再確認できていない。Ubuntu の一式導入成功を示すレシピではない。
OS release ごとの version、repository 有効化、libcurl の機能は別途確認する。

### Fedora

```bash
sudo dnf install gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel
```

Package 名の参照: [Fedora Packages](https://packages.fedoraproject.org/)。
例えば [libcurl-devel](https://packages.fedoraproject.org/pkgs/curl/libcurl-devel/) と
[glib2-devel](https://packages.fedoraproject.org/pkgs/glib2/glib2-devel/)。

### Alpine

```sh
sudo apk add build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

Package 名は [Alpine v3.23 index](https://pkgs.alpinelinux.org/packages?branch=v3.23&arch=x86_64) を参照する。
`ninja-build` は `community` repository。Root shell を使う最小環境では `sudo` を外して実行する。
これは musl 環境での source build レシピであり、GNU core tools を要する0.3.0 installer の対応表ではない。

## Linux: build → ユーザー領域へ install

Repository checkout の root で実行する。通常の利用では compiler / Nix を毎回起動しない。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --version
seshpeek --help
```

Install は sudo 不要。`$HOME/.local/bin/seshpeek` と旧名入口 `bsess` を導入する。
**CMake install は shell 設定を変更しない。** 現在の shell への `export` と、
[PATH の永続化](INSTALL.ja.md#path-を通す) は別操作。
また CMake install は installer の所有記録 / update / rollback 管理を使わない。
同じ prefix で二つの方式を混在させない。

配布用の検証済み assets を使う別経路では、開発版 main の installer に限り
`--path auto|print|none` と `--shell bash|zsh|fish` を使える。
[Installer の PATH 設定](INSTALL.ja.md#開発版-main-installer-所有の-path-設定) を参照する。
これは CMake install に自動適用されず、公開0.3.0の script にも含まれない。
Home Manager 等で shell 設定を管理する場合は `print` / `none` と手動の宣言的 PATH 設定を使う。

Linux の依存 module は `sqlite3 liblz4 jansson libcurl openssl gio-2.0`。
Managed live は WebSocket 対応の libcurl が必要で、package 名だけから対応を断定しない。
Browser 本体、Firefox live の geckodriver、Chrome offline の D-Bus / key service は別の runtime 要件。
通常の native executable は動的依存を持ち得る。別端末へ binary だけをコピーする配布手順ではない。

## macOS — 実験的 Firefox offline

**開発版 main の source が必要。0.3.0 tag / source archive にこの port は含まれない。**
Homebrew と Apple の command-line developer tools を導入済みの環境で、checkout の root から実行する。
[Native CI workflow](../.github/workflows/darwin.yml) と同じ dependencies / CMake option を使う。

```bash
brew install cmake ninja pkgconf sqlite lz4 jansson curl openssl@3
export PKG_CONFIG_PATH="$(brew --prefix sqlite)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig"
pkg-config --modversion sqlite3 liblz4 jansson libcurl openssl
cmake -S . -B build-darwin -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DBSESS_EXPERIMENTAL_DARWIN=ON
cmake --build build-darwin
ctest --test-dir build-darwin --output-on-failure --no-tests=error
cmake --install build-darwin --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

Tests には Python 3 が必要。上の install / PATH はユーザーが明示実行する操作であり、
CI で観測した build / CTest と同一の install smoke を主張するものではない。
Source install は rc file を変更しないため、[PATH 永続化](INSTALL.ja.md#path-を通す) は手動で行う。

[Native CI run](https://github.com/Captain0hamu/seshpeek/actions/runs/48463761562) で次を観測した。

| CPU | 環境 | 結果 |
|---|---|---|
| arm64 | macOS 15.8.2 / Apple Clang 17 / SDK 15.5 | CTest 4/4、1.00秒 |
| x86_64 | macOS 15.7.9 / SDK 15.5 | CTest 4/4、3.61秒 |

Configured suites は synthetic Python 8 methods、metadata / unavailable harness、completion helper 5 methods の gate を含む。
**Firefox offline の実験的範囲のみ**であり、実ユーザー browser smoke、managed live、Chrome offline / Keychain の成功ではない。
Mac 向け binary release / installer、signing / notarization は未提供。Nix の Darwin 出力もない。

## Tests / 開発

Tests は Python 3 と suite ごとの追加依存（GI、cryptography、Bash / Zsh / Fish 等）を使う。
上記の build 用 package 一覧は test 環境の完全な導入コマンドではない。

```bash
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
./build/seshpeek --help
```

実 browser smoke は専用 profile と loopback fixture で明示実行する。
手順・実測は [Validation](VALIDATION.ja.md)、配布用 static build は [Distribution](DISTRIBUTION.ja.md)。

## Nix — Linux の任意経路

Linux x86_64 / aarch64 の Nix 出力を用意している。Native ARM CI の成功を意味するものではない。
Nix 導入済みの Linux では checkout から次を使える。NixOS system 設定を変更する必要はない。

```bash
nix run . -- --help
nix profile install .
seshpeek --help
```

開発用 dependencies は `nix develop`、browser 付き環境は `nix develop .#browsers`。
通常の Nix package は store closure を必要とし、portable artifact とは別。
macOS はこの Nix 手順ではなく、上記の Homebrew + CMake を使う。
