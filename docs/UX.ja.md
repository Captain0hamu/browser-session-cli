# P1: 用途から使える CLI

Status: **P1 は実装済み・今回の回帰 gate 通過**。
本書は採用仕様と受入条件。実測済みの範囲は [検証記録](VALIDATION.ja.md) に限り、
過去の成功を P1 の検証へ流用しない。操作は [CLI reference](CLI.ja.md)。改名までは `bsess` を使う。

## 目的と reference

毎回 `-b firefox --profile ... --backend offline -sf` を組み立てず、
tab の URL、Cookie、session 候補を用途別コマンドから取得できるようにする。
Backend の取得範囲や正確性ではなく、入口・選択・表示を改善する段階。

2026-12-09 に、installed `firefox-local` の実ソースと
`--help` / `session --help` を読み取りで確認した。Profile や値の取得は行っていない。
参考にする点:

- `tabs` / `cookies` / `session` の分かりやすい分離。
- Profile registry の一意な default / 一意な候補の自動選択。
- `--tab WINDOW:TAB`、`--url URL`、`--name NAME`、`--json`。
- Tab の ref・container・title・URL が見渡せる表示。
- Cookie の Name / Value / Domain / Path / Expiry / Flags と、session の分類表示。

旧実装の bare tab index、lock / snapshot 処理、heuristics を正しさの基準にはしない。
実ソースに独自 ANSI / Rich 実装があるとは確認していない。
色はユーザーが今回求めた改善として、C の表示層に追加する。
Reference が見つからない環境ではこの記録を使い、installed tool の変更や repo への丸ごとコピーはしない。

## 主な操作

以下の入口を実装した。各例の実機成功は検証記録と別に推測しない。

```text
bsess
bsess --help
bsess tabs
bsess urls
bsess urls --tab 1:2
bsess session https://example.test/
bsess session --tab 1:2
bsess session --pick
bsess cookies https://example.test/
bsess cookies --tab 1:2 --name sessionid
bsess tabs --json
bsess session --url https://example.test/ --json --redact
bsess session --help
```

### Default と preset

| 入口 | Browser 省略時 | Scope / 出力 |
|---|---|---|
| `profiles`, `tabs`, `urls` | Firefox | 選択した一つの profile / instance の metadata |
| `session` | Firefox | 明示 URL/tab の認証・CSRF 候補 bundle。内部的に fetch + session |
| `cookies` | Firefox | 明示 URL/tab の全 Cookie records。内部的に all + cookie |
| 旧 flag-only / `extract` | 従来のまま | `-b` と `-f/-a` 等の既存の明示条件を維持 |

- 新しい入口で `--instance` を明示した場合は、検証済み managed manifest の browser を使える。
  その場合に Firefox default を押し付けない。明示 browser と instance の不一致は従来どおり拒否する。
- `session` / `cookies` という用途の明示を preset 選択とするので、追加の `-f/-a/-c/-s` は不要。
  新コマンドにそれらを混在させた場合は usage error とし、必要なら legacy `extract` の例を案内する。
- `-sf/-ac/-acs`、`--format`、`--browser` 等の legacy 操作は残す。
  簡単な入口を用意するために、既存 flag の意味・exit code・JSON field を変更しない。
- `--json` は `--format json` の alias。相反する format の併記は error。
- URL は positional 一つ、または `--url`。両方・複数 URL は error。`--tab` と URL の既存一致検査は維持。
- `cookies --name NAME` は exact name filter。同名の異なる scope は全 records を残す。
  値を一つに決め打ちする raw token / Cookie header / bearer export は追加しない。
- Browser を明示すれば従来の Chrome / managed live にも同じ入口を使える。
  Chrome offline tabs が読めるふりや、backend の暗黙起動・保護回避はしない。
- Global options は subcommand の前後で一貫して使える。Parsing と help の定義を分散させない。

### Profile / tab の選択

- Firefox は現在の registry を使い、一意に確定できる default / 候補だけ自動選択する。
  複数 default・曖昧さは「最初の一件」で解決しない。
- 曖昧なら `--profile` / `--instance` の具体的な次の操作を案内する。
  `--pick` を明示した TTY 操作に限り、profile → tab を選べるようにする。
- 引数なしは短い help。`session` / `cookies` に target がなければ error と最短例。
  全サイト値取得や暗黙の picker は行わない。
- `--pick` は軽量な番号選択でよい。外部 `fzf`、Python、Node、ncurses 等を必須にしない。
  対話は stdin / stderr が TTY のときだけ stderr で行い、結果は stdout。
  Stdout を pipe にした明示 picker は使えてよい。非 TTY 入力では停止せず error。
  EOF / cancel は値を出さず終了する。
- 選択前は metadata のみ。対象決定・再検証の前に Cookie DB / OS key を読まない。

### 短い tab ref と generation

- Offline の人間向け表示は `1:2` のような短い ref を用意し、
  `session --tab 1:2` と `urls --tab 1:2` で使えるようにする。
