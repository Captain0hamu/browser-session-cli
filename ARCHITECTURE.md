# Architecture

## 責務は三つ

```text
入力・取得                    判定                         表示・出力
CLI options / profiles  ->   scope / session rules   ->   CLI / TUI / JSON
Firefox / Chrome / live      typed session model          serializer
```

1. **取得 adapter** は browser / disk / protocol の都合を処理します。判明していない値を補完しません。
2. **domain logic** は取得方法や terminal に依存せず、候補・scope・警告を決めます。
3. **境界 adapter** は入力検証・JSON 変換・表示を担います。判定中に wire format のキーを探す責務を持たせません。

## 型を使う理由

JSON object の文字列キーだけでは、role のタイプミスや値の寿命を C compiler が検査できません。
session domain では role / evidence などを enum、複数要素を長さ付き配列、所有される結果を専用の構造体と cleanup API で表します。
任意の文字列を role に代入できず、破棄の起点も一つになります。

nullable な値は「不明」と「既知の false / 空文字」を区別します。
chunk の番号と base、Cookie の scope、group への所属も、判定状態として扱います。
JSON の decode / encode に失敗した場合は error を返し、不完全な成功結果を返しません。

## 維持する不変条件

- 同名 Cookie でも scope が異なれば別 record として保持する。
- framework / generic name の一致は候補の根拠であり、server 認証の検証ではない。
- chunk に欠番や base との衝突があれば警告し、勝手に連結しない。
- wire schema・CLI の exit categories・redaction の意味を内部 refactor の都合で変更しない。
- borrowed input の寿命と owned result の破棄責務を API に記す。
- source / test の変更を許すローカル開発結果を、immutable release の検証証跡と混同しない。

## 移行境界 — 全体を型付けしたとは主張しない

今回の対象は Cookie selection と session classification / grouping です。
取得 adapter、CLI orchestration、TUI records、既存 renderer には `json_t *` が残ります。
`bs_session_bundles()` は既存 caller の出力互換性を守るための境界です。
これらを全て一度に変更せず、JSON 契約を tests で固定した上で domain 単位に移します。

## Cookie selection の境界

Cookie の name / domain / path / context、host-only / secure / session-only の既知・不明、
optional な numeric expiry は共通の borrowed metadata へ decode します。
session 判定も同じ metadata を使い、独立した二つの Cookie 解釈を持ちません。
query は URL / requested context / exact name に限定し、巨大な CLI options 全体を core に渡しません。
現在時刻は引数なので、期限の境界を固定時刻で test できます。

view は JSON record 内の文字列を借りるだけで、破棄処理を持ちません。
record の削除・交換後に view を再利用しないことが寿命の条件です。
session grouping の scope IDs は decoded batch 内だけで有効で、context の文字列や永続 ID ではありません。

Cookie value、SameSite、http-only、未知の protocol fields、構造化された partition まで
「完全な Cookie struct」へ詰め替えません。選択に不要な情報は元 record に保持し、既存 serializer へ渡します。
これにより typed selection が追加フィールドを落とす reserializer になることを防ぎます。

移行は policy の書き換えではありません。browser ごとの正規化、unknown / null、
domain / path の既存規則、取得時と最終出力前の期限確認を維持します。
特に Chrome の URL scope 判定は ciphertext / key access より前、exact name / candidate 判定は取得後です。
name に合わないから鍵のエラーを隠す、といった処理順の変更は行いません。

## 開発と配布を分ける

**普段:** `./dev test` → 必要な検証 tools を取得 → CMake → CTest。
未commit の source / tests を試せます。test registry は CMake の一つだけです。
Python は検証環境の依存で、通常 build / runtime の依存ではありません。

**CI / release:** source SHA と tools SHA を固定 → clean な二つの入力を確認 → 同じ CMake / CTest を実行。
static 配布では実際に使用した source / objects / library sources / relink tools を収録します。
この厳密な経路は maintainer の配布責務であり、最初の test 実行に SHA 管理を要求しません。

新しい build system を作るのではなく、ローカルでは既存 build の起動を短くし、配布時だけ入力を厳密に扱います。

## English summary

Acquisition adapters read browser-specific data; domain logic classifies it; presentation adapters serialize or render it.
Cookie selection and session classification share borrowed metadata and explicit typed state, rather than treating JSON key lookups as their domain model.
Candidate identification never implies successful server authentication, and unknown metadata must remain unknown.

Views must not outlive their backing records or survive record replacement. Time is an explicit input to selection. Unused fields stay in the original record, preserving arbitrary protocol metadata and output order.
This is an incremental migration, not a claim that the whole application is JSON-free. Existing acquisition payloads, output envelopes, profiles/tabs and TUI contracts remain JSON-based at explicit compatibility boundaries.
Local development allows edited working trees through `./dev test`; immutable source/tool pairing is reserved for CI and distribution. Both paths delegate to CMake and CTest.
