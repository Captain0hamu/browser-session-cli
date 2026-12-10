# 検証記録

実施日: 2026-12-09。別環境・別 browser build の互換性を保証する記録ではない。
自動 tests と fixture smoke は合成データのみ。
実サイト手動確認の節に限り、ユーザーの明示許可を得て既存 Firefox profile を読み取った。
実 Cookie/profile、account identity、応答 HTML は repo・検証ログへ保存していない。

## 公開 v0.3.0・複数 distro・native Mac・ARM cross の結果確定（2026-12-10）

先行 Linux x86_64 の P2〜P5 配布 goal は公開・network installまで確認した。
新しい [porting goal](GOAL_PORTABILITY.ja.md) は継続中。以下の成功は commit / artifact / 実行方式ごとに分け、
過去節の未完了状態・旧名・countsは当時の記録として保持する。

### Immutable v0.3.0 の公開と匿名 network install

公開先: [v0.3.0](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0)。
Release workflow `48455503390` は全 jobs成功、対象は immutable `bbb2e2f`。
`source.tar.gz` を含む9 assetsを公開し、匿名 HTTPSで取得した `SHA256SUMS` の8 entries全てを検証した。
公開 executable の approved SHA-256は `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。

実 network installer を private HOME / prefixで実行し、両aliases / help、tagのCLI14 tests、
owned uninstall、foreign sentinel保持、stable prefix lock / receiptsの保持が成功した。
Evidenceは `/tmp/opencode/seshpeek-public-installer.log`、`/tmp/opencode/seshpeek-public-private-home.log`、
`/tmp/opencode/seshpeek-release-48455503390.log`。
公開 installer は shell startup filesを変更せず、PATHは手動設定。
Main の新しい PATH flags / 自動設定をこの immutable assetへ適用・転記しない。
Unsigned same-origin checksumsは破損検出であり、署名者真正性の証明ではない。

### Native macOS arm64 / Intel の限定 gate

対象 commitは `82eca127fd739491d8df0a90eec766e84a30da4c`、workflow `48463761562`。

| Runner CPU | Native OS | Toolchain / SDK | CTest |
|---|---|---|---|
| arm64 | macOS15.8.2 | Apple Clang17 / SDK15.5 | 4/4成功、1.00秒 |
| x86_64 | macOS15.7.9 | SDK15.5 | 4/4成功、3.61秒 |

Configured4 suitesは Darwin Firefox-offline Python8 methods、completion-build5 methods、
Darwin metadata C harness、unavailable-capability C harness。
Native SDK / libc / filesystemで synthetic Firefox offline / CLI ordering と拒否境界を確認した。
実 macOS Firefox browser smoke、Chrome / Keychain、managed live、Mach-O配布 / signing / notarizationは含まない。
`e272c40` のprintf format annotationは Linux rebuild / selected tests成功だが、
Apple Clangでwarningが消えたかを確認する最新CIは未実測。この旧commitの成功で代用しない。

### Nixなし Linux distro / libc gate

いずれも x86_64 Docker userspaceの native buildとCTestであり、別kernel / desktop / 実browserの成功ではない。

| Distribution | Compiler / libc / curl | CTest14 suites | Private log directory |
|---|---|---:|---|
| Ubuntu26.04.1 | GCC15.2 / glibc2.43 / curl8.18、ws/wss=1 | 成功、204.39秒 | `/tmp/opencode/distro-ubuntu.PkXTS1/logs/` |
| Fedora43 | GCC15.3.1 / glibc2.42 / curl8.15、ws/wss=1 | 成功、146.76秒 | `/tmp/opencode/distro-fedora.TwkXH8/logs/` |
| Alpine3.23.8 | GCC15.2 / musl1.2.5 / curl8.23、ws/wss=1 | 成功、143.22秒 | `/tmp/opencode/distro-alpine.QgDfuA/logs/` |

各 snapshotは207 Python methods + separate native process harness。Installer43を含む旧snapshotであり、
mainのinstaller57 / 221 methods成功と混同しない。
3つの source manifest bytesの SHA-256は共通で
`eba2c79b9017f4a6950967f487a4f75eff0808f843a54db042dc7d25dd5a12e8`。
Image / package / curl / source recordsは各log directoryに保持する。
Fedora43は2026-12-02 EOL（containerの `SUPPORT_END` と公式discussion210034の記録）で、
この結果は歴史的検証のみ。既定の推奨対象にせず、現行 Fedora45 gateは別担当が進行中。
Ubuntu24.04も別途buildしたが、curl8.5は ws=0 / wss=0で live-protocolが失敗した。
これは現行libcurl backendの既知制限であり、browserを別製品へ置換したり未実測fallbackで成功扱いしない。

### Main の static ARM cross / QEMU と x86_64

`78a2036` 系の現在の ARM static output:
`/nix/store/0hjj70dd5d4926m8w0ibgilzbw03qx9s-seshpeek-portable-static-aarch64-unknown-linux-musl-0.3.0`。
SHA-256: `89db4bc819f0e4f7924ee8419f343333a231eed54528149cde0b0c10b6caed32`。
Actual ELFは AArch64、interpreter / dynamic sectionなし、application objects13個、installed completions6 filesを確認した。
QEMU user-mode（x86_64 host）で CLI14 / UX18 / branding3 methodsが成功した。
これは実ARM machine codeのemulated実行であり、native ARM / ARM browser / keyring成功ではない。
`release.json` の公開targetは拡張しない。

Current x86_64は dynamic / staticの両方でCLI14ずつ成功し、completions6 filesを確認した。
Current static SHA-256: `7494c200c108e3ab415f824d8907daff5103e810fa2d19195dcdd539f53ea6de`。
この新binaryを公開 v0.3.0 の `a411…` hashへ読み替えず、既存tag / assetsも上書きしない。
旧harnessのobject数12というassertionは新しい `platform_linux.c` の13個と不一致だったが、
CLI / completion成功と切り分け、最終ELF / 全13 objectsを別途確認した。
Evidence: `/tmp/opencode/portability-current-{arm-build,arm-smoke,arm-elf,x86-build,x86-tests}.log` と
`/tmp/opencode/portability-final-binary-evidence.log`。

### 最新 host の full suites と実 browser / keyring

先行節の host Release14 suites / 190.77秒、ASan・UBSan14 suites / 205.93秒を維持する。
Linux登録対象の `def test_*` をregexで数え、221 Python methods（Darwin専用8を除く）+ native process harnessを確認した。
Release / ASanの各binaryで Firefox live / persisted offline、実 Google Chrome live、
Chrome offline / isolated actual Secret Serviceの3 smokesずつ（計6）が成功した。
Firefox161.0 / geckodriver0.37.1、Google Chrome158.0.8127.88。
Evidence: `/tmp/opencode/seshpeek-porting-browser-smoke.log`。

Main新PATH機能は下記のprivate native smokeで確認済みだが、旧 approved binaryを組み合わせた独立検証である。
今後の native ARM CI、Fedora45、最新MacCI、追加targetの実browser / packagingは未完了gateとして残す。

## Porting goal・cross-safe build・main PATH 機能の追加検証（2026-12-10）

ユーザーの明示依頼で [GOAL_PORTABILITY](GOAL_PORTABILITY.ja.md) を active goal にした。
複数 Linux distro / libc / CPU と macOS の環境依存除去・実測が主目標で、README 刷新は副作業。
以下は最新 host で確認した結果と、まだ完了通知のない gate を分けた記録。過去節は上書きしない。

### Linux host の最新 full regression

| Build | Suites | 実時間 | Private evidence |
|---|---:|---:|---|
| Release `build-migration` | 14/14成功 | 190.77秒 | `/tmp/opencode/seshpeek-porting-native-ctest.log` |
| ASan/UBSan `build-migration-asan` | 14/14成功 | 205.93秒 | `/tmp/opencode/seshpeek-porting-asan-ctest.log` |

Installer57 / release24 / completion-build5 methodsを含め、installer / release の除外なし。
Linux process harness、branding、platform、CLI / UX、実 shell completion、offline / live protocol /
Chrome offline / checker guards を実行した。
これは Linux host の結果であり、新 distro / ARM / native macOS の成功を意味しない。
以前の Debian13 suites + 計6実 browser/keyring smokes は当時の snapshot として保持し、新 PATH機能の Debian実測に転用しない。

### Cross-safe completion と platform 境界

- `e6fc1e9`: completion3種類を build 時に生成し、install は両名の6 filesを `install(FILES)` で配置する。
  Install 時 / cross install 時には target executable を起動しない。
  Fresh native build と private prefix `/tmp/opencode/sp-prefix.eIuRcCmc` の aliases / 6 completion filesを確認した。
  Helper5 synthetic testsは0.067秒で成功。Version / shell / nonempty output と atomic publish / failed temporary cleanup を検査する。
- Cross configure は emulator / 同 version host generator / 明示 disable のいずれもない場合に明確な error、
  `build-porting/seshpeek` を host generator に指定すると成功した。
  Fake aarch64 system + native compiler を使った policy testであり、ARM code生成・ARM実行の証拠ではない。
- `0f492d0`: timestamp identity / fd-relative private runtime の POSIX共有部と、Linuxの stat members /
  RSS KiB / executable / Firefox registry roots を分離した。
  Browser executable 探索から NixOS固有 path を外し、標準 fallback `/usr/local/bin:/usr/bin:/bin` を維持した。
- `98d9d3f`: Linux configure で SQLite deserialize、curl WebSocket API、pidfd syscall declarations を compile/link検査。
  Package名の存在だけで feature対応とは扱わない。Runtime WebSockets / kernel API 成功の証明とは別。

### Experimental Darwin と進行中の対象別 gate

`82eca12` は明示 `BSESS_EXPERIMENTAL_DARWIN=ON` の場合だけ Firefox offline core と Darwin metadata adapter を選ぶ。
Managed live / Chrome offline / Keychain は profile / runtime / browser / network / keyring操作前に unsupported を返す。
Linux pidfdを無条件PID signalで代用しない。GIO / Linux lifecycle sources は Darwinに linkしない。
Unavailable harness の Linux C17/Werror/assert有効 build / 実行と Python syntax は成功した。
Native Darwin SDKは hostにないため、これらは macOS build / runtime proofではない。
Native arm64 / Intel workflow `48463761562` は結果待ち。8 Firefox-offline Python tests / metadata harness等の native結果は未確認。

Ubuntu26.04 / Fedora43 / Alpine3.23 の digestを記録する Docker gate は実行中で、まだ成功を記録しない。
Linux aarch64 の flake / dependency / build gate も別担当が進めており、ARM成功の通知はない。
Emulation / cross configure / native runner / browser smoke はそれぞれ別の証拠として扱う。

### Main の installer PATH と private native lifecycle

`a98886f` の main installer は PATH bootstrap を追加した。実 shell startup を含む unit testsを実施し、
上記 full suites の installer57 methodsが成功した。詳細手順と opt-out は [INSTALL](INSTALL.ja.md) を参照する。
`ba98a26` は release fixtures の HOME / XDG / ZDOTDIR を private temporary scopeに固定し、package検査は `--path none` を使う。
Inherited `SHELL` があっても main host の実 HOME / startup files を変更しない。

Private evidence `/tmp/opencode/sesh-path-smoke.YM6NpDDn/` の release24 testsは8.109秒で成功。
現行 installer と旧 approved0.3.0 static binary / materialsを組み合わせ、native install / aliases / help /
CLI14 → private TEST-ONLY static0.3.1 update → rollback / CLI14 → uninstall → reinstall → uninstall を確認した。
両 CLI countsは実行時 summaryで検証。Foreign sentinels、stable lock inodeを保持し、rc filesは終了時に元のbytesへ戻った。
Private HOME / ZDOTDIR 内で Bash を選び、実 `bash --noprofile -ic 'command -v seshpeek'` が prefix/binを解決した。
Smoke出力 `persistent_shell_path=PASS` を確認した。

この実 binary の hash は旧 approved `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。
**新 installer機能の独立検証であり、新しい porting core の static artifact成功ではない。**
TEST-ONLY0.3.1も公開版・次の正式 releaseとして扱わない。

