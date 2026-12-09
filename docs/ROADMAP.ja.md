# 開発順序と完了 gate

Status: 採用した方向と段階分け。全項目を次の一回の loop へ入れる依頼ではない。
正式名は `seshpeek`（旧名 `bsess`）。P4 local 移行回帰と remote の `seshpeek` への改名は完了。P1 は完了し、ユーザーの追加依頼により
active goal は [P2〜P5 の継続](GOAL_REMAINING.ja.md) に移行した。

## 優先順位と依存関係

```text
現行 baseline・検証記録を維持
  → P1: 用途別 CLI / help / terminal UX
  → P2: OS 依存の分離・対象ごとの native 実装
  → P3: 自己完結 binary・再現可能な配布 build
  → P4: 新しい tool / repo 名への一括移行
  → P5: installer / release / 公開 repo 整備・友人端末試験
```

UX を作り直しながら OS・crypto・linker・名前まで同時に変更しない。
P2 は OS/arch 一つずつ、P3/P5 は artifact 一つずつの小さな goal に分けられる。
後続段階に必要な課題は記録してよいが、active scope を勝手に拡大しない。

## P1 — まず日常の操作を短くする【実装済み・回帰 gate 通過】

用途別 `tabs` / `urls` / `session` / `cookies`、default 解決、300秒の snapshot-bound short ref、
metadata-only TTY picker、専用 renderer / color / help、completion は source に実装した。
今回の Release / ASan・UBSan / 全回帰 / 実 shell / Firefox・実 Google Chrome smoke の
gate を通過した。今回の結果は [VALIDATION](VALIDATION.ja.md) の P1 追記を参照する。
P1 は完了。P2 以降は追加の明示依頼を受け、別の継続 goal として進める。

**入口:** 現行 source / tests / `git status` / diff を調べ、baseline と既存差分を確認する。

**成果物:** [UX.ja.md](UX.ja.md) のコマンド、safe short ref / picker、
専用表示、color / help、completion、互換性 tests。
`session` / `cookies` の用途 preset により、毎回 browser・scope flags・出力 flags を組み立てなくて済む。
単なる plan・help の化粧直しではなく、取得から選択・表示まで end-to-end で仕上げる。

**Exit gate:** 旧操作を壊さず、新操作・TTY / machine output・generation guard が実測で成功。
README / CLI / tests / completion が一致する。ここで次の goal に区切る。

**行わない:** macOS 実装、依存 library の全面置換、改名、installer、
新しい HTTP request / Cookie restore / watch / storage 機能。
軽い CLI / renderer 分離以外の大規模 refactor を先行させない。

## P2 — OS 別実装と移植性

**状態: P2a と Linux x86_64 target の gate 通過。** NixOS と native Debian userspace で
Release / ASan・UBSan、全 suites、専用 Firefox / 実 Chrome / keyring を検証した。
Mac / ARM は未実装・未検証の別 target として残す。

**依存:** P1 の CLI と出力契約が安定したこと。
現状の依存一覧は [PORTABILITY](PORTABILITY.ja.md) を使い、監査を最初から重複させない。

### P2a: Linux baseline を壊さず境界を作る

- Process identity / owned shutdown / child cleanup、randomness、pipe、
  stat timestamps、executable / runtime / profile 探索、RSS 単位を OS 境界へまとめる。
- 取得・正規化・分類・表示の共通 C17 core に platform-specific な推測を散らさない。
- `pidfd` / start-time の安全性を、無条件 `kill(PID)` への置換で弱めない。
- 開発環境由来の `/tmp/opencode` 必須条件を tests から外すか明示設定にし、
  正常な private temp / `TMPDIR` と permissions を検証する。

### P2b: 対象 OS / CPU を一つずつ追加

候補 matrix（この表は対応済みという意味ではない）:

| Target | 位置付け |
|---|---|
| Linux x86_64 / NixOS | 現行の実測 baseline を維持 |
| Linux x86_64 / 非 NixOS | 少なくとも別 distribution で build / runtime を確認 |
| macOS arm64 / Apple Silicon | 別 OS 実装候補。友人端末・CI の入手状況から順序を決める |
| macOS x86_64 / Intel | 別 artifact として build / runtime を確認 |
| Linux aarch64 | Compiler / library / 実 browser の供給を確認して追加 |
| Windows | 今回の系列では対象外。後の独立した計画にする |

