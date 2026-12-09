# 現行構成と維持する契約

Status: 実装済み baseline の説明。新規機能の採用表ではない。
動作の観測範囲は [検証記録](VALIDATION.ja.md)、次の実装範囲は
[active goal](GOAL_PROMPT.ja.md)、全体の順序は [roadmap](ROADMAP.ja.md) を正とする。

## 現在地

- Native C17 / `bsess`。現在の配布名は暫定名として維持する。
- 実測環境は Linux/NixOS x86_64。macOS・他 architecture の対応完了とは扱わない。
- Firefox offline / managed live、Google Chrome managed live / 条件付き offline を持つ。
- CMake/Ninja と pinned Nix flake、Bash/Zsh/Fish completion、合成 tests を持つ。
- 現行 CLI の仕様は [CLI reference](CLI.ja.md)。
  次期の用途別コマンドやカラー表示は [UX 仕様](UX.ja.md) の**未実装要件**。
- Source と docs に未 commit の差分が残っている可能性を最初に確認する。
  新規 repo とみなして作り直したり、reset / checkout / clean で既存作業を消したりしない。

## 現在の構成

```text
src/main.c           parser / dispatch / scope selection / rendering
src/completion.c     option registry / shell generators / metadata completion
src/offline.c        Firefox profiles / tabs / cookies / private DB+WAL snapshot
src/chrome_offline.c Chrome schema / scoped query / supported decryption
src/key_store.c      normal Secret Service / KWallet API
src/live.c           managed process lifecycle / CDP / WebDriver BiDi
src/session.c        pattern data / classification / candidate bundles
src/util.c           URL matching / bounded IO / runtime / output protection
include/bsess.h      shared contracts
data/                versioned default pattern database
```

現在は presentation と parser が `main.c` にまとまり、Linux process API も `live.c` にある。
OS adapter や独立した renderer が既に完成しているとは記載しない。
P1 では必要な CLI / presentation 分離だけを行い、OS 移植や依存 library 置換は P2/P3 に分ける。

## Session の区別

1. Browser state: windows / tabs / history / browser context。
2. Web session: session ID・認証 Cookie・CSRF 等の候補。
3. Session-only Cookie: 永続期限を持たない lifetime 分類。

現行 `-s` と次期 `session` コマンドは2。3の lifetime filter ではない。
Cookie 名の分類・値の取得・server が受理した事実は別の結果である。
Manual checker の成功を、全抽出結果の `validation` や capability に転記しない。

## UX 改善でも変更してはいけない契約

- URL/tab/context/profile を解決してから値を読む。別 profile・別 container を混ぜない。
- `--all` は選択 scope の全件。全サイト・全 profile・全 source の走査ではない。
- 既存の flag-only / `extract` では `-f/-a` の明示を維持する。
  次期 `session` / `cookies` は用途を明示するコマンド自体を preset 選択として扱う。
  その例外の正確な対応は [UX 仕様](UX.ja.md) に限定する。
- Firefox offline tab ID は snapshot generation に結び付く。
  短い ref や picker を追加しても、変化後の同じ index を別 tab に適用しない。
- Unknown の expiry / lifetime / SameSite / partition / authorization を false や成功に変換しない。
- 同名 Cookie の domain/path/context 差を保持する。勝手に一つを選んだり連結したりしない。
- 値の抽出は HTTP 操作ではない。抽出から browser を暗黙起動しない。
- JSON/NDJSON の既存 field・型・exit code の意味を、人間向け表示変更に便乗して壊さない。
  NDJSON は現行の result envelope 単位を維持する。
- stdout は data、stderr は診断・対話。ANSI、進捗、help を machine output へ混ぜない。
- Cookie/token、profile、私的 URL、account identity を cache・通常ログ・Git に残さない。
- 端末に渡す title/URL/value の制御文字を escape する。色や hyperlink として解釈しない。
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
