# 移植性と配布試験

監査日: 2026-12-09。現行 source、build 設定、既存 ELF、[検証記録](VALIDATION.ja.md) の
読み取りに基づく。ここで新たな build・browser 実行・実サイト検証は行っていない。
実 macOS／他 Linux 端末では未検証であり、将来の対応予定を現在の動作保証として扱わない。
OS 別実装・配布 artifact・installer を進める順序と gate は
[ROADMAP](ROADMAP.ja.md) の P2 / P3 / P5 に分離する。

## 友人端末での配布試験用 support matrix

| OS / CPU | 現状 | 試験・配布の前提 |
|---|---|---|
| NixOS / Linux x86_64 | ローカル実測あり | Native C17。観測した OS・compiler・browser version と試験範囲は[検証記録の環境](VALIDATION.ja.md#環境)を参照。同系統の全端末を保証しない |
| その他 Linux x86_64 | 未検証 | 当面 Nix 経由を前提に端末ごとに試験。Native CMake による再 build の可能性はあるが、依存 library・kernel 機能・desktop key service の確認が必要 |
| Linux aarch64 | 未検証、flake 出力なし | `x86_64-linux` 固定を解消し、依存・browser の供給と実機動作を別途確認する必要がある |
| macOS Intel / Apple Silicon | 現行実装は未対応、実機未検証 | OS adapter、Keychain、探索・計測・Darwin packaging などの移植が必要。Linux ELF は実行できない |
| Windows | 今回の対象外 | 将来の検討対象。現在の対応・配布方法は提供していない |

Flake の固定値は [`flake.nix:6`](../flake.nix#L6)、出力定義は
[`flake.nix:30–46`](../flake.nix#L30)。
Ubuntu 用 CI 定義はあるが、Nix を導入して実行する構成であり、
他 Linux のローカル実測や CI 成功の証拠ではない
（[`.github/workflows/ci.yml:7–28`](../.github/workflows/ci.yml#L7)）。

## Build と配布の境界

- CMake は C17 必須・C extensions 無効。ただし `_GNU_SOURCE` を定義し、
  Linux API を含む `src/live.c` も常に同じ executable に link する。
  「C17」は ISO C だけで完結する／OS 非依存という意味ではない
  （[`CMakeLists.txt:2–15`](../CMakeLists.txt#L2)）。
- CMake / pkg-config 構成は Nix 専用ではない。必要な development packages は
  SQLite、liblz4、Jansson、libcurl、OpenSSL、GIO/GLib。
  テスト有効時は Python も必要
  （[`CMakeLists.txt:8–13`](../CMakeLists.txt#L8)、
  [`43–52`](../CMakeLists.txt#L43)）。
  通常の Linux 環境での再 build は未検証。
- Managed live には WebSocket 対応 libcurl が必要で、非対応なら拒否する。
  Flake は対応 override を使う
  （[`src/live.c:1581–1585`](../src/live.c#L1581)、
  [`flake.nix:13–15`](../flake.nix#L13)）。
  browser 本体、Firefox の geckodriver、Chrome offline の session D-Bus／
  key storage service は、本体 library 依存とは別に必要な実行時要件である。
  Google Chrome を Chromium で代用した互換性確認とはしない
  （[`src/live.c:1523–1528`](../src/live.c#L1523)）。
- 既存の `build-native/bsess` に `readelf -l -d` を実行し、
  ELF interpreter が `/nix/store/…/ld-linux-x86-64.so.2`、
  RUNPATH に Nix store の各 library とローカル build 由来の directory があることを確認した。
  **この executable だけを他端末へコピーして動くとはいえない。**
  Nix package の必要な store closure、data files、wrapper と browser 依存を揃えるか、
  対象 Linux 上で再 build・install して確認する必要がある。
  macOS は Linux ELF を直接実行できず、Apple Silicon では CPU architecture も異なる。
- Rule DB の install と補完生成は
  [`CMakeLists.txt:20–41`](../CMakeLists.txt#L20)、
  package の browser wrapper は [`flake.nix:23–26`](../flake.nix#L23) を参照。
  `bsess` 単体ではなく data を含む install layout を維持する。

## 現行の Linux 依存箇所

| 項目 | 実装根拠 | 移植・互換性上の注意 |
|---|---|---|
| Process identity | [`src/live.c:137–162`](../src/live.c#L137) | `/proc/PID/stat` の start time と process group を使用。PID の数値だけで所有権を判断しない |
| 子 process 回収 | [`src/live.c:1232–1308`](../src/live.c#L1232) | `/proc/self/task/PID/children`、`SYS_pidfd_open`、`SYS_pidfd_send_signal`、`PR_SET_CHILD_SUBREAPER` に依存 |
| Managed stop | [`src/live.c:1896–1923`](../src/live.c#L1896) | Identity を再確認し verified pidfd が取れなければ停止を拒否。古い kernel や制限環境でも利用可能とは限らない |
| 乱数・pipe | [`src/live.c:114–126`](../src/live.c#L114)、[`1466`](../src/live.c#L1466)、[`1676`](../src/live.c#L1676) | `getrandom` と `pipe2`。Darwin 用の置換・安全性確認が必要 |
| File identity / snapshot | [`src/util.c:165–166`](../src/util.c#L165)、[`src/offline.c:40–62`](../src/offline.c#L40)、[`src/chrome_offline.c:20–24`](../src/chrome_offline.c#L20)、[`src/completion.c:199–202`](../src/completion.c#L199) | `st_mtim` / `st_ctim` の秒・nanosecond 比較。Darwin の struct stat 差異への対応が必要 |
| Profile 探索 | [`src/offline.c:195–222`](../src/offline.c#L195) | Firefox の Linux / Flatpak / XDG paths。macOS の `Library/Application Support` 探索はない |
| Executable / data 探索 | [`src/live.c:1533–1559`](../src/live.c#L1533)、[`1587–1591`](../src/live.c#L1587)、[`src/session.c:35–58`](../src/session.c#L35) | `PATH`、Linux 向け browser 名、`/proc/self/exe` による相対 rule path。macOS app bundle の探索ではない |
| RSS 計測 | [`src/main.c:664–669`](../src/main.c#L664)、[`tests/benchmark.py:34–55`](../tests/benchmark.py#L34) | `ru_maxrss` をそのまま KiB として出力。Linux は KiB、Darwin は bytes のため単位変換が必要 |

プロセス管理の移植では、既存の PID 再利用対策・所有確認・子孫回収を維持すること。
動かすためだけに verified pidfd / start time 検証を削除して、
manifest の PID への無条件な `kill(PID)` に置き換えてはならない。

### Paths と一時領域

- `src/`・`include/` と CMake 設定の読み取りでは、literal な `/home/nix` や
  `/nix/store` の固定参照はなかった。ただし compiler / Nix が生成する executable の
  loader・RUNPATH や、CMake が埋め込む build / install data path とは別の話である。
- `PATH` 未設定時だけ `/run/current-system/sw/bin:/usr/bin:/bin` を探索する
  NixOS 向け fallback がある
  （[`src/live.c:1542–1543`](../src/live.c#L1542)）。
  ユーザー指定 binary と環境変数による指定は別途可能。
- 本体 runtime は `XDG_RUNTIME_DIR/bsess` を優先し、未設定なら書込・探索可能な
  `/tmp/opencode`、なければ `/tmp` の下の UID 別 directory を使う。
  `TMPDIR` はこの選択には採用されていない。
  `XDG_RUNTIME_DIR` が設定済みで不正なら fallback せず拒否する
  （[`src/util.c:210–243`](../src/util.c#L210)）。
  補完 cache の参照も同じ優先順位
  （[`src/completion.c:130–158`](../src/completion.c#L130)）。
- 一方、一部の test / smoke は `/tmp/opencode` を明示しており、
  テスト実行先にはその directory が必要
  （[`tests/test_offline_extra.py:51–78`](../tests/test_offline_extra.py#L51)、
  [`tests/test_live_protocol.py:306`](../tests/test_live_protocol.py#L306)、
  [`tests/test_chrome_offline.py:30`](../tests/test_chrome_offline.py#L30)、
  [`tests/smoke_live.py:128`](../tests/smoke_live.py#L128)、
  [`tests/smoke_chrome_offline.py:44`](../tests/smoke_chrome_offline.py#L44)）。
  本体の fallback があっても test の可搬性を保証しない。
- Offline test は Linux の `liblz4.so` 名を直接 load
  （[`tests/test_offline_extra.py:64–66`](../tests/test_offline_extra.py#L64)）。
  Benchmark の cache eviction は `os.posix_fadvise` / `POSIX_FADV_DONTNEED` を使用し、
  Darwin で同じ計測ができるとはいえない
  （[`tests/benchmark.py:25–30`](../tests/benchmark.py#L25)）。

### Chrome offline と OS key storage

現行実装は GIO の session D-Bus から Secret Service / KWallet5/6 を選ぶ Linux 経路で、
Apple Keychain API の実装はない
（[`src/key_store.c:1–27`](../src/key_store.c#L1)、
[`183–233`](../src/key_store.c#L183)）。
Linux 向け `v11`、PBKDF2-HMAC-SHA1・`saltysalt`・iteration 1 と AES-128-CBC の処理は
[`src/chrome_offline.c:13–18`](../src/chrome_offline.c#L13)、
[`602`](../src/chrome_offline.c#L602)、[`680–687`](../src/chrome_offline.c#L680) を参照。
同じ Chrome Cookie DB というだけでは macOS の鍵取得・暗号形式が使えるとはいえず、
macOS の source 照合と実 Google Chrome による検証が別途必要。

Linux の実 Secret Service smoke と synthetic KWallet API test も区別する。
実 KWallet daemon の認可・鍵取得は未検証
（[Chrome offline 検証記録](VALIDATION.ja.md#chrome-offline--normal-os-key-storage)）。
鍵の欠落や拒否を、basic / 空鍵 fallback や自動 unlock で回避しない。

## CPU と性能について

監査した CMake / flake 設定に `-march=native` / `-mtune` / `-mcpu` の指定はなく、
`src/`・`include/` に CPU 固有 intrinsics は見当たらなかった。
SQL による対象絞り込み、URL parse の再利用、不要な分類の省略は
CPU 固有命令に依存しない処理改善
（[`src/offline.c:1117–1179`](../src/offline.c#L1117)、
[`src/main.c:606–617`](../src/main.c#L606)）。
ただし、依存 library や生成物の ISA・ABI、別 CPU 上の性能を保証する監査ではない。

約4.68倍という既存比較は **GIO 追加前の 0.1.0** の synthetic benchmark 記録であり、
現行 0.2.0 の性能、Chrome key storage の latency、友人端末や実サイトでの速度ではない。
0.2.0 の synthetic Firefox 再測定も別表として記録した
（[検証記録の性能](VALIDATION.ja.md#性能)）。

## 重大な残件

1. 他 Linux x86_64 実機で Nix 経由／native build、kernel・library・browser・key service の組合せを確認する。
2. Linux aarch64 の flake / browser 供給を整備し、実機で検証する。
3. macOS は安全な process / randomness / pipe の OS adapter、Keychain と暗号形式、
   profile / app / data 探索、stat / RSS、Darwin packaging を実装し、Intel / Apple Silicon の実機 CI で検証する。
4. Private-copy / Chrome key storage と端末別の性能を別途測定する。
   実サイトの限定的な手動確認結果は
   [検証記録](VALIDATION.ja.md#明示許可による実サイト手動確認) と分離して扱う。
   候補抽出と server 検証を混同しない。`fetch` は抽出であり HTTP request ではない。

この文書は上記移植の実装依頼や完了報告ではない。

## 端末間で共有する診断

友人に依頼する際は OS 名・version、CPU architecture、`bsess` version、
build 方法と使用 tool の version、browser 名・version、成功／失敗の status と件数に限定する。
まず synthetic fixture と専用 temporary profile で確認し、個人の既存 profile を収集しない。

Cookie / token / 鍵、profile 本体や path、私的 URL、閲覧 tab、request capture、
keyring 内容、秘密値を含むログは送ってもらわない。
CLI の JSON や `doctor` の全文もそのまま共有せず、上記の非秘密項目だけを手で要約する。
実サイトの確認結果を受け取っていない段階で「認証成功」「対応済み」と記載しない。