- macOS は process lifecycle、profile / app bundle、Keychain、
  対象 Chrome build の暗号形式、stat / RSS、signing 前提を実装・実機検証する。
- Chrome の正式 binary がその target に存在するか確認する。
  存在しない組合せを Chromium で代用せず、browser 別 capability に未対応を記載する。
- Cross compile 成功だけで対象 OS での動作済みにしない。
  実機 / 正規 runner がなければ未検証を残し、その target の release gate を閉じる。
- 友人から受け取るのは OS/arch/version/status のみ。Profile、Cookie、私的 URL を収集しない。

**Exit gate（target ごと）:** build、synthetic tests、専用 browser、
native OS key storage の適用範囲、cleanup、明確な unsupported state を確認。
実サイトは別の明示 opt-in 手動確認。移植の自動 tests に既存 session を使わない。

## P3 — 自己完結した配布 binary

**状態: Linux x86_64 static candidate と配布 material の技術 gate 通過。公開 gate は未完了。**
Default rules を内蔵し、pinned musl/static libraries の `.#portable` candidate を build した。
Nix store / project source がない Debian でも offline / actual browser / keyring を確認した。
本体 MIT は承認済み。0.3.0の static artifact に対応する28 source components、212 component notices、
41 link inputs、12 application objects と static linker を export し、pristine / modified GLib relink を検証した。
法的適合性全般の保証ではなく、公開 asset / installer の gate は P5 に残る。

**依存:** P1 の操作が安定し、少なくとも配布対象 target の P2 が成立していること。
依存削減の調査は P2 と並行してよいが、各 backend の動作を落として数だけ減らさない。

### 「一つの binary」の契約

- 目標は**OS/arch ごとに一つの配布 executable**。全 OS 共通の同一 binary ではない。
- ユーザーに Python / Node / development packages / Nix 環境を必須にしない。
  Tests / build tools が Python 等を使うこととは分離する。
- 現行の SQLite / LZ4 / JSON / TLS / HTTP・WS / key service client を棚卸しし、
  static link / builtin data / OS API の利用可否・license・更新性・artifact size を実測して選ぶ。
  「外部 library が文字どおり一個」とは未検証のまま約束しない。
- `auth-patterns.json` の default を内蔵し、別 file の存在なしでも動かす。
  `--patterns` 等の明示 override は維持する。
- Release binary に source checkout・個人 home・`/nix/store` の loader / RUNPATH /
  browser 固定 path を要求させない。Binary を移動しても default data を解決できるようにする。
- Browser 本体・OS key service・OS system libraries / frameworks は別の外部条件として宣言する。
  現行 Firefox live driver 等の補助 process は、公開 API と実 browser の検証に基づいて
  必須依存を減らせるか調べ、残る要件を明記する。
  Browser / keyring 自体を executable へ埋め込むとは言わない。
  Offline / live ごとの最小要件と、不足時の案内を分ける。
- TLS verification / CA trust / crypto / key authorization を削って依存数を減らさない。
  自作 crypto や雑な protocol parser への置換を「単一化」としない。
- macOS の system frameworks まで完全 static にできると約束しない。
  必須の OS interface と optional な backend 依存を一覧化する。

**Exit gate:** target ごとに pinned build と dependency inventory、license notices、
サイズ・startup / query 計測、loader / linked library inspection。
Source checkout や Nix store のない clean 環境へ executable を移し、
help、default data、合成 offline fixture、適用可能な live/key service smoke を確認する。

本体 license はユーザーの明示承認を受け MIT を採用した（root `LICENSE`）。
依存の再配布条件・notices / source / relink 材料は別に満たす。

## P4 — Tool / repo の branding と一貫した移行

**状態: local 実装・移行回帰と remote 改名は完了。最新 CI / 公開は未確認。** 正式名 `seshpeek`、legacy `bsess`、version0.3.0。
定義元は [release.json](../release.json)、互換方針は [MIGRATION](MIGRATION.ja.md)。
Remote は `Captain0hamu/seshpeek`。Repository ID 保持と旧 URL の301 redirect、既存 SSH での push を確認した。

**依存:** 配布できる target / artifact の構成が分かり、日常 UX が完成していること。
Installer の release URLs を固定する前に行う。

- 短く発音・入力しやすく、用途を連想できる名前を候補化し、
  CLI / package / repo 名の衝突を調べて選ぶ。今回 `seshpeek` を選定した。
  2026-12-09 の read-only 調査は GitHub repository 完全名検索0件、PyPI/npm404。
  全サービスでの一意性や商標権を保証する調査ではない。
