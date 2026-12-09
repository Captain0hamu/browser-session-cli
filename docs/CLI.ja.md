# CLI reference

`bsess` は取得対象と抽出範囲を明示する native C17 CLI。
`fetch` は情報抽出であり、HTTP 認証リクエストを送るコマンドではない。
実機検証結果と未対応事項は `VALIDATION.ja.md` に別記する。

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

## 実装しないもの

今回、追加候補 A〜J は未採用。HTTP の認証付き操作、token refresh、
DOM/storage 取得、Cookie 注入、tab navigate/close、常駐 broker は実装しない。
基本的な `doctor`、fixture smoke、browser launch/stop は必須要件に含まれる。
