# 開発資料の入口

更新: 2026-12-10。正式名 `seshpeek` / legacy `bsess`。
先行 Linux x86_64 配布 goal は公開 v0.3.0まで完了。現在は複数 Linux distro / CPU と macOS の porting goal を実装中。
既存 v0.3.0 tag / assets は変更しない。
名前・version の正は [release.json](../release.json)。Remote は `Captain0hamu/seshpeek` へ改名済み。
P1 の用途別 CLI / help / terminal UX は実装し、今回の回帰 gate を通過した。
実測結果は [VALIDATION](VALIDATION.ja.md) の記録に限り、旧 release と新しい main の結果を区別する。

## Active loop

**[GOAL_PORTABILITY.ja.md](GOAL_PORTABILITY.ja.md) が2026-12-10の追加依頼後の active goal。**
複数 Linux distro / CPU architecture と macOS の移植性改善が主目標。README 刷新は副作業。
[GOAL_REMAINING.ja.md](GOAL_REMAINING.ja.md) は先行する Linux x86_64 配布 goal の記録。
Linux host の最新 Release / ASan・UBSan は各14 suites成功。Installer57 / release24 / completion-build5を含む。
Cross-safe completion、POSIX / Linux metadata 分離、明示 experimental Darwin Firefox-offline-only adapter を実装した。
Ubuntu26.04 / Alpine3.23の Nixなし build / 14 suites、Fedora43の歴史的 gate は成功。
Fedora43は EOL のため既定の推奨対象にせず、Fedora45の現行 gate は進行中。
AArch64 static cross build / QEMU synthetic testsと、macOS arm64 / Intel の native Firefox-offline-only CI が成功した。
Native ARM / ARM実 browser、macOS managed live / Chrome / Keychain / packaging は未完了。
新しい installer PATH setup は main の機能であり、既存 tag / assets の機能へ読み替えない。
公開 [v0.3.0](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0) は immutable `bbb2e2f` のもの。
公開 assets の匿名 HTTPS / checksum / network install を確認したが、新 portや main の PATH機能は含まない。
最新 main の Mac warning修正の native再確認、Fedora45、native ARM等は別の未完了 gate。
実機未検証の target や未公開 artifact を、対応・公開済みと扱わない。

読む順:

1. Repo root の [AGENTS.md](../AGENTS.md)
2. [現行構成・維持する契約](DESIGN.ja.md)
3. [P1 UX 仕様・受入条件](UX.ja.md)
4. [段階・優先度・完了 gate](ROADMAP.ja.md)
5. [実測済みの検証記録](VALIDATION.ja.md)
6. [Active goal 本文](GOAL_PORTABILITY.ja.md)
7. [正式名への移行と互換方針](MIGRATION.ja.md)

## 資料の役割

| 資料 | 内容 / 状態 |
|---|---|
| [DESIGN](DESIGN.ja.md) | 現行 architecture と変えてはいけない契約 |
| [CLI](CLI.ja.md) | P1 用途別コマンドと旧操作の reference |
| [UX](UX.ja.md) | **P1 実装・回帰 gate 通過**、reference 比較、受入条件 |
| [ROADMAP](ROADMAP.ja.md) | P1 → P2 → P3 → P4/P5 の依存関係 |
| [GOAL_PROMPT](GOAL_PROMPT.ja.md) | 完了した P1 実装依頼 |
| [GOAL_REMAINING](GOAL_REMAINING.ja.md) | 追加依頼後の P2〜P5 継続 goal |
| [GOAL_PORTABILITY](GOAL_PORTABILITY.ja.md) | **現在の active goal**: 複数 distro / CPU / macOS、対象別の実測 gate |
| [BUILDING](BUILDING.ja.md) | Native / cross build、依存 API と completion の build-host 条件 |
| [DARWIN_EXPERIMENTAL](DARWIN_EXPERIMENTAL.ja.md) | Firefox offline-only の実装境界。両arch native CI成功と未実装capabilitiesは Validationで区別 |
| [CAPABILITIES](CAPABILITIES.ja.md) | 現行 backend の対応表 |
| [VALIDATION](VALIDATION.ja.md) | Build / tests / browser / 限定的な実サイト確認の実測 |
| [PORTABILITY](PORTABILITY.ja.md) | 現在の Linux 依存、未対応 OS、友人端末試験の注意 |
| [DISTRIBUTION](DISTRIBUTION.ja.md) | P3 static candidate の測定、再現 build、runtime / license gate |
| [MIGRATION](MIGRATION.ja.md) | P4 の正式名・旧名互換・環境変数・runtime・KWallet 認可 |
| [INSTALL](INSTALL.ja.md) | Local assets、installer 要件、transaction / rollback / uninstall、明示 native smoke |
| [THIRD_PARTY](THIRD_PARTY.ja.md) | 本体 MIT と依存 notices / source / relink 材料の配布方針 |
| [SECURITY](../SECURITY.md) | 秘密を含めない脆弱性報告の案内 |
| [CHROME_OFFLINE](CHROME_OFFLINE.ja.md) | 現行 provider / ciphertext の根拠と再現 |
| [BENCHMARK](BENCHMARK.ja.md) | 合成 fixture による性能計測手順 |

## P1 の入口

```text
seshpeek tabs
seshpeek urls
seshpeek session https://example.test/
seshpeek cookies --tab 1:2 --name sessionid
seshpeek session --pick
```

Firefox / 一意な profile が default。曖昧さは error にし、`--profile` で選ぶ。
短 ref は300秒の private cache と profile の hashed identity / context / snapshot に結び付く。
Path / URL / title / 値は cache に保存しない。Picker は TTY の metadata 選択・再検証のみを先に行う。
詳細・legacy 互換性・machine output / color の契約は [CLI](CLI.ja.md) を参照する。

## 状態の読み方

「採用済み」は実装依頼の範囲、「実装済み」は source の状態であり、検証完了を意味しない。
「Build 成功」「合成 tests 成功」「実 browser 成功」「対象 OS 実機成功」は別に記録する。
別 OS / 別 CPU / 別 browser build の成功を、現在の一台での実測から推測しない。
