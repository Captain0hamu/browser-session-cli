# 開発資料の入口

更新: 2026-12-09。現在の executable は `bsess`、repo 名は `browser-session-cli`。
P1 の用途別 CLI / help / terminal UX は実装し、今回の回帰 gate を通過した。
実測結果は [VALIDATION](VALIDATION.ja.md) の記録に限る。追加依頼により P2〜P5 の継続作業へ進んだ。

## Active loop

**[GOAL_REMAINING.ja.md](GOAL_REMAINING.ja.md) が追加依頼後の active goal。**
P2 → P3 → P4 → P5 の gate を順に検証する。P1 の互換性・既存差分は維持する。
未選定の license / 正式名や実機未検証の target を、完了した扱いにはしない。

読む順:

1. Repo root の [AGENTS.md](../AGENTS.md)
2. [現行構成・維持する契約](DESIGN.ja.md)
3. [P1 UX 仕様・受入条件](UX.ja.md)
4. [段階・優先度・完了 gate](ROADMAP.ja.md)
5. [実測済みの検証記録](VALIDATION.ja.md)
6. [Active goal 本文](GOAL_PROMPT.ja.md)

## 資料の役割

| 資料 | 内容 / 状態 |
|---|---|
| [DESIGN](DESIGN.ja.md) | 現行 architecture と変えてはいけない契約 |
| [CLI](CLI.ja.md) | P1 用途別コマンドと旧操作の reference |
| [UX](UX.ja.md) | **P1 実装・回帰 gate 通過**、reference 比較、受入条件 |
| [ROADMAP](ROADMAP.ja.md) | P1 → P2 → P3 → P4/P5 の依存関係 |
| [GOAL_PROMPT](GOAL_PROMPT.ja.md) | 完了した P1 実装依頼 |
| [GOAL_REMAINING](GOAL_REMAINING.ja.md) | 追加依頼後の P2〜P5 継続 goal |
| [CAPABILITIES](CAPABILITIES.ja.md) | 現行 backend の対応表 |
| [VALIDATION](VALIDATION.ja.md) | Build / tests / browser / 限定的な実サイト確認の実測 |
| [PORTABILITY](PORTABILITY.ja.md) | 現在の Linux 依存、未対応 OS、友人端末試験の注意 |
| [DISTRIBUTION](DISTRIBUTION.ja.md) | P3 static candidate の測定、再現 build、runtime / license gate |
| [CHROME_OFFLINE](CHROME_OFFLINE.ja.md) | 現行 provider / ciphertext の根拠と再現 |
| [BENCHMARK](BENCHMARK.ja.md) | 合成 fixture による性能計測手順 |

## P1 の入口

```text
bsess tabs
bsess urls
bsess session https://example.test/
bsess cookies --tab 1:2 --name sessionid
bsess session --pick
```

Firefox / 一意な profile が default。曖昧さは error にし、`--profile` で選ぶ。
短 ref は300秒の private cache と profile の hashed identity / context / snapshot に結び付く。
Path / URL / title / 値は cache に保存しない。Picker は TTY の metadata 選択・再検証のみを先に行う。
詳細・legacy 互換性・machine output / color の契約は [CLI](CLI.ja.md) を参照する。

## 状態の読み方

「採用済み」は実装依頼の範囲、「実装済み」は source の状態であり、検証完了を意味しない。
「Build 成功」「合成 tests 成功」「実 browser 成功」「対象 OS 実機成功」は別に記録する。
別 OS / 別 CPU / 別 browser build の成功を、現在の一台での実測から推測しない。
