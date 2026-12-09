# seshpeek

Firefox と Google Chrome の browser session を CLI から調査する、
Linux/NixOS 向け native C17 ツール `seshpeek` です（旧名 `bsess`）。
Cookie records と認証・CSRF の関連候補を、URL/tab/context に限定して出力します。
HTTP の認証付き操作は行いません。Browser 制御は専用 instance の起動・終了までです。

**0.3.0の local 移行検証は完了していますが、公開 release / installer の配布開始を示すものではありません。**
正式名・version・配布 target の定義は [release.json](release.json)。本体は [MIT](LICENSE) です。
旧名互換、環境変数、runtime の維持方針は [移行ガイド](docs/MIGRATION.ja.md) を参照してください。
Remote repository は `Captain0hamu/seshpeek` へ改名済みです（旧 URL の301 redirect を確認）。
公開 release / tag はまだなく、最新 CI と installer 強化後の全 suite 再確認は未完了です。

Local assets からの install / update / rollback / uninstall は [導入ガイド](docs/INSTALL.ja.md)。
Linux x86_64のみで、kernel >=5.3は API 前提条件（5.3実機の検証済みという意味ではありません）。

## Build / test

```bash
nix develop
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/seshpeek --help
```

Nix package は `nix build`、実行は `nix run . -- --help`。
既存の `firefox-local` や NixOS 設定は変更しません。

## CLI

```bash
./build/seshpeek tabs
./build/seshpeek urls
./build/seshpeek session https://example.test/
./build/seshpeek session --tab 1:2
./build/seshpeek session --pick
./build/seshpeek cookies --tab 1:2 --name sessionid
./build/seshpeek tabs --json
./build/seshpeek session --url https://example.test/ --json --redact
```

新しい入口の browser 省略時は Firefox。一意な default/profile だけを自動選択し、
曖昧なら `seshpeek profiles` で確認して `--profile` を指定します。
明示 `--instance` では検証済み managed manifest の browser を使用します。
`session` は候補 bundle、`cookies` は選択 URL/context の全 Cookie records です。
追加の `-f/-a/-c/-s` は不要で、混在は error。Target 不足も error になり、全サイト取得には進みません。

`1:2` は直前の offline `tabs` の短 ref に置き換えます。Private cache の有効期限は300秒で、
profile の hashed identity・context・generation に束縛されます。Path、URL、title、値は保存しません。
期限切れ・scope/snapshot 変更時は `tabs` を再実行してください。正式な generation 付き ID も使えます。
`--pick` は stdin/stderr が TTY の場合だけ明示的に対話し、metadata を再検証してから値を読みます。
Cancel/EOF/非 TTY では値を出しません。`--name` は完全一致で、scope 内の同名 records を統合しません。

`urls` は順序・重複を保つ一件一行の URL、`urls --json` は string array、
NDJSON は配列全体を一行で出します。既存 machine schema / exit categories は維持します。
`--color auto|always|never` の auto は TTY・非空 `NO_COLOR`・`TERM=dumb` を尊重します。
JSON/NDJSON、`urls`、出力 file は `always` でも ANSI-free です。
Root help は最短用途を示し、`seshpeek help session` / `seshpeek session --help` に短縮 option を含む詳細を載せます。