### Immutable tag と公開の境界

v0.3.0 は旧 `bbb2e2f` の immutable tagとして push済みで、main の新 PATH機能・port変更を含めない。
Release workflow `48455503390` は結果待ちで、release / assets公開の成功はまだ確認していない。
最後に確認された branch CI の green / approved binary hashは旧 `bbb2e2f` のもので、新 portの成功へ読み替えない。
README刷新 `6146cb4` と docs同期 `db9a03c` は案内を更新したが、未完了 targetを対応済みにはしない。

## Remote 移行・uninstall retirement 強化の追加記録（2026-12-09）

以下は完了通知・実測 evidence を集約した最新状態。過去節の旧名・counts・途中状態は変更しない。
**最新 installer の個別試験と actual native lifecycle は成功。強化後の host 全13 suites再確認は実行中。**
最新 remote CI / tag / release 公開の成功はまだ確認していない。

### Remote 改名と CI の境界

- Canonical repository は `Captain0hamu/seshpeek` に改名済み。
  Repository ID `1489413273` を保持し、旧 `Captain0hamu/browser-session-cli` の301 redirect を観測した。
- HTTPS OAuth は workflow write scope が不足して push できず、既存 SSH 認可による push は成功した。
  認証情報・鍵・認証設定の変更は行っていない。Push 成功は CI / release 成功を意味しない。
- 旧 `b184e8b` の CI は native D-Bus socket の長い temporary path で失敗した。
  同 run の portable approved-hash gate は `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63` で成功。
- `e55c959` で CI の private path を短い `/tmp/sp.XXXXXXXX` に変更した。
  関連する Chrome offline28 methods は Release / ASan の両方で成功したが、最新 remote CI 成功の代替にはしない。
  `1469798` は Debian context に `.github` を含める修正。旧 commit の CI 結果をこれらの成功へ読み替えない。

### Nix package と修正後 Debian gate

