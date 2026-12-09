既存の native C17 CLI `bsess` を、`firefox-local` のように用途から短い操作で使える
user-friendly な CLI に改善してください。**今回の実装対象は P1（UX）のみ**です。
このファイルの全文を次の `/goal` に貼ります。過去のチャット履歴は不要です。
これは次の loop で実装を依頼する本文であり、単なる設計案や help 文言だけで終わらせないでください。

## 最初に読むもの

1. `AGENTS.md`
2. `docs/README.ja.md`
3. `docs/DESIGN.ja.md`
4. `docs/UX.ja.md` — P1 の採用要件・受入条件の正
5. `docs/ROADMAP.ja.md` — 今回と後続段階の境界
6. `docs/CLI.ja.md`、`docs/CAPABILITIES.ja.md`、`docs/VALIDATION.ja.md`

## 現在地と今回の目的

- この repo には実装済み source / tests / build files がある。設計だけの新規 repo ではない。
- Native C17、CMake/Ninja、pinned Nix flake、Linux/NixOS x86_64 が現行 baseline。
- Firefox offline / managed BiDi、実 Google Chrome managed CDP / 条件付き offline、
  OS key storage、completion、合成 tests、browser smoke、明示手動 checker が既にある。
- `VALIDATION.ja.md` に94 test methods と実 browser / 限定実サイト確認の記録がある。
  記録をそのまま今回の成功に流用せず、現在の source と環境で回帰確認する。
- 最初に `git status` / diff を読み、未 commit の差分があれば維持する。
  他の作業を破棄・reset・clean したり、本体を別言語や新規 skeleton へ置き換えたりしない。
- 現状は毎回多数の flags を組み合わせ、text が内部 JSON 構造の dump に近い。
  初心者が tabs → URL / session / Cookie に到達できる入口・表示・help を end-to-end で作る。

## 必須成果物

`docs/UX.ja.md` の詳細仕様に従い、少なくとも次を完成させてください。

1. `tabs` / `urls` / `session` / `cookies` の用途別コマンド。
   新しい簡単な入口では browser 省略時に Firefox、一意な profile を自動解決。
   Explicit instance があれば検証済み manifest の browser を使用できる。
   `session URL` は候補 bundle、`cookies URL` は scope 内 records とし、
   `-f/-a/-c/-s` の追加を要求しない。Target 不足・曖昧さは error。
2. Positional URL、`--url`、`--tab`、exact `cookies --name`、`--json`。
   競合を黙って上書きせず、subcommand 前後の options を一貫して扱う。
3. 人間が使える短い tab ref と明示 `--pick`。
   正式 ID / generation は残し、短 ref を別 snapshot / profile / context に誤適用させない。
   Picker は TTY だけ、選択・再検証まで metadata のみ、非 TTY / cancel は値なしで終了。
4. Tab 一覧、URL 一行出力、Cookie field 表示、session candidate 表示の専用 renderer。
   内部 timing / usage の辞書を通常 UI の中心にせず、必要な source / stale / unknown は示す。
5. 用途・最短例・default が分かる root / subcommand help と actionable errors。
   `help [COMMAND]` と `COMMAND --help`、`--color auto|always|never`、
   TTY / `NO_COLOR` / `TERM=dumb`、Unicode / narrow terminal を扱う。
6. JSON/NDJSON / `urls` stdout / output file は ANSI-free。
   旧 `-sf/-ac/-acs`、flag-only / `extract`、machine schema と exit categories を維持する。
7. Bash/Zsh/Fish completion を同じ command / option 定義から更新し、実 shell で検証する。
8. README / CLI reference / tests を実装と一致させ、実行した検証結果を追記する。

実装後の代表例:

```text
bsess tabs
bsess urls
bsess session https://example.test/
bsess session --tab 1:2
bsess session --pick
bsess cookies --tab 1:2 --name sessionid
bsess tabs --json
bsess session --url https://example.test/ --json --redact
```

