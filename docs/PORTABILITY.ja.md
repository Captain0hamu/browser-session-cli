# 移植性と配布試験

更新: 2026-12-10。ユーザーの明示依頼による [porting goal](GOAL_PORTABILITY.ja.md) が現在の active goal。
複数 Linux distro / libc / CPU と macOS の実装・実測が主目標。先行 [配布 goal](GOAL_REMAINING.ja.md) と既存 v0.3.0 tag は別に維持する。
実測は [VALIDATION](VALIDATION.ja.md)、段階の gate は [ROADMAP](ROADMAP.ja.md) を参照する。
Native C17 は OS 非依存の保証ではなく、対象ごとの adapter と runtime 検証が必要。

## Target matrix

| Target | 状態 |
|---|---|
| Linux/NixOS x86_64 | Main の native Release / ASan・UBSan 各14 suitesと各3実 browser/keyring smokes成功 |
| Linux/Debian x86_64 | 先行 snapshot の native Release / ASan・UBSan 各13 suitesと計6実 browser / keyring smokes成功。新 PATH機能の Debian実測とはしない |
| Ubuntu26.04.1 / Alpine3.23.8 x86_64 | Nixなし Docker native build / 各14 suites成功。Browser smokeはこのgateに含まない |
| Fedora43 x86_64 | Nixなし Docker / 14 suites成功の歴史的記録。EOLのため既定の推奨対象にしない |
| Fedora45 x86_64 | 現行 image / testsを整備・実行中。まだ成功を主張しない |
| Ubuntu24.04 x86_64 | Buildしたが curl8.5の ws/wss不在で live-protocol失敗。現行backendの既知制限 |
| Linux aarch64 | Actual AArch64 static cross buildとQEMU CLI14 / UX18 / branding3成功。Native ARM / 実browserは未確認 |
| macOS arm64 / x86_64 | `82eca12` の native CI各4 suites成功。Experimental Firefox offlineのみ。Managed live / Chrome offline / Keychainは未実装 |
| Windows | ROADMAP のこの系列では対象外 |

既存 v0.3.0 の配布 target は Linux x86_64 のまま。新 target はこの goal の対象別 gate を通すまで追加しない。
Linux の container 実行は別 distribution の native libraries を検証するもので、別 kernel / 実 desktop /
別 CPU の成功ではない。Emulation や cross compile を実機 browser 成功へ読み替えない。
Darwin は CMake の `BSESS_EXPERIMENTAL_DARWIN=ON` を明示した場合だけ configure できる。
Linux API / 鍵による fallback や unsafe な numeric-PID signal で未実装 capability を代用しない。
実装範囲は [DARWIN_EXPERIMENTAL](DARWIN_EXPERIMENTAL.ja.md)。HostのSDK不在と、GitHub native runnersでの成功を区別する。
Mac CI成功は実 browser smoke / full parity / 配布や署名の成功ではない。

Installer の kernel >=5.3判定は pidfd API の前提条件であり、minimum kernel の runtime 実測ではない。
今回観測した kernel は6.18系。Seccomp / sandbox による拒否は kernel version だけでは判定できない。
Bootstrap は Linux/GNU core tools / `flock` 等を必要とし、native CLI の runtime 要件とは分ける。
導入・保持・中断復旧の手順は [INSTALL](INSTALL.ja.md)。

## OS 境界と build-host 操作

| File | 役割 |
|---|---|
| `include/bsess_process.h` | Process identity、verified signal、subreaping、randomness、pipe、起動 binary 探索の契約 |
| `src/process_linux.c` | `/proc` start-time / group / zombie、pidfd、direct-child 再検証、subreaper、getrandom、pipe2、Linux binary 名 |
| `include/bsess_platform.h` | File timestamps / identity、RSS units、self executable / Firefox registry roots、runtime directory API |
| `src/platform_posix.c` | 共有 POSIX identity / timestamp comparison と fd-relative private runtime 管理 |
| `src/platform_linux.c` | Linux timestamps / RSS KiB / `/proc/self/exe` / Firefox registry roots |
| `src/platform_darwin_metadata.c` | Darwin timestamps / RSS bytes→KiB / dyld executable path / Firefox roots。`82eca12` の両arch native harness成功 |
| `src/live.c` | Browser protocol と owned supervisor orchestration。Linux 固有の process 操作は上記 API を呼ぶ |
| `src/key_store.c` | 現行 Linux GIO / D-Bus key service adapter。Keychain 実装ではない |
| `src/*_unavailable.c` | Experimental Darwin の live / Chrome / key storage を明示拒否する adapters |

Shell completion は build 時に3種類を生成し、install は両 entrypoint 名の6 filesをコピーするだけで target executable を起動しない。
Cross build は emulator、同 version の host generator、または明示的な completion disable が必要。
Native private prefix の6 completion files / aliases と helper5 tests、configure policy の拒否 / host-generator許可を確認した。
Fake aarch64 configure は native compiler を使う policy testであり、ARM code生成・ARM runtimeの証拠ではない。
Linux の configure は SQLite deserialize / curl WebSocket / pidfd declarations の compile/link を検査するが、runtime機能の証明ではない。
Browser fallback path の NixOS固有 `/run/current-system/sw/bin` を除去した。詳細は [BUILDING](BUILDING.ja.md)。