通常の Nix package:
`/nix/store/m3rf338pvp600qyxn41yw8nr6036jxgi-seshpeek-0.3.0`。
両 entrypoints の `seshpeek 0.3.0`、canonical auth patterns、両名の Bash / Zsh / Fish completions の install を確認。
Packaged binary に対する branding5 methodsは0.400秒で成功した。
これは Nix package の検証であり、store 不要な static artifact の検証とは別。

修正後の native Debian gate は Release / ASan 各13 suitesと、各 build の Firefox / 実 Google Chrome /
Chrome offline-keyring の3 smokes（計6）が成功した。
Summary: `/tmp/opencode/seshpeek-final-debian-fixed.log`。
詳細 logs: `/tmp/opencode/bsess-debian.WnaSKt/logs/`。
この snapshot の成功を、後から追加した uninstall retirement 強化の全 suite 成功には転用しない。

### Stable lock と atomic uninstall retirement

`f10dec7` の installer 強化は、installer43 testsが178.1秒、release24 testsが8.4秒で成功した。
Canonical root の作成・atomic retirement・復旧・EXIT cleanup を同じ prefix lock で直列化する。
Lock inode は uninstall でも unlink せず、checksum 付きのサイズ制限した receipt から cleanup を再開する。
小さな receipt は `PREFIX/share` に意図的に残す。Unverified drafts / abandoned material は保持し、推測して削除しない。
Deterministic concurrency test で cutover 中の別 process による canonical root 再作成を阻止することを確認し、
failure / SIGTERM / SIGKILL testsも成功した。運用上の保持契約は [INSTALL](INSTALL.ja.md)。

新 assets は private `/tmp/opencode/sesh-release-final.Q0PVW4/assets/`。
`SHA256SUMS` の7 entriesが成功し、生成済み asset `install.sh` と root の script が byte一致することを確認した。
Actual native binary0.3.0は引き続き hash `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。
Upgrade は別途 build した private **TEST-ONLY static0.3.1**（store prefix `80psck13dqg7199g3zi29h5v7vif27v8`）で、
公開版・次の正式 release として扱わない。

`b665944` の actual smoke は install / aliases / help / CLI14 → update → rollback / CLI14 →
uninstall → reinstall / version aliases → uninstall を通過し、foreign sentinels を保持した。
Uninstall / reinstall / uninstall 前後で stable lock の `st_dev` / `st_ino` が不変で、
出力 `reinstall_with_stable_lock=PASS` を確認した。通常の user prefix は変更していない。

最新強化後の host 全 suite は以下へ記録中。**この追記時点では完了通知を受けておらず、成功を主張しない。**

```text
/tmp/opencode/seshpeek-retirement-native-ctest.log
/tmp/opencode/seshpeek-retirement-asan-ctest.log
```

Latest ready commit の選定・remote CI・tag / release 公開は、この再確認と別に結果を記録する。

## 最終 local gate 確定（2026-12-09）

下記の途中経過を上書きせず、最終完了の通知と実ログ確認を追記する。
**P3 / P4 / P5 local gate は通過。Remote 改名 / CI / release 公開 gate はまだ未完了。**
P5全体の完了や公開 download 成功を意味しない。

### 最終 Release / ASan・UBSan

| Build | Suites | 実時間 | Private evidence |
|---|---:|---:|---|
| Release `build-migration` | 13/13成功 | 117.75秒 | `/tmp/opencode/seshpeek-final-native-ctest.log` |
| ASan/UBSan `build-migration-asan` | 13/13成功 | 130.81秒 | `/tmp/opencode/seshpeek-final-asan-ctest.log` |

今回は installer を除外していない。Source の `def test_*` 宣言を regex count して196 Python methodsを確認:
既存123 + branding5 + installer37 + release24 + source-audit7。
Native process adapter harness 一つは別枠。実 Bash / Zsh / Fish の回帰も suite に含む。
下記の旧12 suites / installer除外の記録を最終結果として流用していない。

### 実 assets と native lifecycle

最終 assets は private `/tmp/opencode/sesh-final.goFaht/release-assets/` に生成した。
`SHA256SUMS` の7 entries全てを SHA-256で検証し、asset installer と root `install.sh` の byte一致も再確認した。

| Asset | Size |
|---|---:|
| `seshpeek-0.3.0-linux-x86_64` | 18,292,784 bytes |
| `seshpeek-0.3.0-linux-x86_64-materials.tar.gz` | 389,428,266 bytes |
| `seshpeek-0.3.0-linux-x86_64.THIRD_PARTY_NOTICES` | 1,907,102 bytes |

Binary hash は引き続き `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。
実 assets で native installer smoke を2回通過し、install / rollback 後の各14 CLI testsを実行時 summary から検証した。
両 aliases / help、foreign sentinels の保持、owned uninstall が成功した。
Upgrade は private TEST-ONLY static0.3.1であり、公開版・次の正式 release として扱わない。

### Static runtime の観測範囲

