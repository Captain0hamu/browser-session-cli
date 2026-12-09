# P2〜P5 の継続 goal

ユーザーの追加依頼: 「後続phaseも順に取り掛かって全部終わったら戻ってきて」。
P1 の既存差分を維持し、[ROADMAP](ROADMAP.ja.md) の順に実装・実測する。
本書が P1 完了後の active goal。以前の [P1 本文](GOAL_PROMPT.ja.md) は完了した scope の記録。

## 今回の進行

1. P2a: Linux の process identity / verified shutdown / descendant cleanup、randomness、pipe、
   file timestamps、executable / profile / runtime paths、RSS を OS 境界へ抽出する。
   PID reuse 防止・scope・元 profile の非変更・秘密値の扱いを維持する。
   Test / smoke は `tempfile` / `TMPDIR` を利用し、開発用の固定 directory を要求しない。
2. P2b: まず既存 CPU の Linux x86_64 を、NixOS 以外の native dependency 環境で検証する。
   別 OS/arch は別 target の gate とし、Linux の成功を macOS/arm64 の成功に転用しない。
3. P3: 検証済み target の配布 artifact、内蔵 default rules、依存・license・実行時要件、
   Nix store / source checkout なしでの移設検証を完成させる。
4. P4: 決定した正式名で一貫した移行、旧名互換と tests を実装する。
5. P5: 検証済み target の installer、release/checksum、rollback/uninstall、CI、公開 gate。

## 決定・外部依存の扱い

- 本体 license は追加確認「MIT License で進めてよいですか？」への「はい」で承認済み。
  `LICENSE` に MIT を採用する。依存 library の license は別に保持する。
- 正式名は `seshpeek`、legacy entrypoint は `bsess`、version は0.3.0。
  [release.json](../release.json) を定義元とし、[MIGRATION](MIGRATION.ja.md) の互換方針で P4 を進める。
- P1 / P2 と P3 static candidate の技術検証は完了した記録を維持する。
  P3 の最終 material / pristine・modified GLib relink、P4 の local 改名回帰は追加検証を通過した。
  P5 installer43 / release24の個別試験と stable-lock uninstall / reinstall の native lifecycle は通過した。
  以前の Release / ASan・UBSan 各13 suites、Nix package と修正後 Debian gate も成功した。
  Remote は `Captain0hamu/seshpeek` へ改名済み、旧 URL の301 redirect と repository ID 保持を確認。
  最新 installer 強化後の全 suite 再確認・最新 remote CI / tag / 公開 gate は未完了で、P5全体は完了扱いしない。
- 実機・runner、署名鍵、公開 asset、認可がない gate は未完了とする。
- 必要なユーザー判断・外部操作が blocker になった場合だけ、完了範囲と必要入力を明示して停止する。
- 実 profile / 実サイトを自動 tests に使用せず、実 browser は dedicated temporary profile と
  loopback synthetic site に限定する。Remote 公開前には秘密値と配布条件を検査する。
