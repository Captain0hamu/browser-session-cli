# P3: Linux x86_64 配布 candidate

状態: **0.3.0の static artifact / 配布 material の技術 gate は通過。公開 gate は未完了。**
本体 [MIT](../LICENSE) は明示承認済み。対応 source / patches / notices / objects / linker を export し、
pristine と modified GLib relink を検証した。包括的な法的適合性の保証ではない。
Installer transaction / native lifecycle と最終 Release / ASan・UBSan 各13 suitesは通過。
Local release assets の7 checksum も検証した。Remote 改名・CI / 公開 gate は残っており、公開 release asset はまだない。

## Build

```bash
sh tools/build-portable.sh
```

出力は Nix store の candidate directory。`bin/seshpeek` が単一 executable で、`bin/bsess` は同じ binary への互換入口。
通常の `nix build` の dynamic package とは別に、pinned flake の `.#portable` を使用する。
Helper は Git-visible files（tracked と非 ignored untracked）のみを private staging directory へ移し、
ignored browser/profile/export/build data を flake input に取り込まない。Host の installation は変更しない。
`TMPDIR` は通常の private temporary directory を指定でき、開発用の固定 directory は不要。

C17 core / SQLite / LZ4 / Jansson / curl（WebSockets 有効）/ OpenSSL / GIO を維持し、
musl/static build にした。TLS verification / Cookie scope / OS key authorization の削除はない。
Default auth patterns は `data/auth-patterns.json` から CMake が byte array を生成して内蔵する。
`--patterns` / `SESHPEEK_PATTERNS`（未設定時は旧 `BSESS_PATTERNS`）は明示 override とし、不正時の fallback はしない。
Default の隣接 file / source / install prefix の暗黙探索は廃止した。

## 0.3.0の最終 artifact と material

```text
Architecture: Linux x86_64, musl static
Size:         18292784 bytes
SHA-256:      a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63
```

対応する material は `tools/export-portable.py` で export する。Build/export 用には Nix / Python 等が必要だが、
installed CLI の runtime 依存ではない。Export 先は新規 directory を指定する。

```bash
python3 tools/export-portable.py /path/to/portable-output /path/to/new-materials
sh /path/to/new-materials/relink/relink.sh
sh /path/to/new-materials/verify-relink.sh seshpeek
```

28 source components、212 component notice files、41 link inputs、12 application objects を収録した。
GPL-3.0 / LGPL-3.0 texts は別途同梱。Inventory は final link inputs / source archives / patches / recipes と対応する。
Relink は同梱の static GNU ld2.46を使い、Nix / compiler を必要としない。
検証 script は Python3 / cc / ar / nm / objcopy を必要とし、pristine と modified GLib archive からの
両 relink で14 synthetic CLI testsずつ成功した。Shipped inputs 自体は書き換えない。
別 linker の互換性は保証せず、Debian の古い ld による offline test failure の内部原因は未特定。
Supporting linker の source / patches / recipes と GPL 条件は MIT 本体から分離して保持する。
最終 artifact の source bytes、material と relink の記録は [VALIDATION](VALIDATION.ja.md) を参照する。

同じ final hash で host の105 binary methods + metadata1、source / store なし Debian の105 binary methods、
両環境の専用 Firefox / 実 Chrome / Chrome offline-keyring smokes が成功した。
Debian でも pristine / modified GLib relink 各14 methods、material の4,187 regular-file checksums を検証した。
Build-metadata method は source を必要とするため Debian の runtime-only suite と区別する。

## 改名前に測定した candidate（歴史的記録）

以下は旧 `bsess` candidate の測定で、0.3.0の hash・runtime 実測へ読み替えない。

```text
Architecture: Linux x86_64, musl static
Size:         18216840 bytes (17.3729 MiB)
SHA-256:      db9018a9830bc8a731ac2e7164516319ef972eafea08e4721f9323fb0d6366dc
ELF:          EXEC, no PT_INTERP, no dynamic section / DT_NEEDED / RPATH / RUNPATH
GNU_STACK:    RW, non-executable
```

Clean-source rebuild と staging helper からの rebuild で、上記 binary bytes が一致した。
別 host での独立再現性を保証する測定ではない。
依存 library 由来の store 文字列は残っており、「Nix の文字列が一切ない」とは主張しない。
Source / store がない Debian の検査は、下記の実行経路に必須の store dependency がないことを確認したもの。

