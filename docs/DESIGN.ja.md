# 現行構成と維持する契約

Status: P1 を含む source 構成の説明。P1 の今回の回帰 gate は通過。新規機能の採用表ではない。
動作の観測範囲は [検証記録](VALIDATION.ja.md)、次の実装範囲は
[active goal](GOAL_REMAINING.ja.md)、全体の順序は [roadmap](ROADMAP.ja.md) を正とする。

## 現在地

- Native C17 / 正式名 `seshpeek`、legacy entrypoint `bsess` の local 移行回帰は通過。
  [release.json](../release.json) を名前・version の正とし、互換方針は [MIGRATION](MIGRATION.ja.md)。
- 実測環境は Linux/NixOS x86_64。macOS・他 architecture の対応完了とは扱わない。
- Firefox offline / managed live、Google Chrome managed live / 条件付き offline を持つ。
- CMake/Ninja と pinned Nix flake、Bash/Zsh/Fish completion、合成 tests を持つ。
- 現行 CLI の仕様は [CLI reference](CLI.ja.md)。
  用途別コマンドやカラー表示は実装済み。[UX 仕様](UX.ja.md) の受入条件と検証完了は別扱い。
- Source と docs に未 commit の差分が残っている可能性を最初に確認する。
  新規 repo とみなして作り直したり、reset / checkout / clean で既存作業を消したりしない。

## 現在の構成

```text
src/main.c           parser / dispatch / scope selection / output encoding
src/ux.c             snapshot-bound offline refs / metadata-only TTY picker
src/render.c         human tabs / URLs / cookies / session rendering / color / escaping
src/platform_posix.c Linux file identity / units / paths / shared runtime policy
src/process_linux.c  Linux process identity / pidfd / descendants / randomness / pipe
src/completion.c     option registry / shell generators / metadata completion
src/offline.c        Firefox profiles / tabs / cookies / private DB+WAL snapshot
src/chrome_offline.c Chrome schema / scoped query / supported decryption
src/key_store.c      normal Secret Service / KWallet API
src/live.c           managed process lifecycle / CDP / WebDriver BiDi
src/session.c        pattern data / classification / candidate bundles
cmake/default_patterns.h.in build-time embedded default rules (single data source)
src/util.c           URL matching / bounded IO / runtime / output protection
include/bsess.h      shared contracts
include/bsess_platform.h file / path / runtime adapter contract
include/bsess_process.h  owned-process adapter contract
data/                versioned default pattern database
```

P1 は用途別 presentation と選択補助を分離した。Legacy / lifecycle 等の汎用 text 表示と
JSON encoding は `main.c` に残る。継続 P2a で Linux process / file / path / units を adapter へ抽出した。
現在の adapter は Linux のみ。Protocol と supervisor orchestration は `live.c` に維持し、
Darwin 移植や依存 library 置換の完了とは扱わない。P3 candidate は既存 libraries を static link し、
default rules を内蔵する。Source / notices / relink material の技術 gate は通過した。
通常の dynamic Nix package、static artifact、公開 release の gate は区別する。

用途別 `session` / `cookies` は fetch+session / all+cookie の preset。
新しい入口は Firefox と一意な default/profile を選び、明示 instance では検証済み browser を使う。
競合・不足 target・曖昧さを error にし、legacy flags を新 preset に混在させない。

Offline 短 ref は private runtime の0600 cache（directory 0700、有効300秒）で
profile の SHA-256 identity（browser / canonical path / device / inode）、context、
generation、正式 ID、ref に束縛する。Path 自体、URL、title、値は保存しない。
現在の metadata 全体との一致を確認し、stale / scope mismatch は再一覧を要求する。
正式 `id` は置換しない。Completion の ID-only cache は別で、選択検証の代用にはしない。

