# 検証記録

実施日: 2026-12-09。別環境・別 browser build の互換性を保証する記録ではない。
実ユーザーの Cookie/profile はテストに使用していない。

## 環境

- Linux 6.18.65 / x86_64 / NixOS。
- Nixpkgs: `e713fda5ec9fad59317d86214b1ee646a11896ea` (`flake.lock`)。
- GCC 16.2.0、CMake 4.5.0、Ninja 1.13.2。
- SQLite 3.54.0、liblz4 1.10.0、Jansson 2.15.1。
- libcurl 8.23.0、OpenSSL 3.5.9。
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
| Bash/Zsh/Fish completion | 15 |
| Firefox offline extra | 11 |
| Live protocol / lifecycle | 16 |
| 合計 | 55 |

観測した CTest 結果:

```text
100% tests passed, 0 tests failed out of 4
```

最終実行の suite 時間は Release 17.02 s、ASan/UBSan 24.95 s。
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

## Nix package / install

```bash
nix build
./result/bin/bsess --version
find -L result/share -maxdepth 4 -type f
```

`bsess 0.1.0` と、rule DB および Bash/Zsh/Fish completion の配置を確認。
Package は Firefox/geckodriver の既定 binary path を wrapper で与える。
Chrome package は `.#chrome-session` または `.#browsers` を選んだ場合に利用する。
System configuration や permanent user package profile は変更しない。

## 性能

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

- Chrome offline の復号/key-storage provider は未実装。抽出は exit 4。
  Doctor は read-only in-memory schema image の metadata、または
  WAL/rollback 状態による defer を表示し、元 DB を SQLite で開かない。
- Managed instance 以外への live attach、persistent managed profile、
  authenticated request、token refresh、DOM/storage/header 取得、
  tab の navigate/close、Cookie 注入は提供していない。
- SameSite/partition の実 request eligibility、server session validity、
  外部サイト固有の必須 credential の組み合わせは未検証。
- Debugging の loopback TCP は user 単位の認証境界ではない。
  Shared host では別途 network/process isolation が必要。
- Stable stat と quick_check は atomic/latest snapshot の証明ではない。
- SIGKILL、kernel crash、filesystem error 等の後始末は完全には保証しない。
- CI workflow は同梱したが、ローカル成功を GitHub Actions 成功と同一視しない。