- 正式名・repo slug・executable・help / version・completion・data / config / cache paths・
  env vars・CMake/Nix・CI・manual / README / links を一覧にして整合させる。
- 旧 `bsess` entrypoint / env vars / paths の互換 alias・移行期間を定義する。
  既存 profile・credential を移動しない。User file を rename のついでに削除しない。
- KWallet の caller identity は通常の新しいアプリ認可として扱う。
  Chrome の product / key names を一括置換したり、ブラウザや旧名の認可を無断で借用したりしない。
- Remote repo rename は account / permissions / redirect / release URLs への影響を確認し、
  実行できていない場合は local rename と区別する。認証情報を要求・記録しない。
- 過去の検証記録の tool/version/commands は当時の事実として残し、現在の導入説明と分ける。

**Exit gate:** 新名の build / help / completion / install / docs が一致し、
旧名からの移行と既存 scripts が検証できる。名前未決定を P1 の blocker にしない。

## P5 — Installer・release・公開 repo を配布向けに整える

**状態: 最新 installer 個別試験・native lifecycle 通過、全 suite 再確認・公開 gate 未完了。** 現在の開発用 build / install 手順と公開 installer / release gate は別。
公開 release asset はまだなく、作業中の installer を公開・検証済みと扱わない。
Installer43 / release24の個別試験と、native install / test-only update / rollback / uninstall / reinstall は通過。
Install / update / rollback の SIGTERM / SIGKILL journal recovery を検証した。
Verified older generations / small history は uninstall まで保持し、未検証の abandoned material は診断付きで残す。
Stable prefix lock は unlink せず、atomic root retirement と resumable receipts で uninstall を復旧可能にした。
以前の Release / ASan・UBSan 各13 suitesは成功。最新強化後の全 suite 再確認は実行中。
最新 local assets の7 checksum を検証した。Remote 改名・push 済みだが最新 CI / tag / release 公開は未確認で、P5全体は未完了。
手順・要件は [INSTALL](INSTALL.ja.md)。

**依存:** P3 の検証済み artifacts と P4 の正式名。Installer は binary の非互換を修復するものではない。

- OS / CPU / ABI / minimum OS を判定し、**公開・検証済み asset がある target だけ**選ぶ。
  未対応は対象一覧と error。macOS の universal binary は採用・実測した場合だけ提供する。
- Version / asset naming / download URL / checksum manifest を一つの release 定義へまとめる。
  HTTPS・固定 version・checksum を検証してから install。
  同じ配布元からの checksum だけで署名者の真正性まで保証したとは言わない。
- 署名 / macOS signing・notarization は利用可能な正規手順と鍵管理を確認する。
  未署名を署名済みと表示せず、Gatekeeper / TLS / OS 保護を installer が無効化しない。
- User prefix、dry-run、明示 update、rollback、owned-files-only uninstall、
  private temp、atomic replacement、symlink / 既存 file の扱いを用意する。
  sudo・shell startup 編集・browser 設定変更・network daemon 常駐を暗黙に行わない。
- Bootstrap の download / hash tool の要件と、installed CLI の runtime 要件を分ける。
  選べる download-and-inspect 手順を記載し、remote script の無確認実行だけを唯一の入口にしない。
- README は最短導入・代表3操作・対応表・失敗時の案内を先にする。
  CLI docs / completion / examples / release notes / security reporting /
  license・third-party notices を整え、古い開発指示を利用者向け説明に混ぜない。
- CI は target ごとの build / tests / artifact inspection / installer tests。
  Fake download server / synthetic fixtures で失敗・hash 不一致・unsupported arch・rollback を検査する。
- 友人端末でまず合成 smoke。Version・OS/arch・結果だけを共有し、個人の browser data は送らせない。

**Exit gate:** clean target への install → help → 合成試験 → update / rollback → uninstall を確認。
非 NixOS・macOS の各 target は実機証拠を持つ。未検証は release support から外す。
公開前に tracked files / diff / generated assets / history を確認し、秘密値の混入がないことを確認する。

## 今は採用しないもの

汎用 authenticated request、token refresh、Cookie backup/import CLI、
DOM / localStorage / sessionStorage / header 収集、tab navigate/close、
watch / diff / daemon、site-specific rule engine、大型 TUI。
過去の実サイト checker は手動検証であり、これらの本体機能の採用を意味しない。