- 正式な generation 付き ID と JSON の `id` は維持する。Live は native ID / picker を使える。
- 短い ref は直前に提示した profile / context / generation への一意な対応で解決する。
  実装は private runtime directory（0700）内の `tab-refs.json`（0600）を使い、有効期限は300秒。
  保存するのは作成時刻・version と ref / ID / hashed profile identity / context / generation。
  Profile identity は browser / canonical path / device / inode の SHA-256。
  URL / title / Cookie / token / profile path 自体を cache に追加しない。
  現在の tab metadata の対応全体と比較し、別 profile/context の一覧で cache が置き換わった場合も拒否する。
- Cache 不在・期限切れ・profile 不一致・snapshot 変化は失敗し、`tabs` の再実行を案内する。
  現在の同じ index へ勝手に再解決しない。Picker も値を読む直前に再検証する。
- 非 TTY でも選択済み ref / 正式 ID は使える。対話の有無で scope の意味を変えない。

## 出力

- `tabs`: ref、context/container、title、URL を読むための専用表示。
  Backend / saved-or-live / snapshot の注記は簡潔にし、内部の timing / usage 辞書を通常表示の主役にしない。
- `urls`: stdout は一件一行の URL のみ。見出し・色・title・進捗を混ぜない。
  Tab の順と重複を保持する。`--tab` 指定なら一つ。
  制御文字を escape し、改行の注入で別 URL を偽装させない。
  URL 出力はユーザーの明示操作であり、completion / persistent cache には残さない。
- `cookies`: 件数、対象、読みやすい field labels、UTC expiry / unknown、flags。
  JSON object の再帰 dump を人間向け UI として流用しない。
- `session`: role / 判定根拠 / Cookie 値 / scope / 不足条件の読みやすいまとまり。
  Candidate を「ログイン済み」と表示しない。未分類・0件・取得不能を区別する。
- `--redact` と安全な新規 `--output` は維持。省略・折り返し・切り詰めをしたら明示し、
  完全な URL は `urls`、完全な構造化 record は JSON で取得できるようにする。
- JSON/NDJSON の既存構造・型・source / unknown / validation を維持する。
  新 ref を追加するなら既存 `id` を置換しない。
  新 `urls --json` は順序・重複を保つ URL string array。NDJSON はその配列を一行にする。
  Plain `urls --redact` は URL ごとに明示的な redacted marker を出し、raw URL を混ぜない。

## Help / errors / color

- Root help は用途・default・最短例を先にし、細かな options は関連する subcommand help へ整理する。
  `help [COMMAND]` と `COMMAND --help` を用意し、未知引数は正しい最短例で誘導する。
  現実装の command help は command 例に続けて共有 option registry を表示し、
  `-b/-f/-a/-c/-s/-h/-v` の短縮形もここで確認できる。Root help は短い用途案内を優先する。
- 短縮 flags の意味を覚えないと最初の操作ができない UI にしない。
  Default browser/profile、saved snapshot の限界、secret extraction の意味を help に示す。
- UI strings / comments は既存どおり English。利用説明は Japanese。
- `--color auto|always|never`。明示 option を優先し、auto は stream ごとの TTY、
  `NO_COLOR`（非空）、`TERM=dumb` を尊重する。
- JSON / NDJSON / `urls` の stdout と `--output` の file は常に ANSI-free。
  明示 `always` でも machine output に色を注入しない。
- Title / URL / Cookie 値の制御文字・ESC・OSC を escape。色だけで成功・失敗を区別しない。
  Narrow terminal / Unicode / 空 title に対応し、装飾のための新しい runtime を増やさない。

## P1 の受入条件

以下は gate の一覧であり、チェック済みの宣言ではない。Release / sanitizer / 実 shell /
browser の今回の実行結果を検証記録へ反映してから P1 完了を判断する。

1. 上記コマンドを synthetic Firefox fixture と managed protocol fixtures で検証する。
   Offline `tabs` / `urls`、help / completion が Cookie DB・key storage・HTTP・browser launch を
   呼ばないことも検証する。明示した managed live の tab metadata 接続は既存 protocol を維持し、
   Cookie 取得や新しい browser の起動には進まない。Help / completion は live 接続もしない。
2. TTY と pipe、`NO_COLOR`、`TERM=dumb`、explicit color、`--output`、
   JSON/NDJSON の ANSI 不在、Unicode・長い URL・制御文字を実際に検査する。
3. Profile 曖昧さ、非 TTY picker、cancel、古い短 ref、profile/context 変更、
   同名 Cookie、未知 lifetime、未知 backend、0件を検証する。
4. Legacy commands / machine schema / exit categories と全既存 tests を回帰確認する。
5. Bash/Zsh/Fish の実 completion に new commands / options / aliases を反映する。
   値や private URL を候補に出さず、補完では browser / Cookie / network を呼ばない。
6. Native C build、Release / ASan・UBSan、synthetic tests、
   専用 Firefox/Google Chrome smoke を通す。未アクセス環境は具体的に未検証とする。
7. `CLI.ja.md` と README を実装後の操作へ更新し、`VALIDATION.ja.md` に実行結果を追記する。
   User が reference より短い操作で tabs → URL / session / cookie に到達できる状態を示す。
