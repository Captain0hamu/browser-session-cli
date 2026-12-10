# seshpeek

![seshpeek — purple terminal wordmark with an angular bracketed eye](assets/brand/logo.svg)

[![CI](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml/badge.svg)](https://github.com/Captain0hamu/seshpeek/actions/workflows/ci.yml)
[![Release: 0.3.0](https://img.shields.io/badge/release-0.3.0-384b68.svg)](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**ブラウザーのセッションを、ターミナルから調べる。**

Firefox / Google Chrome のタブや Cookie を調べ、認証・CSRF に関係する情報の候補を抽出する CLI です。
プロファイルと対象の URL を絞り、候補を選んだ根拠をターミナルや JSON で確認できます。本体は C17 で実装しています。

[特徴](#特徴) · [インストール](#インストール) · [使い方](#使い方) · [対応状況](#対応状況)

## 特徴

- **対象を絞って調査** — プロファイル、URL、タブを指定。Cookie のドメイン、パス、コンテナー、パーティションの違いも保持します。
- **保存済みデータと起動中のブラウザー** — Firefox の保存済みデータを読み取り、専用に起動した Firefox / Google Chrome からも取得できます。Linux では条件付きで Chrome の保存済み Cookie にも対応します。
- **候補と根拠をまとめて表示** — 認証・CSRF に関係しそうな Cookie などを抽出。サーバー上で認証が成立するかは自動検証しません。
- **スクリプトにも組み込みやすい出力** — JSON / NDJSON、値を伏せる `--redact`、Bash / Zsh / Fish の補完を用意しています。
- **ネイティブ実行** — CLI の実行に Python / Node.js は不要。Linux は CMake または Nix、実験的な macOS 版は Homebrew と CMake でビルドできます。

## インストール

**すぐ使うなら Linux x86_64 向けの公開版 0.3.0。開発中の機能や Linux ARM はソースから導入してください。**
macOS は後述の実験版のみです。配布対象とバージョンは [release.json](release.json) でも確認できます。

### 1. 公開版を導入する — Linux x86_64

インストール先は `$HOME/.local`。コンパイラーや Nix は不要です。
取得したスクリプトを確認してから実行します。0.3.0 は PATH を自動設定しません。

```bash
curl -fL -o seshpeek-install-0.3.0.sh \
  https://github.com/Captain0hamu/seshpeek/releases/download/v0.3.0/install.sh
less seshpeek-install-0.3.0.sh
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local" --dry-run
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

インストーラーには POSIX sh、curl、GNU 系の基本コマンド、`flock`、`sha256sum` または `shasum` が必要です。
Alpine の BusyBox だけでは要件を満たしません。Linux aarch64 向けの公式配布バイナリーはまだありません。
削除する場合は同じスクリプトに `--prefix "$HOME/.local" --uninstall` を指定します。

#### 開発版インストーラーの PATH 設定

`main` の [install.sh](install.sh) は PATH の自動設定に対応しています。**公開版 0.3.0 のスクリプトにはない機能です。**
リポジトリ内で、手元に用意した検証済みの配布ファイル一式を指定します。

```bash
sh ./install.sh --artifact-dir /absolute/path/to/verified-assets \
  --prefix "$HOME/.local" --path auto --shell bash
```

`--shell` は `bash` / `zsh` / `fish`。省略時は `$SHELL` から判定します。
`--path auto` はシェル設定に追記、`--path print` は設定コマンドの表示のみ、`--path none` は設定を省略します。
実行前の確認には `--dry-run` を使えます。設定後は新しいターミナルを開いてください。
Home Manager などでシェル設定を管理している場合は `print` または `none` を選びます。

### 2. ソースからビルドする — Linux

C17 コンパイラー、CMake 3.20 以降と、以下の開発用パッケージを準備します。

```bash
# Debian / Ubuntu
sudo apt-get update
sudo apt-get install build-essential cmake ninja-build pkg-config \
  libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
  libssl-dev libglib2.0-dev

# Fedora
sudo dnf install gcc cmake ninja-build pkgconf-pkg-config sqlite-devel \
  lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel

# Alpine（ninja-build は community リポジトリ）
sudo apk add build-base cmake ninja-build pkgconf sqlite-dev lz4-dev \
  jansson-dev curl-dev openssl-dev glib-dev
```

利用するディストリビューションのコマンドだけを実行し、続けてソースを取得します。

```bash
git clone https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

専用ブラウザーから取得する機能には **WebSocket 対応の libcurl** と対象ブラウザーが必要です。Firefox には geckodriver も必要です。
Ubuntu 24.04 の標準 curl 8.5 は WebSocket 非対応のため、この機能を使えません。保存済みデータの読み取りは利用できます。
WebSocket 対応の curl を用意するか、下記の Nix 環境を利用してください。

#### macOS — 実験的な Firefox 対応

対象は Apple Silicon / Intel の **Firefox の保存済みデータのみ**です。Chrome / Keychain、専用ブラウザーの起動・取得には未対応です。
0.3.0 ではなく `main` のソースを使い、Apple のコマンドライン開発ツールと Homebrew を準備して、リポジトリ内で実行します。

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

両 CPU のネイティブ環境でビルドと合成データによる 4 スイートのテストが成功しています。
インストール後の PATH を含む確認は進行中です。Mac 向け配布バイナリー・インストーラーは未提供で、Linux 用インストーラーは使えません。

#### PATH を次回以降も有効にする

公開版 0.3.0 と CMake によるインストールでは手動で設定します。

- **Bash:** `~/.bashrc` に `export PATH="$HOME/.local/bin:$PATH"` を一度追加。ログイン時に `.bashrc` を読まない構成では `.bash_profile` や `.profile` に設定します。
- **Zsh:** `${ZDOTDIR:-$HOME}/.zshrc` に同じ `export` 行を追加します。
- **Fish:** `fish_add_path "$HOME/.local/bin"` を実行します。

上のコマンド例は Bash / Zsh 用です。Fish では `export PATH=…` の代わりに `fish_add_path` を使ってください。
CMake とインストーラーは別の導入方式です。同じインストール先で混在させず、どちらかを選びます。

### 3. Nix を使う — Linux の任意の選択肢

Linux x86_64 / aarch64 が対象です。Nix を導入済みなら、取得したリポジトリ内で実行できます。

```bash
nix run . -- --help       # 一時的に実行
nix profile install .    # ユーザー環境にインストール
seshpeek --help
```

開発環境には `nix develop`、ブラウザー付きの環境には `nix develop .#browsers` を使えます。
NixOS は必須ではなく、ホストのシステム設定を変更する必要もありません。

## 使い方

```bash
# プロファイルと保存済みのタブを確認（既定は Firefox）
seshpeek profiles
seshpeek tabs
seshpeek urls

# 指定した URL に関連する認証・CSRF の候補を取得
seshpeek session https://example.test/

# タブを指定する、または対話的に選ぶ
seshpeek session --tab 1:2
seshpeek session --pick

# Cookie 名を完全一致で指定
seshpeek cookies --url https://example.test/ --name sessionid

# 値を伏せて JSON 出力
seshpeek session https://example.test/ --json --redact
```

`1:2` は `tabs` に表示された参照番号に置き換えます。有効期限は 300 秒です。
期限切れや保存状態の変更後は `tabs` を再実行してください。`--pick` は対話端末でのみ使えます。
プロファイルが複数ある場合は `--profile ID_OR_PATH` を指定します。対象を省略しても全サイトの抽出には進みません。

### Google Chrome の保存済み Cookie

Linux で、プロファイルと URL を指定して読み取ります。復号には、ロック解除済みの Secret Service または KWallet5/6 に保存された既存の鍵が必要です。

```bash
seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --json
seshpeek cookies https://example.test/ -b chrome --backend offline \
  --profile '/path/to/profile' --key-store secret-service --redact
```

暗号形式や鍵の利用可否によって取得できない場合があります。鍵の自動ロック解除や新規作成は行いません。

### 専用ブラウザーから取得する

一時プロファイルでブラウザーを起動し、そのブラウザーを操作対象にします。

```bash
seshpeek browser launch chrome --temporary --json
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --json
seshpeek session -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' --redact
seshpeek browser stop -b chrome --instance 'INSTANCE_ID'
```

ID は実際の出力に置き換えてください。ログインは起動したブラウザー上で行います。一時プロファイルの状態は終了後に残りません。
Firefox では WebDriver BiDi、Google Chrome では CDP を使います。ブラウザーによるページ取得やログインには通信が発生します。

### TUI — 開発中・未リリース

ブラウザー → 調査対象 → 抽出する項目の順に選べる、C17 製の TUI を実装中です。
タブ一覧はメタデータだけを表示し、`s` / `c` の操作でセッション候補 / Cookie を明示的に取得する構成です。
取得結果は既定で伏せ字にし、`v` で値の表示を切り替えます。Linux の疑似端末テスト 12 件は成功していますが、CLI 全体への統合確認は進行中です。

## 対応状況

以下は開発版の検証範囲です。**公開版 0.3.0 の配布対象は Linux x86_64 のみ**です。

| 環境 | 確認した範囲 |
|---|---|
| Linux / NixOS・Debian x86_64 | ネイティブビルド、テスト、Firefox / 実 Google Chrome による取得 |
| Ubuntu 26・Fedora 45・Alpine 3.23 / x86_64・aarch64 | ネイティブ環境でのソースビルドと CLI テスト。各 14 スイート・Python テスト 226 件が成功 |
| macOS / Apple Silicon・Intel | **実験的対応**。Firefox の保存済みデータに限定し、ビルドと合成データの 4 スイートが成功 |
| Windows | 未対応 |

Linux のディストリビューション別テストは、各環境での実ブラウザーや鍵管理サービスの動作まで確認したものではありません。
専用ブラウザーの管理には Linux の pidfd API が必要です（カーネル 5.3 以降）。

| 取得内容 | Firefox：保存済み | Firefox：専用起動 | Chrome：専用起動 | Chrome：保存済み |
|---|---|---|---|---|
| タブ / URL | 保存時の状態 | BiDi | CDP | 未対応 |
| Cookie | SQLite | BiDi が返す範囲 | CDP が返す範囲 | 保存済み DB と WAL |
| メモリー上だけの Cookie | 取得不可 | プロトコルが返す範囲 | プロトコルが返す範囲 | 取得不可 |

`fetch` はデータの抽出であり、HTTP リクエストを送るコマンドではありません。
認証付き HTTP 操作、トークン更新、Cookie 注入、DOM / storage / header の収集は提供していません。
JSON / NDJSON に ANSI 制御文字は含めず、データは標準出力、診断は標準エラー出力に分けます。
詳細なオプションは `seshpeek --help` / `seshpeek help session` で確認できます。旧名 `bsess` と `extract` も互換用に利用できます。

本体のライセンスは [MIT](LICENSE)。配布物の依存ライブラリーに関する通知・ソース・再リンク用資料は [リリース](https://github.com/Captain0hamu/seshpeek/releases)に同梱しています。
