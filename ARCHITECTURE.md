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

今回の対象は session classification / grouping です。
取得 adapter、CLI orchestration、TUI records、既存 renderer には `json_t *` が残ります。
`bs_session_bundles()` は既存 caller の出力互換性を守るための境界です。
これらを全て一度に変更せず、JSON 契約を tests で固定した上で domain 単位に移します。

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
The session domain uses explicit types, bounded collections, and documented ownership rather than JSON key lookups as its state model.
Candidate identification never implies successful server authentication, and unknown metadata must remain unknown.

This is an incremental migration, not a claim that the whole application is JSON-free. Existing backend, orchestration, and TUI contracts remain JSON-based at explicit compatibility boundaries.
Local development allows edited working trees through `./dev test`; immutable source/tool pairing is reserved for CI and distribution. Both paths delegate to CMake and CTest.