`1:2` は表示した snapshot に結び付ける短 ref です。
`firefox-local` と同じ裸の index を現在の別 tab に適用する実装にはしないでください。

## Reference と設計上の制約

- Reference の `firefox-local` script は remote server へ転送済み。
  `command -v firefox-local`、`$HOME/.local/bin/firefox-local`、転送先や workspace の実ファイルを調べ、
  利用可能なら source / help を読み取りで参照する。PATH にないだけで不在と判断しない。
  既存 installation は変更しない。Reference の不正確な snapshot / tab / security 処理までコピーしない。
  不在でも `docs/UX.ja.md` の比較記録で進める。
- Main processing は C17 のまま。Python wrapper や外部 picker / UI runtime を導入しない。
  色・help のための大型依存を増やさず、後の自己完結 binary 化を妨げない。
- `src/main.c` / `src/completion.c` の既存 registry と backend contracts を先に読み、
  必要な parser / renderer 分離に留める。同じ option を複数箇所に別定義しない。
- 通常の曖昧さは UX 仕様に従って進め、確認待ちだけで止まらない。
  Scope / secret / compatibility の意味を変更する場合だけ衝突を具体的に示す。
- コード識別子・comments・CLI strings は English、利用・設計 docs は Japanese。
- 正式改名前なので今回の executable / repo 名は `bsess` / `browser-session-cli` のまま。

## 維持する境界

- 一つの選択 scope のみ。`all` を全サイト / 全 profile / 他 source の取得にしない。
- `session` は auth / CSRF 候補であって session-only lifetime filter やログイン証明ではない。
- Unknown fields、同名 Cookie、container / partition、server validation を潰さない。
- Completion / help / offline tab・URL metadata 操作では Cookie DB / key storage を読まず、
  browser / HTTP を起動しない。Cache に私的 URL / title / values を追加しない。
  明示した managed live の tab metadata 接続は既存 protocol に従い、
  それを禁止するために live tabs を壊さない。
- 元 browser profile / DB / lock files、installed `firefox-local`、NixOS 設定は変更しない。
- 元の process ownership、DB+WAL consistency checks、output permissions / cleanup を維持する。
- Color 追加に便乗して terminal control / OSC / untrusted title を実行させない。
- Test fixtures は synthetic。過去の実 Firefox / GitHub 利用許可を今回の自動試験へ引き継がない。
  `check_real_firefox.py` は explicit opt-in manual checker のまま CI へ登録しない。

## 今回しないこと

P2 の macOS / 他 arch 実装、全面的な OS adapter refactor、
P3 の crypto / HTTP / JSON library 置換や static 配布化、
P4 の改名、P5 の installer / release 自動公開は今回実装しません。
汎用 request / Cookie import / watch / daemon / DOM・storage 取得も追加しません。
これらを未実装・未検証と明示し、課題は ROADMAP へ記録してください。
名称や将来の installer の確認待ちで、今回の UX を止めないでください。

## 実行と完了条件

- Release と ASan/UBSan で build し、全既存 tests と新 UX tests を実行・修正する。
- PTY / pipe / output file / `NO_COLOR` / explicit color / JSON / NDJSON / URL 一行出力、
  Unicode / control characters / 長い URL を検証する。
- Safe short ref の stale / profile / context mismatch、非 TTY picker、EOF / cancel、
  曖昧な profile、同名 Cookie、0件と取得不能、legacy parsing を検証する。
- Shell completion を実 Bash / Zsh / Fish で確認する。
- 専用 synthetic site と temporary profile で Firefox / 実 Google Chrome smoke を実行し、
  旧・新 CLI の scope / values / source が一致することを確認する。
  実行不能な依存は特定し、text review を runtime 検証の代わりにしない。
- 変更した docs の links / command names / filenames と実装を照合する。
- 最後に新しい最短操作例、変更ファイル、written / built / tests / browser verified、
  未解決事項を分けて報告する。P1 の受入条件を満たしたら止め、後続 phase へ自動突入しない。
