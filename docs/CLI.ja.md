# CLI reference

`seshpeek` は取得対象と抽出範囲を明示する native C17 CLI（旧 entrypoint `bsess`）。
`fetch` は情報抽出であり、HTTP 認証リクエストを送るコマンドではない。
実機検証結果と未対応事項は `VALIDATION.ja.md` に別記する。
P1 の用途別コマンド・color / help は実装・回帰 gate 通過済み。
[0.3.0 の Linux x86_64 release](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0) は公開済み。
公開 assets の HTTPS / checksum、実 network install を検証した。開発版 main の追加機能とは区別する。
[移行方針](MIGRATION.ja.md)、[UX 仕様](UX.ja.md) と実測記録を区別する。

## Build / install

Nix は不要。[Distro 別 dependencies](BUILDING.ja.md) を準備し、Linux checkout の root で実行する。
公開 binary の固定 URL からの導入は [Install](INSTALL.ja.md#公開030の-network-install) へ。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

本体は `$HOME/.local/bin/seshpeek`、旧名 `bsess` も維持する。
Source install は shell startup を変更しない。[PATH の永続化](INSTALL.ja.md#path-を通す) は別操作。
配布 binary / installer の導入・lifecycle は [導入ガイド](INSTALL.ja.md) を参照する。
0.3.0 installer も PATH は手動設定。
開発版 main の installer は `--path auto|print|none`（既定 `auto`）と
`--shell bash|zsh|fish` を実装済みだが、公開0.3.0の script には含まれない。
自動設定後も新しい shell を開くか、表示された現在の shell 向け command を実行する。
Home Manager 等で管理する symlink 設定は上書きせず、`--path print` / `none` と手動設定を使う。
詳細は [導入ガイド](INSTALL.ja.md#開発版-main-installer-所有の-path-設定) へ。

Main の macOS port は Firefox offline 限定の実験版。Arm64 / x86_64 の native build / synthetic tests は通過した。
[Homebrew + CMake 手順](BUILDING.ja.md#macos--実験的-firefox-offline) を使い、live / Chrome / Keychain や Mac installer の対応とは混同しない。

Nix は Linux x86_64 / aarch64 の任意経路: `nix run . -- --help`、`nix profile install .`、開発は `nix develop`。
Native ARM CI 成功は未確認。macOS 向け Nix 出力はなく、Homebrew 経路を使う。
既存 `firefox-local` や NixOS の system 設定は変更しない。
Tests / native build の範囲と未検証 distro の区別は [BUILDING](BUILDING.ja.md) を参照する。

## 用途別の最短操作

```bash
seshpeek tabs
seshpeek urls
seshpeek session https://example.test/
seshpeek session --tab 1:2
seshpeek session --pick
seshpeek cookies --tab 1:2 --name sessionid
seshpeek tabs --json
seshpeek session --url https://example.test/ --json --redact
```

| 入口 | Scope / preset |
|---|---|
| `profiles`, `tabs`, `urls` | 一つの profile / managed instance の metadata |
| `session URL` | fetch + session 相当の認証・CSRF 候補 bundle |
| `cookies URL` | all + cookie 相当の選択 URL/context の Cookie records |

- これらの入口で browser を省略すると Firefox。明示 `--instance` なら検証済み manifest の browser を使う。
  明示 browser との不一致は拒否する。抽出から browser を暗黙起動しない。
- Firefox は registry の一意な default、または一意な候補だけ自動選択する。
  曖昧なら `seshpeek profiles` を見て `--profile ID_OR_PATH` を指定する。
  Chrome offline は引き続き明示 `--profile` と URL が必要で、saved tabs は未対応。
- `session` / `cookies` では `-f/-a/-c/-s` は不要。混在は usage error で、旧 `extract` を使用する。
  `session` は session-only lifetime filter やログイン証明ではない。
- Target は positional URL 一つ、`--url URL`、`--tab REF`、または明示 `--pick`。
  不足時は exit 2 と最短例を示し、全サイト取得・暗黙 picker はしない。
  Positional と `--url` の重複、複数 URL、相反する options を黙って上書きしない。
  URL と tab を併記した場合の URL/context 一致検査は維持する。
- Global options は command の前後で使える。`--json` は `--format json` の alias。
  相反する format や引数付き option の重複は error。
- `cookies --name NAME` は scope 解決後の完全一致 filter。
  同じ name の domain/path/context/partition 違いを保持し、勝手に一つへ統合しない。

### 短 ref / picker

`1:2` は offline `tabs` に表示された ref に置き換える。裸の現在 index ではない。
正式な generation 付き `id` は維持し、JSON の tab record に `ref` を追加する。
Live は native ID / picker を使う。

Offline `tabs` は private runtime directory（0700）内の `tab-refs.json`（0600）に対応を保存する。
期限は作成から300秒。Browser・canonical profile path・device/inode から作る SHA-256 identity、
context、ref、正式 ID、generation で束縛し、path 自体・URL・title・Cookie/token は保存しない。
Cache 不在・期限切れ・profile/context 不一致・snapshot metadata の変更は拒否し、
`seshpeek tabs` の再実行を案内する。別 snapshot の同じ index に再解決しない。
別の profile/context で `tabs` を実行した場合も、前の短 ref はそのまま使わない。

`--pick` は URL / `--tab` と併用できず、`session` / `cookies` 専用。
stdin と stderr が TTY の場合だけ番号選択を stderr に表示する（stdout の pipe は可能）。
必要なら profile → tab を選び、選択後に tab metadata の ID / URL / context / generation を再検証してから値を読む。
選択・再検証の前に Cookie DB / OS key storage は読まない。
非 TTY、EOF、空入力、`q`、無効な選択は値なしで終了する。

### Help

引数なし / `--help` / `help` は用途・default・最短例中心の短い root help。
`seshpeek help session` / `seshpeek session --help` で command の例と option registry の詳細を表示する。
共通の短縮 options は command help、旧 `-f/-a/-c/-s` は `help extract` に載せる。
未知 command / 不足 target / 競合には診断と次の操作を示す。

## 旧操作（互換）

```bash
bsess profiles -b firefox --format json
bsess tabs -b firefox --profile '/path/to/profile' --format json
```

`tabs` に表示された generation を含む ID をそのまま指定する。
次の `TAB_ID` は実際の ID に置き換える。短 ref は上記の束縛・期限を満たす場合だけ使える。

```bash
bsess -b firefox --profile '/path/to/profile' --tab 'TAB_ID' -sf
bsess -b firefox --profile '/path/to/profile' --tab 'TAB_ID' -acs
bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac
```

| 指定 | 対象 |
|---|---|
| `-sf` | 認証・CSRF 等の session 候補と根拠 |
| `-cf` | 関連候補の Cookie records |
| `-ac` | 対象 URL/context の全取得可能 Cookie |
| `-as` | 全 candidate bundles、未分類データも保持 |
| `-acs` | 上記の両方 |

`-f` / `-a` は排他。省略時に秘密値を勝手に表示しない。
`-c` / `-s` は併用可能、省略時は `-s`。
`-s` は session-only Cookie の lifetime filter ではない。
全件は対象 source の範囲内であり、全サイト・全 profile の走査ではない。

`--context` は Firefox offline なら container ID。
Live では backend が返す context ID を使う。
`--top-level-site` は判定材料の記録であり、
それだけで SameSite/partition の送信可否が確定するわけではない。

### Chrome offline / OS key storage

```bash
seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --format json
seshpeek -b chrome --backend offline --profile '/path/to/profile' \
  --url 'https://example.com/' --key-store secret-service -acs --redact
```

- `--profile` は Chrome の profile directory、または `Default` を含む user data directory。
  `Network/Cookies` / `Cookies` を探す。他の profile は走査しない。
- `--url` は必須。保存済み tab index は未対応。
  Context は明示した profile の `default` のみで、他の context を混ぜない。
- `--key-store auto|secret-service|kwallet`（既定 `auto`）。
  `auto` は `KDE_SESSION_VERSION=5/6` なら対応 KWallet、
  それ以外では稼働中の Secret Service を選ぶ。複数候補・不明な desktop 選択は
  推測せず error。明示選択でも KWallet5/6 が共存し version が不明なら error。
- 接続は `DBUS_SESSION_BUS_ADDRESS` の local Unix session bus のみ。
  Service の暗黙起動、項目作成、collection/wallet の unlock はしない。
  Secret Service は default collection の `application=chrome` が一意である必要がある。
  KWallet は `Chrome Keys` / `Chrome Safe Storage` を、caller `seshpeek` の通常の認可で読む。
  旧 `bsess` entrypoint でも新 caller を使い、旧 caller の許可は借用しない。
  Unlock 済みでもアプリ認可 UI が出る場合がある。必要なら通常の OS UI で認可・unlock する。
- Doctor は metadata だけを調べ、鍵を読まず認可 UI を開始しない。
  `available` は unlocked metadata の確認で、`authorization_verified=false` のまま。
  実抽出で鍵を読めた場合だけ `authorization_verified=true` とする。
- 保存済み Cookie の plaintext field と `v11`（PBKDF2-HMAC-SHA1 / AES-128-CBC）に対応。
  Schema 24 の host SHA-256 を検証する。許容範囲は schema 10..24。
  Schema 10 未満は boolean 列名が異なるため未対応とする。
  Legacy schema は存在する列だけを正規化し、
  欠落 field は unknown とする。未知 schema/cipher、`v10`/basic、portal への fallback はない。
- DB+WAL は private snapshot にコピーし、元 DB/SHM を SQLite で開かない。
  メモリ内だけの Cookie、未 flush の値、最新性は保証しない。
  Scope 内に encrypted Cookie がなければ key storage へ接続しない。
- `--timeout-ms` は key storage の接続から後始末までの総期限にも適用する。
  Private copy・SQLite 構造検査・query にも別途同じ期限を設定し、中断を検査する。
  Locked/denied は exit 5、bus/service 不在や未対応 cipher は4、
  項目不在・重複や破損は3、timeout は6、不正な API reply は8。

## Managed browser

抽出操作がブラウザを勝手に起動することはない。
初めに専用 temporary profile を起動し、必要なら通常の UI でログインする。
Chrome を Nix から一時利用する入口:

```bash
nix run .#chrome-session
```

開発環境からの起動:

```bash
nix develop .#browsers
./build/seshpeek browser launch chrome --temporary --format json
./build/seshpeek browser launch firefox --temporary --format json
```

起動結果の instance ID を `INSTANCE_ID` へ指定する。

```bash
seshpeek tabs -b chrome --instance 'INSTANCE_ID' --format json
seshpeek -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' -sf
seshpeek browser stop -b chrome --instance 'INSTANCE_ID' --format json
```

テスト用に `--headless`、起動先として明示した `--url http://127.0.0.1:PORT/`、
待ち時間として `--timeout-ms 30000` を指定できる。
Chrome 起動時の `--key-store secret-service` は `--password-store=gnome-libsecret`、
`kwallet` は KDE version に応じた `kwallet5` / `kwallet6` を明示する。
後者の起動では `KDE_SESSION_VERSION=5` または `6` が必要で、不明な version は推測しない。
これはブラウザ自身の通常の保存先指定で、既存 profile の鍵を変更しない。
Browser 自身の起動・ページ取得・UI ログインは通信を伴う。
User data directory は既存ブラウザから分離し、他のブラウザの process を停止しない。
Temporary profile の終了でそのログイン状態は失われる。
Nix store 内の package を即時消去するという意味ではない。

## 出力

```bash
seshpeek -b firefox --profile '/path/to/profile' --url 'https://example.com/' -acs --redact
seshpeek -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format json
seshpeek -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format ndjson
mkdir -p -m 700 exports
seshpeek -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format json --output ./exports/cookies.json
```

- stdout は data、stderr は診断。
- 既存の抽出 JSON/NDJSON は `schema_version`、field / 型 / source / unknown / validation を維持する。
- 抽出 NDJSON は1行につき完全な result envelope。既存 metadata 配列も従来の配列のまま。
  新 `urls --json` は URL string array、`urls --format ndjson` は配列全体を一行にする。
- Plain `urls` は一件一行の URL のみ。見出し・title・進捗・色なしで、tab の順序と重複を保持する。
  `--tab` 指定なら一件。`urls --redact` は各 URL を `[redacted]` に置き換える。
- `--output` は新規ファイルのみ、0600。既存ファイル・symlink を上書きしない。
- `--redact` は Cookie/token 値、URL、profile/path 等を伏せる。
- Text の文字列は terminal control を実行しないよう escape 表示。
- `validation` は候補の識別と server 認証成立を区別する。
- `tabs` は ref / ID / context / title / URL と saved/live・stale 注記を表示する。
  `cookies` は件数と Name / Value / Domain / Path / UTC expiry / flags / unknown、
  `session` は role / evidence / scope / 候補 bundle / limitations を表示する。
  通常の0件と unavailable を区別し、内部 timing / usage 辞書を通常 UI の主役にしない。
- 縦方向の field 表示で狭い terminal に固定幅表を要求せず、Unicode を保持する。
  Picker の長い metadata は明示 `[truncated]`。完全な URL は `urls`、構造化 record は JSON を使う。

### Color

`--color auto|always|never`（default `auto`）。Auto は出力先 stream の TTY、非空 `NO_COLOR`、
`TERM=dumb` を尊重する。明示 `always` / `never` は auto の環境判定より優先する。
色は人間向け text の装飾のみで、JSON/NDJSON、`urls` stdout、`--output` file は
`always` でも ANSI-free。診断は stderr、対話も stderr に分離する。
制御文字・ESC/OSC は text で escape し、title / URL / 値を端末コマンドにしない。

## Runtime directory

Managed instance / metadata cache は private runtime を使う。
非空 `XDG_RUNTIME_DIR` が最優先で、owned private directory 内の `bsess` を使用する。
0.3.xは旧 entrypoint と意図的に共有し、running instances / short refs を改名で移動しない。
省略時は `TMPDIR`（未設定なら `/tmp`）内の `bsess-UID`。
Base は absolute な owned / root-owned directory とし、共有書込可能なら sticky bit が必要。
不正な設定・最終 symlink・unsafe child は拒否し、別の場所へ黙って fallback しない。
Completion も同じ場所を read-only で参照し、directory を作らない。
Tests / smoke は環境の `TMPDIR` を使い、開発用固定 directory を要求しない。

## Pattern database

Default は `data/auth-patterns.json` から build 時に生成して executable に内蔵する。
相対 share directory / install prefix / source checkout の file は暗黙に読まない。
Install する pattern data は参照・明示 override 用で、default の実行要件ではない。
`--patterns FILE`、`SESHPEEK_PATTERNS`、未設定時の旧 `BSESS_PATTERNS` の順で汎用 pattern DB を明示できる。
明示 file が不在・不正なら error とし、内蔵 default へ黙って fallback しない。
Rule は data であり、code/shell を実行しない。
Site-specific rule engine は未採用なので実装対象外。

## 補完

```bash
source <(seshpeek completion bash)
source <(seshpeek completion zsh)
seshpeek completion fish | source
```

Commands、options と enum は parser / help と共有する registry を参照する。
`urls` / `session` / `cookies` / `help`、`--json` / `--pick` / `--name` / `--color` も補完対象。
補完から Cookie DB、browser connection、HTTP、browser launch は使用しない。
Profile/tab/instance は明示 metadata 操作で作った300秒の ID-only cache のみ参照し、
path / URL / title / 値を候補に出さない。短 ref の束縛 cache とは別物で、補完結果は scope の検証を省略しない。

## Exit codes

| code | 意味 |
|---|---|
| 0 | 成功。正常な0件を含む |
| 2 | 引数・scope の誤り |
| 3 | source 不在、破損、stale tab、schema の不一致 |
| 4 | 未対応 backend/capability |
| 5 | 権限 |
| 6 | lock・更新競合 |
| 7 | IO・安全な出力作成失敗 |
| 8 | browser protocol・接続 |

## 現行本体で提供していないもの

汎用 HTTP の認証付き操作、token refresh、DOM/storage 取得、Cookie 注入、
tab navigate/close、常駐 broker は提供しない。
手動 checker の検証操作を CLI の提供機能と混同しない。
今後の採用範囲・順序は [ROADMAP](ROADMAP.ja.md)、次回の実装範囲は
[GOAL_REMAINING](GOAL_REMAINING.ja.md) を参照する。完了した P1 の仕様は [UX](UX.ja.md)。
