# CLI reference

`bsess` は取得対象と抽出範囲を明示する native C17 CLI。
`fetch` は情報抽出であり、HTTP 認証リクエストを送るコマンドではない。
実機検証結果と未対応事項は `VALIDATION.ja.md` に別記する。
この文書は現行版の仕様。次回の用途別コマンド・color / help 改善は
[UX 仕様](UX.ja.md) の未実装要件であり、まだこの CLI の機能ではない。

## Build / install

```bash
nix develop
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/bsess --help
export PATH="$PWD/build:$PATH"
```

Nix package は `nix build`、実行は `nix run . -- --help`。
`cmake --install build --prefix "$HOME/.local"` はユーザーが明示的に install する場合の操作。
既存 `firefox-local` のファイルは変更しない。

## 抽出

```bash
bsess profiles -b firefox --format json
bsess tabs -b firefox --profile '/path/to/profile' --format json
```

`tabs` に表示された generation を含む ID をそのまま指定する。
次の `TAB_ID` は実際の ID に置き換える。固定の `1:2` ではない。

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
bsess doctor -b chrome --backend offline --profile '/path/to/profile' \
  --key-store secret-service --format json
bsess -b chrome --backend offline --profile '/path/to/profile' \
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
  KWallet は `Chrome Keys` / `Chrome Safe Storage` を、caller `bsess` の通常の認可で読む。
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
./build/bsess browser launch chrome --temporary --format json
./build/bsess browser launch firefox --temporary --format json
```

起動結果の instance ID を `INSTANCE_ID` へ指定する。

```bash
bsess tabs -b chrome --instance 'INSTANCE_ID' --format json
bsess -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' -sf
bsess browser stop -b chrome --instance 'INSTANCE_ID' --format json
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
bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -acs --redact
bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format json
bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format ndjson
mkdir -p -m 700 exports
bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --format json --output ./exports/cookies.json
```

- stdout は data、stderr は診断。
- JSON/NDJSON は `schema_version` を持つ。
- NDJSON は1行につき完全な result envelope。複数回実行した結果を行単位で扱える。
- `--output` は新規ファイルのみ、0600。既存ファイル・symlink を上書きしない。
- `--redact` は Cookie/token 値、URL、profile/path 等を伏せる。
- Text の文字列は terminal control を実行しないよう escape 表示。
- `validation` は候補の識別と server 認証成立を区別する。

## Pattern database

インストール先の `share/bsess/auth-patterns.json` を使用する。
Executable の相対位置の `../share/bsess`、configure 時の install 先、
source tree の付属 data directory の順に確認するため、`--prefix` install でも利用できる。
`--patterns FILE` または `BSESS_PATTERNS` で汎用 pattern DB を明示できる。
Rule は data であり、code/shell を実行しない。
Site-specific rule engine は未採用なので実装対象外。

## 補完

```bash
source <(bsess completion bash)
source <(bsess completion zsh)
bsess completion fish | source
```

Options と enum は同じ registry を参照する。
補完から Cookie DB、browser connection、HTTP、browser launch は使用しない。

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
[GOAL_PROMPT](GOAL_PROMPT.ja.md) と [UX](UX.ja.md) を参照する。
