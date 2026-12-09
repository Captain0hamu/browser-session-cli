# 追加機能候補

以下はすべて**未採用・未実装**。採用するものだけ goal prompt 末尾へ転記する。
おすすめは A・B・C・D。機能の数より、取得元・対象・誤認の診断を先に整える。

## A. `doctor` / `explain` の詳細化

Browser build、profile、backend capability、Cookie DB/schema、lock、
URL/domain/path/context の除外理由、session rule の根拠を表示。
診断の標準出力では値を伏せる。0件と取得不能を区別する。

採用欄:
- [ ] A: doctor/explain を詳細化する。
- 追加条件:

## B. Interactive tab picker

`--pick` で browser/profile/context/tab を対話選択。
非 TTY では暗黙に停止せず、明示的な入力を要求する。
決定時に URL と snapshot generation を再確認する。

採用欄:
- [ ] B: tab picker を追加する。
- 追加条件:

## C. 拡張 local fixture site と request preview

必須の基本 fixtures/local integration smoke を超え、テスト専用 local site に
session Cookie、CSRF、token refresh、
chunk、partition/container 相当のケースを用意する。
送信前の request preview は Cookie/CSRF の出典と不足条件を表示し、実送信と分ける。
実際のユーザー session を CI の fixture にしない。

採用欄:
- [ ] C: local fixture site / request preview を追加する。
- 追加条件:

## D. Session diff / watch

同じ scope の変化、期限、rotation、tab/context の変化を監視。
標準出力は値を伏せ、ログに token を残さない。
値比較は短命な process-local key の HMAC 等を検討し、単純な永続 token hash も避ける。
別プロセス間の比較を採用するなら鍵と保存期間を別途設計する。

採用欄:
- [ ] D: diff/watch を追加する。
- 追加条件:

## E. 明示的な `request` 実行

抽出の `fetch` と独立したコマンド。まず preview。
明示した endpoint/method/context にだけ送信する。
Redirect 先へ認証情報を引き継ぐ条件、Origin/Referer、CSRF、TLS、
timeout/cancel、response の秘密値、retries の副作用を設計する。
ID token や refresh token を bearer token として自動送信しない。
検証済みの認証成立と未検証の候補を区別する。

採用欄:
- [ ] E: request 実行を追加する。
- 対象 endpoint と必要な操作:
- 送信確認の条件:

## F. Managed browser の tab 制御

Open/focus/navigate/reload と、明示確認付きの close。
対象は接続済み managed instance の明示した tab/context。
同名・同 URL の別タブ、navigation 中、disconnected target を扱う。
Offline backend では capability error を返す。

採用欄:
- [ ] F: tab 制御を追加する。
- 必要な操作:

## G. Site-specific rules と rule test

必須の汎用/framework rule schema を拡張し、
domain/origin/URL pattern 単位の設定、優先順位、schema validation、
synthetic fixture による rule test と判定説明。
任意 code や shell command を rule として実行しない。

採用欄:
- [ ] G: site-specific rules / rule test を追加する。
- 追加条件:

## H. Browser storage の明示取得

指定した live origin の localStorage/sessionStorage などを別 source として取得。
Cookie と混同せず、origin/frame/context を保持する。
`--all` だけで自動的に全 origin の storage 取得を有効化しない。
どの source を追加するか明示する。

採用欄:
- [ ] H: browser storage を追加する。
- 対象 source と scope:

## I. 値の保存・復元

Managed profile 内の Cookie 追加・更新・削除、backup/restore 等。
読み取りとは別機能で、domain/path/context、期限、rollback、競合、
失効済み session、server 側状態との不一致を扱う。
取り込んだデータだけでログインが復元できると約束しない。

採用欄:
- [ ] I: 保存・復元を追加する。
- 必要な操作と保存方式:

## J. 常駐 broker

起動時間・接続維持の benchmark で必要と分かった場合だけ検討。
Unix socket の権限、client authorization、idle timeout、context 分離、
memory lifetime、停止・再接続を含める。
最初から daemon を必須にはしない。

採用欄:
- [ ] J: broker を追加する。
- 必要な理由と条件:

## 自由追加

- 機能名:
- 期待する CLI:
- 対象 browser/backend:
- 入力と出力:
- 成功条件:
- 既存仕様との優先順位:
