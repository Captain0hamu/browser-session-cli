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

## Chrome offline

明示した profile と URL の保存済み Cookie を、通常の OS key storage API で読み取ります。

```bash
./build/bsess doctor -b chrome --backend offline --profile '/path/to/profile' --key-store secret-service --format json
./build/bsess -b chrome --backend offline --profile '/path/to/profile' \
  --url 'https://example.com/' --key-store secret-service -ac --redact
```

Secret Service と KWallet5/6 の既存・unlock 済み項目を対象とします。
`--key-store auto` が曖昧なら provider を明示してください。
鍵の作成・自動 unlock・basic/空鍵 fallback は行いません。
対応 cipher、権限、未検証事項は [capability matrix](docs/CAPABILITIES.ja.md) を参照してください。

## 検証

基本テストは synthetic data のみ。実機 browser smoke は明示実行です。

```bash
nix develop .#browsers
python3 tests/smoke_live.py ./build/bsess --browser firefox
python3 tests/smoke_live.py ./build/bsess --browser chrome
python3 tests/smoke_chrome_offline.py ./build/bsess
python3 tests/benchmark.py ./build/bsess --rows 10000 --rounds 20
```

実機 smoke は loopback fixture と専用 headless browser を使い、既存ユーザー session を使いません。
ローカル検証と CI の結果は別です。未観測の動作を「検証済み」と扱いません。
実サイトの手動確認は別の明示 opt-in checker に限定します。
GitHub での読み取り・別 Firefox への限定復元の結果と手順は
[検証記録](docs/VALIDATION.ja.md#明示許可による実サイト手動確認) を参照してください。
友人の端末では、まず [OS/CPU 対応表](docs/PORTABILITY.ja.md) と synthetic tests を確認してください。
現行版は macOS 未対応で、Nix build の executable 単体コピーによる配布にも対応していません。

## 資料

| ファイル | 内容 |
|---|---|
| [開発資料の入口](docs/README.ja.md) | 現行仕様・次回 goal・後続段階の読み分け |
| [CLI reference](docs/CLI.ja.md) | Build、利用方法、補完、exit codes |
| [Capability matrix](docs/CAPABILITIES.ja.md) | Backend ごとの範囲と制限 |
| [Chrome offline](docs/CHROME_OFFLINE.ja.md) | OS key storage、暗号形式、session 再利用検証 |
| [検証記録](docs/VALIDATION.ja.md) | Tests、実 browser smoke、未対応事項 |
| [移植性・配布試験](docs/PORTABILITY.ja.md) | Linux/NixOS/macOS の制限、端末別対応状況、安全な診断共有 |
| [Benchmark](docs/BENCHMARK.ja.md) | Synthetic fixture による再現手順と制約 |
| [現行構成・契約](docs/DESIGN.ja.md) | Architecture と維持する scope / backend / output 契約 |
| [次期 UX 仕様](docs/UX.ja.md) | 採用済み・未実装の簡略操作、help、color、選択と受入条件 |
| [Roadmap](docs/ROADMAP.ja.md) | UX → OS 別実装 → 配布 binary → 改名 → installer の gate |
| [次回 Goal prompt](docs/GOAL_PROMPT.ja.md) | 次の `/goal` に貼る P1 UX 実装依頼 |

## データの取り扱い

Repo に実 Cookie、token、profile、個人 URL、認証情報を含めません。
値の表示には `-f` または `-a` と対象 scope の明示が必要です。
`--redact` で共有用に伏せ、秘密値の出力を Git や通常ログへ保存しないでください。
Cookie 名の分類は候補で、server 上の session 有効性は保証しません。
Public repository と OSS license の付与は別で、license は未選定です。

## 次の開発段階

次回は `firefox-local` を参考にした **CLI / help / terminal UX 改善のみ**を実装します。
OS 別実装 → 自己完結した配布 binary → 改名 → installer / release 整備は後続段階です。
資料の入口は [docs/README.ja.md](docs/README.ja.md)、
次の `/goal` 用本文は [docs/GOAL_PROMPT.ja.md](docs/GOAL_PROMPT.ja.md)。
そこに記載した新しい簡略コマンドは、まだ現行版の機能ではありません。