PID の数値だけでは停止しない。Handle を取得 → start-time / group を再検証 → その pidfd へ signal
の順を維持する。子孫回収は subreaper 専用 process の direct children だけを扱う。
読めない・zombie・identity 不一致・pidfd 不可は停止を拒否し、無条件 `kill(PID)` へ fallback しない。
Supervisor 自身の owned group 終了や、未回収の direct child への signal は既存 ownership 条件のまま。

Snapshot の比較は device / inode / size / mtime / ctime の秒と nanoseconds を維持する。
Stable metadata と SQLite quick_check は、atomic/latest snapshot の保証ではない。
RSS は Linux の KiB を明示する。別 OS の bytes をそのまま同じ key に入れない。

## Runtime と temporary paths

Native 操作と read-only completion は `bs_runtime_open()` の同一 policy を使う。

1. 非空 `XDG_RUNTIME_DIR` があれば優先し、owned・0700 相当の private directory のみ許容。
   Child は `bsess`。
2. 省略時は非空 `TMPDIR`、それも省略時は Linux `/tmp` / experimental Darwin `/private/tmp`。Child は `bsess-UID`。
   Base は effective UID または root 所有で、group/world writable なら sticky bit が必要。
3. 設定値は absolute な既存 directory が必要。不正な設定時は他の場所へ黙って fallback しない。
   最終 symlink（末尾 slash 付きも含む）、unsafe permissions、他 UID の child を拒否する。
4. Child は owned・private（0700）、file は従来どおり0600。元の権限を勝手に修正しない。
   Directory FD と `openat` / `mkdirat` で base と child を検証する。
5. Completion は read-only mode。欠落時にも directory / config を作成しない。

本体・tests・CI に開発用 `/tmp/opencode` の必須条件はない。
Python tests / manual checker は `tempfile` の default を使い、実行環境の `TMPDIR` を尊重する。
CI は owned private `TMPDIR` を用意する。実サイト checker の opt-in 条件は変更していない。

## Native build と配布 artifact は別

Linux の CMake / pkg-config 依存は SQLite、LZ4、Jansson、WebSocket 対応 libcurl、OpenSSL、GIO/GLib。
Experimental Darwin は GIO / live用API checksを選ばない。実際の platform別定義は CMake と [BUILDING](BUILDING.ja.md) を参照する。
Tests は Python、GI / cryptography、実 Bash/Zsh/Fish 等を使用するが、本体の runtime は native C。
Firefox live の geckodriver、実 Firefox / Google Chrome、Chrome offline の session D-Bus と
key service は外部 runtime requirements。Chromium を Google Chrome の代用にはしない。

現在の Nix build は store 内 interpreter / RUNPATH / library closure を必要とし、
executable 単体を別端末にコピーして動く配布 artifact ではない。
Native Debian build の成功も、依存 library がない端末へ同じ ELF を配布できる保証ではない。
P3 candidate は rule DB を内蔵し、musl/static libraries による単一 executable を build した。
公開v0.3.0の `a411…` binary hashで host / Nix store・source 不在 Debian の移設・実 browser / keyring を検証した。
ただし dependency 由来の store 文字列は残る。0.3.0の source / notices / LGPL relink 材料の技術 gate は通過した。
通常の Nix package と static artifact、公開 release は別物。
本体 [MIT](../LICENSE) は承認済み。新 main の host Release / ASan・UBSan 各14 suitesは成功した。
Main の新 installer PATH smoke は、現行 installer と旧 approved static binary / materials による独立検証。
別途 main の x86_64 dynamic / static CLI14ずつ、AArch64 static cross build / QEMU testsを確認したが、
PATH smoke自体を新core / native ARM / macOSのproofにはしない。既存 tagの機能にも転記しない。
旧 Debian / Nix package / portable artifact の成功記録は [VALIDATION](VALIDATION.ja.md) に保持する。
Immutable [v0.3.0](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0) の公開 / 8 checksum entries / network installは確認済み。
公開 binary `a411…` と main新static `7494…` / ARM `89db…` は別 artifact。Tag / 配布targetを拡張・上書きしない。
他 OS / kernel / 友人端末の成功を先取りしない。

## 未対応・未検証

- macOS: `82eca12` の両arch native SDK / libc / synthetic offline testsは成功。
  最新 `e272c40` のformat annotationをApple Clangで再確認するCIは未実測。
  Managed process の安全な owned lifecycle、Keychain / Chrome crypto、browser smoke、Mach-O配布 / signing / notarizationは未完了。
- Linux aarch64: Cross / QEMU成功をnative ARM成功へ読み替えず、native runner / 実browserを検証する。
  正式 Chrome binary がない組合せは capability を unsupported にする。
- 実 KWallet5/6 daemon の認可 UI は未検証。合成 API tests と実 Secret Service smoke を区別する。
- 他 kernel、別 desktop、友人端末、任意サイトの認証成立は今回の synthetic/container gate の対象外。
- P3 の自己完結 executable、P4 の正式名、P5 の公開 installer / release は別 gate。

共有する診断は OS / arch / versions / build method / success status と件数だけに限定する。
Profile、Cookie/token/鍵、私的 URL/title、request captures、secret-bearing logs を収集しない。
