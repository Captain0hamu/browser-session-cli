# 移植性と配布試験

更新: 2026-12-09。P1 / P2 gate 通過後の [継続 goal](GOAL_REMAINING.ja.md) で P3〜P5 を進めている。
実測は [VALIDATION](VALIDATION.ja.md)、段階の gate は [ROADMAP](ROADMAP.ja.md) を参照する。
Native C17 は OS 非依存の保証ではなく、対象ごとの adapter と runtime 検証が必要。

## Target matrix

| Target | 状態 |
|---|---|
| Linux/NixOS x86_64 | P2a の native Release / ASan・UBSan、専用 browser 回帰を実施 |
| Linux/Debian x86_64 | P2b native Release / ASan・UBSan と dedicated Firefox / 実 Chrome / keyring gate 通過 |
| Linux aarch64 | 未対応・未検証。現在の flake 出力は x86_64-linux のみ |
| macOS arm64 / x86_64 | 未対応・未検証。Darwin process / Keychain / browser crypto / packaging が必要 |
| Windows | ROADMAP のこの系列では対象外 |

最初の配布検証 target は、既存 baseline の CPU を維持する Linux x86_64 とする。
Linux の container 実行は別 distribution の native libraries を検証するもので、別 kernel / 実 desktop /
別 CPU の成功ではない。Emulation や cross compile を実機 browser 成功へ読み替えない。
macOS 等は CMake で unsupported と明示し、未検証の fallback adapter は作らない。

Installer の kernel >=5.3判定は pidfd API の前提条件であり、minimum kernel の runtime 実測ではない。
今回観測した kernel は6.18系。Seccomp / sandbox による拒否は kernel version だけでは判定できない。
Bootstrap は Linux/GNU core tools / `flock` 等を必要とし、native CLI の runtime 要件とは分ける。
導入・保持・中断復旧の手順は [INSTALL](INSTALL.ja.md)。

## P2a の OS 境界

| File | 役割 |
|---|---|
| `include/bsess_process.h` | Process identity、verified signal、subreaping、randomness、pipe、起動 binary 探索の契約 |
| `src/process_linux.c` | `/proc` start-time / group / zombie、pidfd、direct-child 再検証、subreaper、getrandom、pipe2、Linux binary 名 |
| `include/bsess_platform.h` | File timestamps / identity、RSS units、self executable / Firefox registry roots、runtime directory API |
| `src/platform_posix.c` | 現在は Linux のみ。mtime/ctime nanoseconds、KiB、`/proc/self/exe`、Linux profile paths、fd-relative runtime 管理 |
| `src/live.c` | Browser protocol と owned supervisor orchestration。Linux 固有の process 操作は上記 API を呼ぶ |
| `src/key_store.c` | 現行 Linux GIO / D-Bus key service adapter。Keychain 実装ではない |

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
2. 省略時は非空 `TMPDIR`、それも省略時は `/tmp`。Child は `bsess-UID`。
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

CMake / pkg-config の依存は SQLite、LZ4、Jansson、WebSocket 対応 libcurl、OpenSSL、GIO/GLib。
Tests は Python、GI / cryptography、実 Bash/Zsh/Fish 等を使用するが、本体の runtime は native C。
Firefox live の geckodriver、実 Firefox / Google Chrome、Chrome offline の session D-Bus と
key service は外部 runtime requirements。Chromium を Google Chrome の代用にはしない。

現在の Nix build は store 内 interpreter / RUNPATH / library closure を必要とし、
executable 単体を別端末にコピーして動く配布 artifact ではない。
Native Debian build の成功も、依存 library がない端末へ同じ ELF を配布できる保証ではない。
P3 candidate は rule DB を内蔵し、musl/static libraries による単一 executable を build した。
最終0.3.0の同じ binary hash でも host / Nix store・source 不在 Debian の移設・実 browser / keyring を検証した。
ただし dependency 由来の store 文字列は残る。0.3.0の source / notices / LGPL relink 材料の技術 gate は通過した。
通常の Nix package と static artifact、公開 release は別物。
本体 [MIT](../LICENSE) は承認済み。P5 installer 強化後の個別試験 / native lifecycle は通過。
修正後 Debian の Release / ASan・UBSan 各13 suitesと計6 browser/keyring smokes、Nix package の aliases / completion も成功。
最新 installer 強化後の host 全 suite 再確認と最新 CI / 公開 gate は未完了。他 OS / kernel / 友人端末の成功を意味しない。

## 未対応・未検証

- macOS: Darwin の安全な owned-process 管理、app bundle / profile 探索、Keychain、
  対象 Chrome build の暗号方式、RSS units、signing / notarization と実機検証が必要。
- Linux aarch64: Compiler / library / 実 browser の供給を確認し、native runner で検証する。
  正式 Chrome binary がない組合せは capability を unsupported にする。
- 実 KWallet5/6 daemon の認可 UI は未検証。合成 API tests と実 Secret Service smoke を区別する。
- 他 kernel、別 desktop、友人端末、任意サイトの認証成立は今回の synthetic/container gate の対象外。
- P3 の自己完結 executable、P4 の正式名、P5 の公開 installer / release は別 gate。

共有する診断は OS / arch / versions / build method / success status と件数だけに限定する。
Profile、Cookie/token/鍵、私的 URL/title、request captures、secret-bearing logs を収集しない。
