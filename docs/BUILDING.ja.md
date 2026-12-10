# Native build / source install

Nix を必須にしない Linux 向け手順。本体は C17、build は CMake 3.20 以降と pkg-config を使う。
macOS / Linux aarch64 は [移植作業中](GOAL_PORTABILITY.ja.md) で、以下は対応保証ではない。
Mac 向けは Firefox offline 限定の実験的 CMake adapter（`BSESS_EXPERIMENTAL_DARWIN=ON`）を実装したが、
native CI / SDK 上の build 成功は未確認。この資料は macOS 向けの動作済み導入手順を提供しない。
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

## Build → ユーザー領域へ install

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

依存 module は `sqlite3 liblz4 jansson libcurl openssl gio-2.0`。
Managed live は WebSocket 対応の libcurl が必要で、package 名だけから対応を断定しない。
Browser 本体、Firefox live の geckodriver、Chrome offline の D-Bus / key service は別の runtime 要件。
通常の native executable は動的依存を持ち得る。別端末へ binary だけをコピーする配布手順ではない。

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

## Nix — 任意の別経路

Nix 導入済みの環境では、checkout から次を使える。NixOS system 設定を変更する必要はない。

```bash
nix run . -- --help
nix profile install .
seshpeek --help
```

開発用 dependencies は `nix develop`、browser 付き環境は `nix develop .#browsers`。
通常の Nix package は store closure を必要とし、portable artifact とは別。