明示 picker は stdin/stderr TTY のみ。Metadata で選び、tab の ID / URL / context / generation を
再取得して比較してから値の取得へ進む。Cancel / EOF / 非 TTY は値なしで終了する。
Offline tabs/urls は Cookie DB / key storage / browser 起動 / HTTP を使わず、
明示 managed live tabs/urls は既存 protocol の metadata 接続だけを使う。

## Session の区別

1. Browser state: windows / tabs / history / browser context。
2. Web session: session ID・認証 Cookie・CSRF 等の候補。
3. Session-only Cookie: 永続期限を持たない lifetime 分類。

現行 `-s` と `session` コマンドは2。3の lifetime filter ではない。
Cookie 名の分類・値の取得・server が受理した事実は別の結果である。
Manual checker の成功を、全抽出結果の `validation` や capability に転記しない。

## UX 改善でも変更してはいけない契約

- URL/tab/context/profile を解決してから値を読む。別 profile・別 container を混ぜない。
- `--all` は選択 scope の全件。全サイト・全 profile・全 source の走査ではない。
- 既存の flag-only / `extract` では `-f/-a` の明示を維持する。
  `session` / `cookies` は用途を明示するコマンド自体を preset 選択として扱う。
  その例外の正確な対応は [UX 仕様](UX.ja.md) に限定する。
- Firefox offline tab ID は snapshot generation に結び付く。
  短い ref や picker を追加しても、変化後の同じ index を別 tab に適用しない。
- Unknown の expiry / lifetime / SameSite / partition / authorization を false や成功に変換しない。
- 同名 Cookie の domain/path/context 差を保持する。勝手に一つを選んだり連結したりしない。
- 値の抽出は HTTP 操作ではない。抽出から browser を暗黙起動しない。
- JSON/NDJSON の既存 field・型・exit code の意味を、人間向け表示変更に便乗して壊さない。
  抽出 NDJSON は現行の result envelope 単位を維持する。新 `urls` は URL string array、
  NDJSON はその配列全体を一行で出し、順序と重複を保持する。
- stdout は data、stderr は診断・対話。ANSI、進捗、help を machine output へ混ぜない。
- Cookie/token、profile、私的 URL、account identity を cache・通常ログ・Git に残さない。
- 端末に渡す title/URL/value の制御文字を escape する。色や hyperlink として解釈しない。
- `--color auto|always|never` は人間向け text のみ。Auto は stream の TTY / 非空 `NO_COLOR` /
  `TERM=dumb` を尊重し、明示 option を優先する。Machine output / URLs / output file は常に ANSI-free。
- 元 DB / WAL / lock file を書き換えない。Private copy の permissions・期限・cleanup を維持する。
- Stable stat と `quick_check` は atomic/latest snapshot の保証ではない。
- Managed process の所有確認・PID 再利用対策を弱めない。自分が起動した tree だけ停止する。
- OS key storage は通常の認可 API のみ。鍵作成・自動 unlock・basic/空鍵 fallback を追加しない。
- 既存 `firefox-local` installation と system configuration は変更しない。

## 検証と資料の分離

自動 tests は synthetic data。Browser smoke は専用 profile と loopback fixture。
実サイト確認は別の明示 opt-in manual checker とし、CI / completion から実行しない。
過去の既存 Firefox 利用許可を、次の loop の自動実サイト試験の許可として引き継がない。

| 資料 | 正とする内容 |
|---|---|
| [CLI](CLI.ja.md) | 現在動くコマンド |
| [Capabilities](CAPABILITIES.ja.md) | 現行 backend の範囲 |
| [Validation](VALIDATION.ja.md) | 実際に実行・観測した証拠 |
| [Portability](PORTABILITY.ja.md) | 現在の OS / ABI / 配布制限 |
| [Chrome offline](CHROME_OFFLINE.ja.md) | Source revision・crypto・provider 根拠 |
| [Benchmark](BENCHMARK.ja.md) | 計測方法。速度の数値は Validation |

将来の希望・予定をこれらの「実装済み」「検証済み」に先回りして書かない。