同じ final hash に対する [次節](#最終-static-runtimep5-local-lifecycle-追加検証2026-12-09) の
host105 binary methods + metadata1、source/storeなし Debian105 binary methods、各環境の実 browser / keyring3 smokes、
4,187 material checksums、Debian pristine / modified GLib relink 各14 testsの記録を維持する。
Debian の runtime-only環境には CMake/source helper を置いていないため、branding全5 methods成功とは主張しない。
Binary-facing4 methodsは成功。Build-only1 methodを含めた最初の実行の helper不在errorも保持する。

CI artifact upload は tagだけ・retention1日とする変更を追加したが、remote CIの実行・成功はまだ確認していない。
本節は local gate の確定であり、remote/publication の結果を先取りしない。

## 最終 static runtime・P5 local lifecycle 追加検証（2026-12-09）

以下は main / installer / static 検証担当から確認した最新の測定を集約したもの。
過去節の counts / names / 未完了状態は当時の記録として保持する。
**最終 Release / ASan・UBSan の全13 suites はこの追記時点で実行中。成功したとはまだ記録しない。**
Remote 改名・push・release 公開も未実施。

### 同一 final hash の host / Debian runtime

Private evidence: `/tmp/opencode/sf-j0djr0rk/REPORT.md` と同 directory の logs / JSON records。
Binary は18,292,784 bytes、SHA-256:
`a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。

- Host: binary-driven105 methods + build-metadata1 method成功、skip0。
- Debian: binary-driven105 methods成功、skip0。`/nix/store` / `/src` / application source / data なし。
  最初に full branding suite を実行した際、build-metadata の1 method は source/CMake helper 不在で error。
  Binary-facing の4 methods は成功し、明示的な binary-only 再実行でも4/4成功した。
  この source を必要とする method の error を runtime failure や無条件の全 suite 成功へ読み替えない。
- Host / Debian の両方で Firefox live / persisted offline、実 Google Chrome live、
  Chrome schema24/v11 + isolated real Secret Service、synthetic session reuse/revoke、cleanup が成功。
- 最終 supporting materials の4,187 regular files の checksum を検証。
  Debian の Nix store / source checkout なし環境で pristine / modified GLib relink 各14 methods成功。
- ELF は interpreter / dynamic NEEDED / RPATH / RUNPATH なし、GNU_STACK は非実行。
  両 runtime gate 前後の binary hash、検査中の test/release metadata hashes は不変。
- Private TMPDIR は host26文字 / Debian18文字。Browser container は non-root runner、
  container 限定 `seccomp=unconfined` / shm-size1g。Host 設定は変更していない。
  実 profile / 外部認証サイト / installer suites はこの static 検証では実行していない。

### Installer / release 個別試験

- Installer37 tests成功、116.2秒。Release24 tests成功、8.2秒。
- Install / update / rollback の SIGTERM / SIGKILL journal recovery を含む fault tests を検証。
  Lock は `flock` を使い、verified older generations と small history journals は uninstall まで保持する。
  Unverified abandoned files は診断付きで保持し、無条件の cleanup はしない。
- Branding は5 methods成功、0.389秒。Metadata の型 / name / version / env prefix /
  runtime / repository / verified target を検証し、不正値は header 書込前に拒否する。
- Bootstrap は Linux/GNU core tools / `flock` 等を使う。
  Kernel >=5.3は pidfd API 前提条件の floor であり、Linux5.3 runtime 成功を示す記録ではない。
  実測 kernel は6.18系で、新 kernel でも sandbox が API を拒否する可能性を残す。

### 実 native binary の private-prefix lifecycle

`tests/smoke_install.py` を実 assets directory `/tmp/opencode/sesh-final.goFaht/release-assets/` に対して2回実行し、
両方で install / aliases / help / update / rollback / owned uninstall / foreign files 保持が成功。
Assets の `install.sh` と repo root の生成済み script が byte一致することを確認した。
Install 後と rollback 後はそれぞれ14 native CLI synthetic testsを実行し、stderr の test count から14を検証した。

Upgrade 用は別途 build した **TEST-ONLY0.3.1**:
`/nix/store/80psck13dqg7199g3zi29h5v7vif27v8-seshpeek-portable-static-x86_64-unknown-linux-musl-0.3.1/bin/seshpeek`。
次の正式 release、公開 asset、実ユーザーの update 成功を意味しない。
Synthetic upgrade notices と private temporary prefix を使い、通常の user install は変更していない。

CLI fixtures は inherited `BSESS_*` / `SESHPEEK_*` を除去し、HOME / XDG paths を owned temporary scope に限定する。
親環境に XDG profile registry の設定があっても実 registry を読まず、private `TMPDIR` の扱いは維持した。
最新の運用手順・保持方針は [INSTALL](INSTALL.ja.md) を参照する。

## P3 material・P4 local 移行の追加検証（2026-12-09）

正式名 `seshpeek`、version0.3.0、legacy `bsess` の local unit を検証した。
既存の P1 / P2 / P3 記録の旧名・version・commands・hash はそのまま残す。
本節の runtime / relink 結果は main session が実行・確認した結果の集約であり、docs 作業で再実行したとは扱わない。

### Canonical build と回帰

- Fresh `build-migration` の canonical target と legacy `--target bsess` の build が成功。
- Release は13 suites成功、29.74秒。ただしこの実行は installer の追加 fault-test 修正前の snapshot。
- ASan/UBSan は `-E installer` で12 suites成功、44.13秒。
  Installer agent が4件の SIGKILL / rollback tests を修正中のため除外した。
  この結果を最終 installer suite や全13 suitesの最終成功とは扱わない。
- Release と ASan/UBSan の各 binary で、専用 Firefox live、実 Google Chrome live、
  Chrome offline / isolated actual keyring の3 smokesずつがすべて成功。
- Branding と既存回帰 tests で正式名 / version、旧 entrypoint、環境変数の新名優先・旧名 fallback、
  machine schema / exit categories、同一 runtime と completion の互換範囲を回帰確認した。
  KWallet は synthetic API tests と実 Secret Service smoke を区別し、実 KWallet 認可 UI 成功を主張しない。

### 最終 static artifact と material

```text
Output:  /nix/store/9dhxnan1yzvapyd9b0n5b27dwzg9qz68-seshpeek-portable-static-x86_64-unknown-linux-musl-0.3.0
Binary:  bin/seshpeek
Size:    18292784 bytes
SHA256:  a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63
```

Source の最終 core はこの artifact の material に含む source bytes と対応する。
Parent が確認した最終 material は private `/tmp/opencode/sesh-final.goFaht/materials/`。
`export.log` は28 source components / 41 linker inputs、inventory の component notice entries は212件。
別途 GPL-3.0 / LGPL-3.0 texts を含め、notice directory の実 file 数は214件。
Application objects は12個。Corresponding source / patches / derivations / build recipes と、
static GNU ld2.46を含む relink bundle を export した。

`relink.log` で pristine archive と modified GLib archive の両 relink を確認し、
それぞれ14 synthetic CLI testsが成功した。Modified wrapper の symbol も検査した。
Supporting linker は本体とは別の GPL-3.0-or-later tool とし、対応 source / patches / recipes を含める。
同梱 linker による relink は Nix / compiler を要しないが、検証 script は Python3 / cc / ar / nm / objcopy を使う。
これは P3 technical material gate の成功であり、包括的な法的適合性・別 linker / 別 OS の成功を保証しない。

### 未完了の公開 gate

P4 local 移行回帰は通過したが、remote はまだ `Captain0hamu/browser-session-cli`。
`Captain0hamu/seshpeek` への remote 改名・push・release 公開を本節の成功に含めない。
P5 installer transaction の SIGKILL / rollback tests と最終全 suite は進行中。
公開 asset / checksum / installer の取得経路もまだ公開済みとはしない。

## P2 OS 境界・native target 追加検証（2026-12-09）

追加依頼の [継続 goal](GOAL_REMAINING.ja.md) による検証。P1 の既存差分は維持した。
今回観測した host は Linux 6.18.60 / x86_64 / NixOS 26.11。
以下の過去の環境・kernel 記録を今回の観測として流用していない。
Toolchain / libraries は同じ pinned flake から GCC 16.2.0、CMake 4.5.0、Ninja 1.13.2、
SQLite 3.54.0、LZ4 1.10.0、Jansson 2.15.1、curl 8.23.0、OpenSSL 3.5.9、GIO 2.90.1。

### P2a: Linux adapter と temporary path

`src/process_linux.c` と `include/bsess_process.h` へ process identity / pidfd signal /
direct-child cleanup / subreaper / getrandom / pipe2 / binary 探索を移した。
`src/platform_posix.c` と `include/bsess_platform.h` へ stat timestamps / identity、RSS KiB、
self executable / Firefox registry roots、runtime の create / read-only policy を分離した。
現在は Linux のみを実装し、他 OS は configure 時に unsupported とする。

`XDG_RUNTIME_DIR` → `TMPDIR` → `/tmp` の明示された選択に統一した。
本体・completion・tests・manual checker から開発用 temporary directory の必須条件を取り除いた。
Completion は同じ policy の read-only mode を使い、不在でも directory を作らない。
Configured path の不正、unsafe permissions、symlink（末尾 slash 付きも含む）は黙って fallback しない。
既存 file generation の hash 入力・namespace / DB+WAL / source / unknown 契約は変更していない。

再現:

```bash
nix develop -c cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
nix develop -c cmake --build build-native -j4
nix develop -c ctest --test-dir build-native --output-on-failure
nix develop -c cmake -S . -B build-asan -G Ninja -DBSESS_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
nix develop -c cmake --build build-asan -j4
nix develop -c ctest --test-dir build-asan --output-on-failure
```

Release 21.61秒、ASan/UBSan 34.91秒:

```text
100% tests passed out of 9
```

Python test methods は122（P1 の115 + runtime6 + manual temp policy1）。
別に native process adapter harness 一つを実行した。

```text
process adapter: pipes/random/identity/pidfd/zombies/subreaper cleanup PASS
```

Native harness は mismatched start-time への SIGKILL を拒否し、正しい own child を pidfd で停止、
zombie を dead と判定、group を離れた adopted descendant を subreaper が回収することを検査した。
新規 runtime tests は TMPDIR、XDG 優先、0700 child、owned / sticky shared base、不正設定・
symlink・unsafe permissions の拒否、completion の非作成を合成 metadata だけで検査した。
Manual checker は引き続き opt-in で、実サイト・既存 user profile を今回実行していない。

同じ三つの実 browser smoke を Release / ASan・UBSan の両 binary で再実行した:

```bash
nix develop .#browsers -c python3 tests/smoke_live.py build-native/bsess --browser firefox
nix develop .#browsers -c python3 tests/smoke_live.py build-native/bsess --browser chrome
nix develop .#browsers -c python3 tests/smoke_chrome_offline.py build-native/bsess
# build-native を build-asan に置き換え、同じ3 commands を実行。
```

Firefox 161.0 / geckodriver 0.37.1、実 Google Chrome 158.0.8127.88。
Live scope/value/source parity、browser inference、Cookie lifetime / HttpOnly、persisted Firefox、
Chrome schema24/v11 + isolated actual Secret Service、fixture session reuse / revoke、
owned stop / temporary cleanup がすべて PASS。

P3 前の現状確認として `readelf -l -d build-native/bsess` を実行した。
Interpreter / RUNPATH はまだ Nix store を参照し、SQLite / LZ4 / Jansson / curl / OpenSSL /
GIO / GObject / GLib / libc の shared NEEDED がある。
P2a の成功を自己完結配布 executable 完成とは扱わない。

### P2b: Linux/Debian x86_64

P2 snapshot を pinned Debian linux/amd64 の native dependencies で build した。
実 browser は non-root、container-local `seccomp=unconfined` / shm-size1g を使用。
Default Docker seccomp 下で user namespace 操作が EPERM、緩和後は成功したことを先に確認した。
これは disposable container のみの設定で、host sandbox / NixOS は変更せず `--no-sandbox` も使っていない。
Base image は `debian@sha256:8aa5a7bf5a1955bddbe7d74fcdd0b91ab30e74362a8b73af672b0481b35b44a0`。
Image digest は base filesystem の pin であり、apt repository の全 package pin ではない。

再現 helper は browser download の SHA-256 を検証し、source を read-only mount、
container 内に copy して Release / ASan・UBSan を build する。

```bash
sh tools/test-debian.sh
```

Observed: GCC14.2.0-19、CMake3.31.6-2、glibc2.41-12+deb13u6、curl8.14.1-2+deb13u7（ws/wss probe成功）、
Firefox153.8.0esr、geckodriver0.37.1、実 GoogleChrome158.0.8127.88 / CDP1.3、
gnome-keyring48.0-1、D-Bus1.16.6-0+deb13u1。
Release24.40秒 / ASan32.62秒で9 suites成功、122 Python methods + native harness、skip0。
両 build で Firefox / Chrome live、Firefox persisted offline、Chrome v11/schema24 + 実 keyring、
fixture session restore/revoke、source不変、cleanup がすべて PASS。
Debian ELF interpreter は `/lib64/ld-linux-x86-64.so.2`、Nix paths / RPATH / unresolved libraries はなかった。
Dynamic Debian artifact の成功であり、別 kernel / CPU / standalone 配布の成功ではない。
Helper 実行中の編集と umask 下の helper read permissions による runner failures は修正し、最終 exit0を確認した。
記録: private `/tmp/opencode/bsess-debian.nT4XoH/logs/` の source hashes、package versions、全 test / smoke / ELF logs。

## P3 static candidate 追加検証（2026-12-09）

技術 candidate を build・検証したが、本体 license / 全 static notices / LGPL source・relink 材料が
未確定のため、配布 gate は未完了。新規 LICENSE や remote release は作成していない。

```bash
sh tools/build-portable.sh
```

Pinned flake の musl/static target、native C17 core と既存 library/API を維持した。
Default rules は CMake が `data/auth-patterns.json` から byte array を生成して内蔵。
移設した executable の隣に不正 rules file を置いても default は成功し、
明示 `--patterns` / `BSESS_PATTERNS` override は動作、不正・不在 override は拒否する新規 test を追加した。
この source の通常 Release / ASan・UBSan も9 suites成功（22.08秒 / 36.84秒、123 Python methods + native harness）。

```text
Size:    18216840 bytes
SHA256:  db9018a9830bc8a731ac2e7164516319ef972eafea08e4721f9323fb0d6366dc
ELF:     EXEC; no PT_INTERP, dynamic section, DT_NEEDED, RPATH or RUNPATH
Stack:   GNU_STACK RW, non-executable
Rebuild: identical bytes after clean-source and Git-visible staging builds
```

Host static candidate: binary-driven101 methods + synthetic checker guards11 =112成功、skip0。
`test_offline_extra.py` は別 native driver を compile するため、static candidate の method 数へは算入しない。
Python のみを加えた fresh Debian base で single binary + synthetic CLI harness の14 methods成功。
Browser用 Debian image では binary と synthetic tests だけを read-only mount、
`/nix/store` / `/src` がないことを前後で確認した。
Host / Debian の両方で Firefox、実 Chrome live、Chrome offline/keyring の各3 smokesが成功。
Browser / driver / keyring は external runtime のまま。既存 profile・実サイトは使っていない。
Dependency-origin store文字列は binary に残るが、上記の実行経路では storeなしで成功した。

初回 host Chrome launch の失敗も記録した。追加の controlled 8 trials では dynamic/static とも
219文字TMPDIRで失敗、40文字TMPDIRでは成功し、約240文字runtime path自体は成功した。
短い private TMPDIR で live/offline smoke を再実行して通過。Static固有の regression とは判定しない。
Chrome内部の failure mechanism / 最大許容長は未特定で、[配布資料](DISTRIBUTION.ja.md) に制約を記録した。

同 host、10,000 synthetic DB rows / 1,000一致、20 fresh processes:

| metric | static candidate |
|---|---:|
| Query warm median / p95 | 13.20 / 14.07 ms |
| Data-cache eviction要求 median / p95 | 14.72 / 15.85 ms |
| Warm CPU median | 11.10 ms |
| Warm peak RSS最大 | 27,384 KiB |
| `--help` startup、50回 median / p95 | 1.946 / 2.311 ms |

Eviction は advisory。別時点の dynamic baseline との差を speedup として主張しない。
再現 query: `python3 tests/benchmark.py CANDIDATE/bin/bsess --rows 10000 --rounds 20`。
Private evidence: `/tmp/opencode/bsess-static-runtime-hw7ofz17/REPORT.md` と各 synthetic logs。
最終通常 build の再回帰も Release21.78秒 / ASan34.67秒で9 suites成功。
全 local Markdown links74件の file/anchor 欠落0、C/header formatting、shell syntax、diff whitespace も通過した。

## P1 UX 追加検証（2026-12-09）

今回の source から再 build・再実行した記録。下記以外の過去の成功を今回の結果には転用していない。
開始時の `git status --short` は空。Installed `$HOME/.local/bin/firefox-local` の source、
`--help` / `session --help` だけを読み取り参照し、installation は変更していない。
通常の user profile / 実サイト / 明示手動 checker は今回実行していない。

### Build と synthetic regression

```bash
nix develop -c cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
nix develop -c cmake --build build-native -j4
nix develop -c ctest --test-dir build-native --output-on-failure
nix develop -c cmake -S . -B build-asan -G Ninja -DBSESS_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
nix develop -c cmake --build build-asan -j4
nix develop -c ctest --test-dir build-asan --output-on-failure
```

両 build が成功し、空一覧 cache の修正後も Release 21.37秒、ASan/UBSan 33.59秒で以下を観測した。

```text
100% tests passed out of 7
```

| suite | test methods |
|---|---:|
| CLI integration | 13 |
| UX（新規） | 18 |
| Bash/Zsh/Fish completion | 16 |
| Firefox offline extra | 11 |
| Live protocol / lifecycle（UX 3件追加） | 19 |
| Chrome offline / isolated key storage | 28 |
| Manual checker synthetic guards | 10 |
| 合計 | 115 |

UX tests は以下を実行した。Subtests は method 数へ別加算していない。

- `session` / `cookies` preset と旧 `extract` の envelope keys、scope と全 record の一致。
  新 preset と旧 flags の混在・target 不足・重複 URL・format 競合・未知 backend を値なしで拒否。
  Options の command 前後、positional URL / `--url`、`--json` を検査。
- Firefox 一意候補・一意 default、default 複数・default なしの複数候補、明示 profile 選択。
  Backend の旧 `bs_ff_profile` 契約は維持し、新入口だけ default resolver を使う。
- 正式 ID と短 ref、300秒期限・未来 timestamp・cache 不在・profile/context/snapshot mismatch、
  cache の0600/0700、symlink / unsafe permissions 拒否、cache に URL/title/path/値がないこと。
  空の context/profile 一覧でも cache を置換し、前の一覧の ref を拒否する回帰を追加。
- Exact Cookie name、同名の異なる path の保持、0件、unknown lifetime / expiry、未取得との区別。
- 実 PTY（32 columns）/ pipe、Unicode、長い URL、空 title、ESC / OSC / C1 / 改行の escape。
  TTY auto / 非空・空 `NO_COLOR` / `TERM=dumb` / explicit always・never。
  JSON / NDJSON / URL 一行出力 / 0600 output file は always でも ANSI-free。
- Picker の成功・profile→tab・非 TTY・q・空入力・EOF・無効番号、選択中の snapshot 変更を拒否。
  FIFO の Cookie DB によって、help / metadata / cancel が DB を開かないことを検査。
  Fake browser 起動 marker は全 UX tests で作成されなかった。
- Managed protocol fixture の tabs/urls は metadata method のみ、help/completion は接続なし。
  Session/cookies は従来の scoped Cookie protocol を使い、unknown 値を保持。

実 shell 確認（`nix develop` 内、skip なし）:

```text
GNU bash, version 5.3.20
zsh 5.9.2
fish, version 4.9.3
Ran 16 tests in 14.687s
OK
```

`tests/test_completion.py` は registry 候補のほか Bash readline / Zsh ZLE の実 TAB 挿入、
Fish の実 completion、新 commands / `--json` / `--pick` / `--name` / `--color` を検査した。
旧 tests の default format / timeout を helper が二重挿入していた箇所は、
override 指定時に default を付加しない形へ修正。相反する重複を黙って上書きする動作は採用しない。

### 専用 browser / keyring smoke

```bash
nix develop .#browsers -c python3 tests/smoke_live.py build-native/bsess --browser firefox
nix develop .#browsers -c python3 tests/smoke_live.py build-native/bsess --browser chrome
nix develop .#browsers -c python3 tests/smoke_chrome_offline.py build-native/bsess
nix develop .#browsers -c python3 tests/smoke_live.py build-asan/bsess --browser firefox
nix develop .#browsers -c python3 tests/smoke_live.py build-asan/bsess --browser chrome
nix develop .#browsers -c python3 tests/smoke_chrome_offline.py build-asan/bsess
```

Firefox 161.0 / geckodriver 0.37.1、実 Google Chrome 158.0.8127.88 / CDP 1.3。
Release と ASan/UBSan の両方で以下を観測した。

```text
Firefox live + persisted offline parity     PASS
Google Chrome live parity                  PASS
P1/legacy scope-values-source equality     PASS
Manifest browser inference / urls / name   PASS
Owned stop + temporary cleanup             PASS
Chrome offline schema24 / v11              PASS
Secret Service / authorized read           PASS
P1_legacy_scope_values_source              PASS
Fixture session reuse / revoke / cleanup   PASS
```

Chrome は protocol Cookie 列挙順が呼出し間で変わるため、smoke 比較を record 全 field の一致を
保った順序非依存比較に修正した（URL 一覧の順序保持 tests は別に維持）。
初回の順序依存 assertion は失敗し、修正後に再実行して通過した。
Fixture の persistent expiry も固定し、favicon 再取得で Max-Age 起点が変わらないようにした。
Cookie の値や失敗時の record はログに出していない。
Chrome offline は独立 D-Bus / HOME / keyring / temporary browser と loopback site の合成 session。
既存の fixture 再利用・未認証対照・revoke 後拒否・元 source 不変の checks も両 build で通過した。
これを本体の server validation 成功へ変更していない。

### P1 完了と残る境界

新しい最短入口は `bsess tabs` → `bsess urls` / `bsess session --tab REF` /
`bsess cookies --tab REF --name sessionid`。今回の target は Linux/NixOS x86_64 のみ。
P2 の別 OS/arch、P3 の自己完結 binary、P4 の改名、P5 の installer / release は未実装・未検証。
実 KWallet daemon の認可、外部サイト、別 browser build の互換性は今回の検証に含めない。
P1 の受入 gate で停止し、後続段階は [ROADMAP](ROADMAP.ja.md) の別 goal とする。
変更文書の local Markdown links は60件を検査し、参照 file / anchor の欠落は0件。
変更した C source / header の `clang-format --dry-run --Werror` と `git diff --check` も通過した。

## Baseline 環境（P1 と同じ pinned flake）

- Linux 6.18.65 / x86_64 / NixOS。
- Nixpkgs: `e713fda5ec9fad59317d86214b1ee646a11896ea` (`flake.lock`)。
- GCC 16.2.0、CMake 4.5.0、Ninja 1.13.2。
- SQLite 3.54.0、liblz4 1.10.0、Jansson 2.15.1。
- libcurl 8.23.0、OpenSSL 3.5.9。
- GIO/GLib 2.90.1。追加の normal session-bus API client に使用。
- gnome-keyring-daemon 50.0（実 Chrome offline smoke の隔離 service）。
- libcurl は Nixpkgs の `websocketSupport = true` override を使用。
  標準 build には ws/wss protocol がなかったことを確認した。
- Firefox 161.0、geckodriver 0.37.1。
- Google Chrome 158.0.8127.88、CDP protocol 1.3。

## Build / tests

```bash
nix develop
cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-native -j4
ctest --test-dir build-native -V
cmake -S . -B build-asan -G Ninja -DBSESS_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j4
ctest --test-dir build-asan -V
```

Release と ASan/UBSan の両方で以下が成功。

| suite | test methods |
|---|---:|
| CLI integration | 13 |
| Bash/Zsh/Fish completion | 16 |
| Firefox offline extra | 11 |
| Live protocol / lifecycle | 16 |
| Chrome offline / isolated key storage | 28 |
| Manual checker consent / scope / redaction guards（合成・mock のみ） | 10 |
| 合計 | 94 |

観測した CTest 結果:

```text
100% tests passed, 0 tests failed out of 6
```

実サイト checker の合成 guard tests 追加後、Release 20.00 s、ASan/UBSan 29.62 s を観測した。
Subtests は上記 method 数に別加算していない。

主な coverage:

- 候補抽出と全 Cookie、scope 欠落、相反する flags、短縮形、JSON/NDJSON。
- Cookie domain/path/Secure/expiry/container、同名 Cookie と chunk gap。
- Stale tab generation、history index、壊れた LZ4/JSON、未知 schema。
- Exclusive WAL、hot journal、private copy、元 DB の保持、signal cleanup。
- 安全な新規出力、redaction、symlink、Cookie を読まない metadata completion。
- Bash/Zsh の実際の TAB 挿入、Fish completion、
  quoting/Unicode/`--flag=value`/`--`/コロンを含む tab ID。
- Partial HTTP/WS、48 KiB 以上の payload、fragmented text、
  ping/events、timeout/SIGINT、異常な protocol result。
- 不正な WebSocket Accept の拒否。Client nonce を管理し、
  RFC6455 の SHA-1/Base64 と Upgrade/Connection/status を検証する。
- Browser/profile/manifest/process identity の不一致を拒否。
- 起動結果の出力に失敗した場合の停止・cleanup。
- Chrome offline の schema probe で元 profile に SHM を作らないこと。
- 独立 D-Bus 上の合成 Secret Service / KWallet6 API、通常の caller identity、
  locked/denied/missing/ambiguous、総期限、異常 reply、鍵の後始末。
- `v11` の復号、host digest、padding、切断、未知 prefix、平文混在の拒否を個別確認。
  不正 framing / 未対応 cipher / scope 内0件では鍵を読まない。
- Schema 10 の現行列による合成入力、23 の digest なし、24 の digest あり、
  v9 旧 boolean 列名の拒否、異常・重複 `meta.version`。
  Schema 10..23 のすべての旧 browser を実機検証したものではない。
- 小さい view DB からの巨大結果の拒否、再帰 query の期限・SIGINT と private copy cleanup。

## 実 browser smoke

```bash
nix develop .#browsers
python3 tests/smoke_live.py build-native/bsess --browser firefox
python3 tests/smoke_live.py build-native/bsess --browser chrome
```

両方で以下を観測:

```text
managed launch                 PASS
live tab / browser version     PASS
session-only + HttpOnly Cookie PASS
persistent Cookie              PASS
fetch / all distinction        PASS
redaction / doctor             PASS
owned stop + temporary cleanup PASS
```

Loopback HTTP fixture が発行した synthetic Cookie だけを使用。
通常の user profile や外部サイトのログイン状態は使用していない。

Firefox 161.0 の実 managed profile に保存された persistent Cookie を、
offline backend からも取得できた。観測値:

```text
moz_cookies schema_version = 17
access_path = private-copy
copied_bytes = 163920
database_bytes = 98304
recorded profile version = 161.0_20261118180411/20261118180411
```

Firefox の live 取得は BiDi の domain/path exact filters を先に送信し、
partition 全体の秘密値を取得してから絞る方式にはしていない。
深い URL の exact filter 組み合わせは最大256で制限し、
超過時に scope を広げる fallback はしない。

Offline tabs の LZ4/JSON/history/generation は synthetic fixtures で検証。
Live tab の取得は実 Firefox/Chrome で検証。
外部サイトの認証成立や操作成功を検証したという意味ではない。

## Chrome offline / normal OS key storage

```bash
nix develop .#browsers -c python3 tests/smoke_chrome_offline.py build-native/bsess
```

実 Google Chrome 158.0.8127.88 と実 gnome-keyring を、独立 D-Bus・HOME・XDG・
専用 profile で実行。ブラウザが通常の Secret Service 経路で保存した合成 Cookie を使用し、
schema 24 / `v11` の offline 復号と値の一致を観測した。
`source.key_store.authorization_verified=true` を確認。
Doctor の metadata probe について、`dbus-monitor --profile` の header-only 観測で
secret read が発生しないことを確認した。秘密値・鍵・暗号文はログに出力しない。
Browser / keyring の停止と temporary directory cleanup も確認した。
同じ smoke を Release と ASan/UBSan の両 binary で実行し、以下の session 再利用検証を含め成功した。

Source 照合と API・形式・再現方法は [Chrome offline](CHROME_OFFLINE.ja.md) に記録。
KWallet5/6 は API 実装を持つが、実 KWallet daemon の認可 UI・鍵取得は未検証。
合成 API の成功を実 desktop の認可成功とは扱わない。

### 追加依頼: 抽出 Cookie／session ID の再利用

同じ smoke に server-side session registry を持つ local fixture を追加し、
runtime に生成した session ID を `auth_token` Cookie に保存した。
Cookie 名の分類ではなく、fixture server の受理と state counter を確認した。

| 検査 | 観測 |
|---|---|
| 別の空 profile の identity / POST | 401 / counter 0 |
| Offline 抽出 Cookie の test-only CDP import | 属性・値の一致 |
| 元 browser 停止・元 temporary profile 削除後の再訪 | identity 200 / synthetic account |
| 復元先から認証必須 POST | 200 / counter 1 |
| Logout で server session 失効後の同 Cookie replay | identity・POST とも401 / counter 1のまま |
| 元の Cookie records / 両 instance manifest / native validation metadata | 変更なし |
| 復元先 browser・keyring・一時領域 cleanup | PASS |

別 process・別 profile・別 debugging connection を使用し、元 profile のコピーは行わない。
復元前の未認証と失効後の拒否も必須とし、Cookie があるだけでログイン済みとは判定しない。
この成功は fixture に限定した観測。本体の `validation=not-tested; candidates only` と
live capability `server_validation=false` は変更しない。
任意の外部サイト、MFA・端末 binding、CSRF 要件の成立を保証するものではない。

## 明示許可による実サイト手動確認

ユーザーから「この local の Firefox の既存 tab の session を使用してよい」と
明示許可を受け、GitHub の認証必須ページ `/settings/profile` を対象に選択した。
既存 Firefox から native `bsess` の URL-scoped offline backend で Cookie を読み、
値をメモリ内だけで再利用して、同一 HTTPS origin への読み取り GET を比較した。
Redirect は自動追従せず、他 origin へ Cookie header を送らない。

| 検査 | 観測 |
|---|---|
| Cookie なし | HTTP 302、login への redirect、server identity なし |
| 抽出 Cookie の再利用 | HTTP 200、login redirect なし、応答内の server identity あり |

単なる公開ページの200や Cookie 名の一致ではなく、
未認証の対照と認証必須ページの server response を比較した。
Account identity の実値、Cookie/token、profile path、HTML は出力・保存しない。
既存 tab の navigation、既存 profile への書込み、logout・session 失効、
投稿・購入・設定変更は行っていない。
この結果は当該サイト・当該時点の読み取り操作に限る。
元 session の失効試験や、任意の実サイトの POST / CSRF 成功の証拠ではない。
Native CLI のすべての抽出結果を server 検証済みへ変更するものでもない。

同じ実サイトで、別の空の managed Firefox への Cookie import によるログイン復元も確認した。
テスト用 checker のみが通常の WebDriver API を使用し、本体に Cookie 注入機能は追加していない。

```bash
nix develop -c bash -c '
  export BSESS_GECKODRIVER_BINARY="$(command -v geckodriver)"
  python3 tests/check_real_firefox.py build-native/bsess \
    --allow-real-profile --temporary-session-lifetime --context 0
'
```

この checker は既存 profile を読むため、CI / CTest からは実行しない。
`--help` と明示許可なしの呼出しは profile・browser・network にアクセスしない。
Source の GitHub tab が通常 container にあることを確認し、他 container・partition を混ぜない。
Cookie・account identity・応答 HTML・profile path は出力しない。

| 別 Firefox での実サイト検査 | 観測 |
|---|---|
| Firefox / geckodriver | 161.0 / 0.37.1 |
| 空 profile の認証必須 GET | login へ redirect 後200、server identity なし＝未認証 |
| Cookie import 後の同 GET | `/settings/profile` で200、server identity あり＝認証成立 |
| 元 profile を launch したか | いいえ |
| 専用 browser の停止・一時 profile / directory 削除 | PASS |

**制限:** Source の schema 17 には `isSession` 列がなく、lifetime は unknown。
明示した `--temporary-session-lifetime` により、復元先の disposable profile でのみ
unknown 項目の expiry を省略し session Cookie として再利用した。
元 Cookie が session-only / persistent のどちらかは推測せず、
完全な lifetime / TTL の復元は成功条件に含めていない。
既知の domain・path・host-only・Secure・HttpOnly・SameSite・非 partitioned context は検査する。
元 session の logout / revoke は行わず、実サイトの認証必須読み取り GET だけを確認した。

## Nix package / install

```bash
nix build
./result/bin/bsess --version
find -L result/share -maxdepth 4 -type f
nix develop -c python3 tests/test_chrome_offline.py result/bin/bsess
nix develop .#browsers -c python3 tests/smoke_chrome_offline.py result/bin/bsess
```

`bsess 0.2.0` と、rule DB および Bash/Zsh/Fish completion の配置を確認。
Package は Firefox/geckodriver の既定 binary path を wrapper で与える。
Chrome package は `.#chrome-session` または `.#browsers` を選んだ場合に利用する。
System configuration や permanent user package profile は変更しない。

## 性能

### 0.2.0 の再測定

2026-12-09、同じ local host の Release binary、合成 Firefox DB 10,000 rows、
URL 一致1,000 rows、20回の fresh-process 実行で再測定した。

| metric | native 0.2.0 |
|---|---:|
| Warm median | 20.74 ms |
| Warm p95 | 24.20 ms |
| Data-cache eviction を要求した median | 19.71 ms |
| CPU median | 18.25 ms |
| Warm peak RSS 最大 | 27,328 KiB |

通常 read の fixture に限る。Chrome key storage、private-copy、別端末の速度ではない。
今回は Python reference との同時比較を実施していない。
以下の baseline との差を GIO だけに帰属させたり、cold の方が速いと一般化したりしない。
並行作業中の同 host 上の測定であり、負荷や cache の影響も含む。

### 0.1.0 baseline

以下は GIO 依存追加前の計測記録で、0.2.0 の speedup を表すものではない。

```bash
python3 tests/benchmark.py build-native/bsess --rows 10000 --rounds 20
```

別途、既存のローカル Python reference がある環境では:

```bash
python3 tests/benchmark.py build-native/bsess --rows 10000 --rounds 20 \
  --python-reference "$HOME/.local/bin/firefox-local"
```

DB 10,000 rows、対象 URL に一致する1,000 rows、20回の fresh-process 実行。
Reference はこの repo に同梱していないため、比較の再現には同じ reference が必要。

| metric | native C | local Python reference |
|---|---:|---:|
| Warm median | 16.76 ms | 78.44 ms |
| Warm p95 | 20.41 ms | 83.83 ms |
| Data-cache eviction を要求した median | 18.79 ms | 78.96 ms |
| CPU median | 14.29 ms | 76.30 ms |
| Warm peak RSS 最大 | 27,224 KiB | 32,668 KiB |

この条件で reference/native の median 比は約4.68。
同じ source records だが出力 envelope は異なり、
reference は常にコピー、native は可能なら direct read。
**この比を C 言語だけの効果や任意の実サイトの性能として主張しない。**

計測で不要な分類と二重の URL parse を特定し、
`-ac` で session 分類を省略、scope URL を一度だけ parse、
重複名検出を hash lookup に変更した。
改善前の同じ fixture の native median は36.00 msだった。

Cold-data 計測は `fsync` 後に `POSIX_FADV_DONTNEED` を要求したもの。
Kernel への advisory であり、machine cold boot や全 library cache の消去ではない。
`wait4` の CPU/RSS/IO counters と stage timing を別々に出力する。
IO counters は stdout の synthetic 出力も含み、物理 device byte 数とは区別する。
Firefox copy の bytes は native source metadata に別途記録する。

## 未対応・未検証

- Chrome offline は plaintext field / `v11`、schema 10..24 に限定。
  Portal / `v10` / basic / 空鍵 fallback、locked store の自動 unlock はない。
  Doctor の schema probe は WAL/rollback 状態では defer するが、
  抽出は private DB+WAL snapshot を使用する。
- Managed instance 以外への live attach、persistent managed profile、
  authenticated request、token refresh、DOM/storage/header 取得、
  tab の navigate/close、Cookie 注入は提供していない。
- SameSite/partition の一般的な request eligibility、任意の server session validity、
  外部サイト固有の必須 credential の一般的な組み合わせは未検証。
  上記の実サイト手動確認は GitHub の読み取り GET の限定的な成功記録である。
- Debugging の loopback TCP は user 単位の認証境界ではない。
  Shared host では別途 network/process isolation が必要。
- Stable stat と quick_check は atomic/latest snapshot の証明ではない。
- SIGKILL、kernel crash、filesystem error 等の後始末は完全には保証しない。
- CI workflow は同梱したが、ローカル成功を GitHub Actions 成功と同一視しない。
