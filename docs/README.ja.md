# 開発資料の入口

更新: 2026-12-09。現在の executable は `bsess`、repo 名は `browser-session-cli`。
本日の整理は**文書のみ**。下記の新 UX・OS 移植・installer はまだ実装していない。

## 次の loop

**[GOAL_PROMPT.ja.md](GOAL_PROMPT.ja.md) の全文を `/goal` に設定する。**
次回の対象は **P1: CLI / help / terminal UX** だけ。
P1 の完了後に P2 以降の goal を切り出す。一つの loop に移植・改名・配布を詰め込まない。

読む順:

1. Repo root の [AGENTS.md](../AGENTS.md)
2. [現行構成・維持する契約](DESIGN.ja.md)
3. [次期 UX 仕様](UX.ja.md)
4. [段階・優先度・完了 gate](ROADMAP.ja.md)
5. [実測済みの検証記録](VALIDATION.ja.md)
6. [次回 goal 本文](GOAL_PROMPT.ja.md)

## 資料の役割

| 資料 | 内容 / 状態 |
|---|---|
| [DESIGN](DESIGN.ja.md) | 現行 architecture と変えてはいけない契約 |
| [CLI](CLI.ja.md) | 現在の CLI。次期コマンドの実装完了とは扱わない |
| [UX](UX.ja.md) | **P1 の採用済み・未実装要件**、reference 比較、受入条件 |
| [ROADMAP](ROADMAP.ja.md) | P1 → P2 → P3 → P4/P5 の依存関係 |
| [GOAL_PROMPT](GOAL_PROMPT.ja.md) | 次の `/goal` に貼る P1 実装依頼 |
| [CAPABILITIES](CAPABILITIES.ja.md) | 現行 backend の対応表 |
| [VALIDATION](VALIDATION.ja.md) | Build / tests / browser / 限定的な実サイト確認の実測 |
| [PORTABILITY](PORTABILITY.ja.md) | 現在の Linux 依存、未対応 OS、友人端末試験の注意 |
| [CHROME_OFFLINE](CHROME_OFFLINE.ja.md) | 現行 provider / ciphertext の根拠と再現 |
| [BENCHMARK](BENCHMARK.ja.md) | 合成 fixture による性能計測手順 |

## 今回の整理

- 初期の「設計だけ」「未実装」という古い DESIGN を、現在の構成・契約へ置き換えた。
- 古い A〜J の候補集 `FEATURES.ja.md` は削除した。
  過去の候補名だけで採用と判断しない。今の優先範囲は UX と ROADMAP に集約した。
- 最初から全 backend を作り直す旧 GOAL を、既存実装を拡張する P1 用に置き換えた。
- CLI reference・実測記録・移植性監査・crypto 根拠は、後続作業に必要なので残した。
- Root README / AGENTS の参照も合わせる。旧仕様や古い機能 ID のための archive は増やさない。
- Code / tests / build / installed `firefox-local` / browser profile はこの整理では変更しない。

## 状態の読み方

「採用済み」は実装依頼の範囲であり、動作済みを意味しない。
「Build 成功」「合成 tests 成功」「実 browser 成功」「対象 OS 実機成功」は別に記録する。
別 OS / 別 CPU / 別 browser build の成功を、現在の一台での実測から推測しない。
