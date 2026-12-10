# Darwin experimental adapter の境界

2026-12-10。これは native macOS build / runtime 成功の記録ではない。
実装対象は Firefox offline のみ。Chrome offline / Keychain と managed live は
`BS_UNSUPPORTED` で拒否する。Linux の v11 鍵や弱い process adapter で代用しない。
配布 target、既存 v0.3.0 tag / assets、release.json は拡張しない。

## 調査した一次資料

- [Apple dyld.h](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/dyld.h):
  `_NSGetExecutablePath(char *, uint32_t *)` は macOS 10.2 以降。buffer 不足は -1 と必要容量を返す。
  返却値は real path ではないため `realpath` で正規化し、正規化後も容量を再検査する。
- [Apple XNU stat.h](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/stat.h):
  Darwin の timespec member は `st_mtimespec` / `st_ctimespec`。
  POSIX feature macro と併用する場合は `_DARWIN_C_SOURCE` が必要。
- [Apple XNU kern_resource.c](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/kern/kern_resource.c):
  `calcru` は `tinfo.resident_size_max` を `ru_maxrss` に直接代入する。
  [task_info.h](https://github.com/apple-oss-distributions/xnu/blob/main/osfmk/mach/task_info.h)
  の resident size は bytes。KiB へ1024で除算する。
  古い Apple archive の getrusage manpage は kilobytes と記述しており、実装と不一致。
- [Apple getopt_long.3](https://github.com/apple-oss-distributions/Libc/blob/main/stdlib/FreeBSD/getopt_long.3)
  と [実装](https://github.com/apple-oss-distributions/Libc/blob/main/stdlib/FreeBSD/getopt_long.c):
  option string の先頭 `-` は non-option を option `1` の引数として返すことを明記。
  実装も `FLAG_ALLARGS` / `INORDER` を持つ。先頭 `-` が GNU 専用という理由だけで
  parser を変更しない。Native SDK / libc での CLI order / `--` 試験結果は別 gate。
- [GitHub runner reference](https://docs.github.com/en/actions/reference/runners/github-hosted-runners):
  調査時点の標準 label は arm64 `macos-15`、Intel `macos-15-intel`。
  `macos-14` は一覧にないため使用しない。Workflow 内で `uname -m` も検査する。

## Integration と検証 gate

- Darwin CMake: 明示 `BSESS_EXPERIMENTAL_DARWIN=ON` の場合にのみ build を許可する。
  共有 `platform_posix.c` + `platform_darwin_metadata.c` を使用する。
  `process_linux.c` / `live.c` / `chrome_offline.c` / `key_store.c` は link せず、
  `live_unavailable.c` / `chrome_unavailable.c` / `key_store_unavailable.c` を選ぶ。
  GIO は依存に含めない。
- `main.c` の Darwin dispatch は managed `profiles` も含め、live / Chrome capability を
  profile DB、runtime instance record、browser、network、keyring の操作前に拒否するよう実装した。
  個々の unavailable 関数も単独で拒否する。
- 必須: `test_darwin_offline.py BINARY`、`test_unavailable.c`、`test_darwin_metadata.c`。
  C harness は Release の `NDEBUG` により assert が消えないよう `-UNDEBUG` を付ける。
  Unavailable harness は3つの unavailable source、metadata harness は Darwin metadata source と
  Jansson に link する。各 harness が小さな `bs_fail` を持つため util.c は link しない。
- Firefox core 全体の追加試験は native adapter 対応済みの offline suite を CMake で選ぶ。
  Linux lifecycle / Chrome tests を skip して full parity と呼ばない。
- `.github/workflows/darwin.yml` は native SDK / compiler / arch を記録し、configured CTest を実行する。
  本文作成時点で Mac SDK / native Mac は利用できず、workflow 成功は未観測。
  Browser smoke、Keychain、managed live、Mach-O 配布 / signing / notarization は未完了。

## Local integration の観測範囲

Linux の integration 回帰は installer / release を除く12 suitesが23.15秒で成功した。
Unavailable adapters の harness は Linux で C17 / `-Werror` / `-UNDEBUG` を使って compile / 実行し、拒否と出力初期化を確認した。
Python suite の syntax 検査も成功したが、8つの Firefox offline / native CLI tests と metadata harness は
native Darwin SDK / libc / filesystem での実行結果をまだ持たない。
これらの Linux 上の確認や workflow file の追加を macOS 対応完了・native build 成功とは扱わない。
