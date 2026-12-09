# browser-session-cli

Firefox と Google Chrome の browser session を CLI から調査する、
Linux/NixOS 向け native C17 ツール `bsess` です。
Cookie records と認証・CSRF の関連候補を、URL/tab/context に限定して出力します。
HTTP の認証付き操作は行いません。Browser 制御は専用 instance の起動・終了までです。

## Build / test

```bash
nix develop
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/bsess --help
```

Nix package は `nix build`、実行は `nix run . -- --help`。
既存の `firefox-local` や NixOS 設定は変更しません。

## CLI

```bash
./build/bsess profiles -b firefox --format json
./build/bsess tabs -b firefox --profile '/path/to/profile' --format json
./build/bsess -b firefox --profile '/path/to/profile' --tab 'TAB_ID' -sf
./build/bsess -b firefox --profile '/path/to/profile' --url 'https://example.com/' -ac --redact
```

`TAB_ID` は `tabs` が返す generation 付き ID に置き換えます。

| 指定 | 対象 |
|---|---|
| `-sf` | Session に関連しそうな認証・CSRF の候補セット |
| `-cf` | 上記候補の Cookie records |
| `-ac` | 指定 scope の全取得可能 Cookie |
| `-as` | 全 candidate bundles と未分類データ |
| `-acs` | 全 Cookie と session 分析を併記 |

`-f` と `-a` は排他。`fetch` は抽出で、HTTP 送信ではありません。
`all` は全サイトや全 profile の走査ではありません。

## 補完

```bash
source <(./build/bsess completion bash)
```

Bash/Zsh/Fish に対応する生成器を同じ option registry から提供します。
補完では Cookie DB、HTTP、browser 起動を使いません。
Profile/tab/instance の候補は、明示した操作で作られた短命な ID-only cache を参照します。

## Managed browser

Google Chrome を Nix から専用 temporary profile で起動:

```bash
nix run .#chrome-session
```

起動結果の ID を `--instance` に指定します。

```bash
nix run . -- tabs -b chrome --instance 'INSTANCE_ID' --format json
nix run . -- -b chrome --instance 'INSTANCE_ID' --tab 'TAB_ID' -sf
nix run . -- browser stop -b chrome --instance 'INSTANCE_ID'
```

UI でのログインはユーザーが行います。終了後、その temporary profile のログイン状態は消えます。
既存 Chrome/Firefox へ暗黙に接続しません。
Browser 自身の起動・ログイン・ページ取得は通信を伴います。
Nix の一時利用は package を system/profile へ常設しない意味で、store の即時消去ではありません。

## 検証

基本テストは synthetic data のみ。実機 browser smoke は明示実行です。

```bash
nix develop .#browsers
python3 tests/smoke_live.py ./build/bsess --browser firefox
python3 tests/smoke_live.py ./build/bsess --browser chrome
python3 tests/benchmark.py ./build/bsess --rows 10000 --rounds 20
```

実機 smoke は loopback fixture と専用 headless browser を使い、既存ユーザー session を使いません。
ローカル検証と CI の結果は別です。未観測の動作を「検証済み」と扱いません。

## 資料

| ファイル | 内容 |
|---|---|
| [CLI reference](docs/CLI.ja.md) | Build、利用方法、補完、exit codes |
| [Capability matrix](docs/CAPABILITIES.ja.md) | Backend ごとの範囲と制限 |
| [検証記録](docs/VALIDATION.ja.md) | 55 tests、実 browser smoke、未対応事項 |
| [Benchmark](docs/BENCHMARK.ja.md) | Synthetic fixture による再現手順と制約 |
| [設計](docs/DESIGN.ja.md) | 初期設計と判断根拠 |
| [追加機能候補](docs/FEATURES.ja.md) | 未採用の拡張案 |
| [Goal prompt](docs/GOAL_PROMPT.ja.md) | この実装の依頼仕様 |

## データの取り扱い

Repo に実 Cookie、token、profile、個人 URL、認証情報を含めません。
値の表示には `-f` または `-a` と対象 scope の明示が必要です。
`--redact` で共有用に伏せ、秘密値の出力を Git や通常ログへ保存しないでください。
Cookie 名の分類は候補で、server 上の session 有効性は保証しません。
Public repository と OSS license の付与は別で、license は未選定です。