旧 flag-only / `extract` と以下の短縮 flags も引き続き使用できます。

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
source <(./build/seshpeek completion bash)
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
./build/seshpeek doctor -b chrome --backend offline --profile '/path/to/profile' --key-store secret-service --format json
./build/seshpeek -b chrome --backend offline --profile '/path/to/profile' \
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
python3 tests/smoke_live.py ./build/seshpeek --browser firefox
python3 tests/smoke_live.py ./build/seshpeek --browser chrome
python3 tests/smoke_chrome_offline.py ./build/seshpeek
python3 tests/benchmark.py ./build/seshpeek --rows 10000 --rounds 20
```

実機 smoke は loopback fixture と専用 headless browser を使い、既存ユーザー session を使いません。
ローカル検証と CI の結果は別です。未観測の動作を「検証済み」と扱いません。
実サイトの手動確認は別の明示 opt-in checker に限定します。
GitHub での読み取り・別 Firefox への限定復元の結果と手順は
[検証記録](docs/VALIDATION.ja.md#明示許可による実サイト手動確認) を参照してください。
友人の端末では、まず [OS/CPU 対応表](docs/PORTABILITY.ja.md) と synthetic tests を確認してください。
現行版は macOS 未対応で、Nix build の executable 単体コピーによる配布にも対応していません。
別 target の Linux static candidate は `sh tools/build-portable.sh` で build できます。
改名前 candidate の単体移設と実 browser/keyring、0.3.0の source / notices / relink material の
技術検証を完了しました。本体 MIT と依存の条件は別で、公開 asset と installer の gate は残っています。
[配布 candidate](docs/DISTRIBUTION.ja.md) を参照してください。

## 資料

| ファイル | 内容 |
|---|---|
| [開発資料の入口](docs/README.ja.md) | 現行仕様・次回 goal・後続段階の読み分け |
| [CLI reference](docs/CLI.ja.md) | Build、利用方法、補完、exit codes |
| [Capability matrix](docs/CAPABILITIES.ja.md) | Backend ごとの範囲と制限 |
| [Chrome offline](docs/CHROME_OFFLINE.ja.md) | OS key storage、暗号形式、session 再利用検証 |
| [検証記録](docs/VALIDATION.ja.md) | Tests、実 browser smoke、未対応事項 |
| [移植性・配布試験](docs/PORTABILITY.ja.md) | Linux/NixOS/macOS の制限、端末別対応状況、安全な診断共有 |
| [配布 candidate](docs/DISTRIBUTION.ja.md) | P3 static build、runtime requirements、依存 material の配布 gate |
| [移行ガイド](docs/MIGRATION.ja.md) | seshpeek / bsess、環境変数と shared runtime、KWallet 認可 |
| [導入ガイド](docs/INSTALL.ja.md) | Local assets、bootstrap 要件、transaction / rollback / owned uninstall |
| [Security reporting](SECURITY.md) | 秘密情報を含めない脆弱性報告 |
| [Third-party policy](docs/THIRD_PARTY.ja.md) | 本体 MIT と依存 license / source / relink 条件の区別 |
| [Benchmark](docs/BENCHMARK.ja.md) | Synthetic fixture による再現手順と制約 |
| [現行構成・契約](docs/DESIGN.ja.md) | Architecture と維持する scope / backend / output 契約 |
| [P1 UX 仕様](docs/UX.ja.md) | 実装した簡略操作、help、color、選択と回帰 gate |
| [Roadmap](docs/ROADMAP.ja.md) | UX → OS 別実装 → 配布 binary → 改名 → installer の gate |
| [Active Goal](docs/GOAL_REMAINING.ja.md) | P2〜P5 の継続範囲・未完了 gate |

## データの取り扱い

Repo に実 Cookie、token、profile、個人 URL、認証情報を含めません。
値の表示には対象 scope と `session` / `cookies`、または旧 `-f` / `-a` の明示が必要です。
`--redact` で共有用に伏せ、秘密値の出力を Git や通常ログへ保存しないでください。
Cookie 名の分類は候補で、server 上の session 有効性は保証しません。
本体は [MIT License](LICENSE)。Static dependencies の notices / source / relink 条件は別に維持します。

## 次の開発段階

P1 の CLI / help / terminal UX は実装し、今回の Release / ASan・UBSan、115 test methods、
実 Bash/Zsh/Fish、専用 Firefox / 実 Google Chrome の回帰 gate を通過しました。
検証済みの範囲は [検証記録](docs/VALIDATION.ja.md) の実測だけを参照してください。
追加依頼により P2a と Linux x86_64 の NixOS / native Debian gate を通過しました。
P3 は本体 MIT を採用し、最終 static artifact に対応する source / notices / pristine・modified GLib relink を検証しました。
P4 は正式名 `seshpeek` / legacy `bsess` の local 移行と remote 改名を完了しました。
P5 は installer43 / release24の個別試験と、native install → test-only update → rollback → uninstall → reinstall を検証しました。
Uninstall 後も stable prefix lock と小さな recovery receipts を意図的に保持します。
以前の Release / ASan・UBSan 各13 suitesに加え、Nix package と修正後 Debian gate も成功しました。
最新 installer 強化後の全 suite 再確認・最新 remote CI / release 公開は未確認で、P5全体の完了とは扱いません。
現行版の build / tests と公開 gate の成功は、完了した実測だけを記録します。
資料の入口は [docs/README.ja.md](docs/README.ja.md)、
Active goal 本文は [docs/GOAL_REMAINING.ja.md](docs/GOAL_REMAINING.ja.md)。