- Host の binary-driven101 methods + synthetic checker guards11、skip0。
- Python だけを追加した fresh Debian base に single binary と synthetic CLI harness を配置し、14 methods成功。
  `/nix/store` / `/src` がないことを前後で検査。
- Browser 用 Debian image でも binary と synthetic tests だけを mount し、source / data / Nix store なしで
  Firefox / 実 Chrome live、Firefox persisted offline、Chrome schema24/v11 + isolated Secret Service、
  fixture session reuse/revoke、cleanup を実測。

詳細と commands は [VALIDATION](VALIDATION.ja.md) を参照する。

## 残る external runtime requirements

| 操作 | 外部要件 |
|---|---|
| Help / completion / Firefox offline | Linux x86_64 kernel、通常の filesystem / permissions。値取得はユーザーが指定した profile |
| Firefox managed live | 実 Firefox と geckodriver。PATH または `SESHPEEK_FIREFOX_BINARY` / `SESHPEEK_GECKODRIVER_BINARY`（旧 `BSESS_*` fallback） |
| Chrome managed live | 実 Google Chrome。PATH または `SESHPEEK_CHROME_BINARY`（旧 `BSESS_*` fallback）。通常の browser sandbox / display または headless |
| Chrome offline encrypted records | Supported schema/cipher と、稼働中で認可済みの通常の session D-Bus / Secret Service または KWallet |

Browser / driver / keyring は executable に内蔵しない。管理者の system 設定も変更しない。
未検証の TLS / GIO module 経路や別 OS / arch を一般化して対応済みにはしない。
Chrome 158 は controlled test の219文字 TMPDIR で起動に失敗し、40文字 TMPDIR では成功した。
同じ試験の約240文字 runtime path は成功しており、static 固有の失敗ではない。
Chrome が private endpoint を出さない場合は通常の sandbox 等に加え、短い private `TMPDIR` を試す。
内部 failure mechanism / 最大許容長は未特定で、入力値を黙って別の directory に変更しない。

## License / notices gate

以下は直接依存について確認した一次資料であり、**この表だけを全 static closure の配布 inventory としない**。
最終 link に入る transitive code / compiler runtime / libc 等は export の `inventory.json` と source / patches /
build recipes に対応付けた。各 source 内の per-file notices も保持する。

| Component | 確認した条件・一次資料 |
|---|---|
| SQLite 3.54.0 | Library の public-domain dedication。[Copyright](https://sqlite.org/copyright.html)。Pinned source の `LICENSE.md` と headers を保持 |
| LZ4 1.10.0 library | BSD-2-Clause。[lib/LICENSE](https://raw.githubusercontent.com/lz4/lz4/v1.10.0/lib/LICENSE)。CLI 側の GPL code と区別 |
| Jansson 2.15.1 | MIT と dtoa.c の Lucent notice を含む完全な [LICENSE](https://raw.githubusercontent.com/akheron/jansson/v2.15.1/LICENSE) |
| curl 8.23.0 | Pinned archive の `COPYING` を確認。Copyright / permission notice を維持 |
| OpenSSL 3.5.9 | Apache-2.0 の [LICENSE.txt](https://raw.githubusercontent.com/openssl/openssl/openssl-3.5.9/LICENSE.txt)。該当する notices / changes を保持 |
| GLib / GObject / GIO 2.90.1 | [LGPL-2.1-or-later](https://raw.githubusercontent.com/GNOME/glib/2.90.1/LICENSES/LGPL-2.1-or-later.txt)。Static inclusion の source / object / relink 条件を満たす材料が必要 |

特に LGPL static linking は、binary とライセンス名一覧だけでは配布準備完了としない。
Library modification / debugging / relink の権利と対応 material を維持する必要がある。
依存の license は本体 license を自動的に選択するものではない。

本体 MIT の承認待ち、P3 material の技術 gate、P4 local 改名回帰は完了。
P5 local transaction / native lifecycle / 最終全 suite は通過。Remote / CI / publication gate は別に完了させる。
詳細は [third-party policy](THIRD_PARTY.ja.md) と [移行ガイド](MIGRATION.ja.md) を参照する。
