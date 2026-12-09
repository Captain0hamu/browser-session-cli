# P3: Linux x86_64 配布 candidate

状態: **技術 candidate は build / runtime 検証済み。公開・配布 gate は未完了。**
本体 [MIT](../LICENSE) は明示承認済み。Static transitive dependency の全 notices と LGPL の
source / relink 材料を整備中で、新 material の検証 gate は未完了。現段階で release asset を公開しない。
以下のサイズ・hash・runtime 測定は改名前の `bsess` candidate の記録で、0.3.0の測定ではない。

## Build

```bash
sh tools/build-portable.sh
```

出力は Nix store の candidate directory。`bin/bsess` が単一 executable で、wrapper はない。
通常の `nix build` の dynamic package とは別に、pinned flake の `.#portable` を使用する。
Helper は Git-visible files（tracked と非 ignored untracked）のみを private staging directory へ移し、
ignored browser/profile/export/build data を flake input に取り込まない。Host の installation は変更しない。
`TMPDIR` は通常の private temporary directory を指定でき、開発用の固定 directory は不要。

C17 core / SQLite / LZ4 / Jansson / curl（WebSockets 有効）/ OpenSSL / GIO を維持し、
musl/static build にした。TLS verification / Cookie scope / OS key authorization の削除はない。
Default auth patterns は `data/auth-patterns.json` から CMake が byte array を生成して内蔵する。
`--patterns` / `BSESS_PATTERNS` は引き続き明示 override とし、不正時の fallback はしない。
Default の隣接 file / source / install prefix の暗黙探索は廃止した。

## 測定した candidate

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
| Firefox managed live | 実 Firefox と geckodriver。PATH または `BSESS_FIREFOX_BINARY` / `BSESS_GECKODRIVER_BINARY` |
| Chrome managed live | 実 Google Chrome。PATH または `BSESS_CHROME_BINARY`。通常の browser sandbox / display または headless |
| Chrome offline encrypted records | Supported schema/cipher と、稼働中で認可済みの通常の session D-Bus / Secret Service または KWallet |

Browser / driver / keyring は executable に内蔵しない。管理者の system 設定も変更しない。
未検証の TLS / GIO module 経路や別 OS / arch を一般化して対応済みにはしない。
Chrome 158 は controlled test の219文字 TMPDIR で起動に失敗し、40文字 TMPDIR では成功した。
同じ試験の約240文字 runtime path は成功しており、static 固有の失敗ではない。
Chrome が private endpoint を出さない場合は通常の sandbox 等に加え、短い private `TMPDIR` を試す。
内部 failure mechanism / 最大許容長は未特定で、入力値を黙って別の directory に変更しない。

## License / notices gate

以下は直接依存について確認した一次資料であり、**全 static closure の配布 inventory ではない**。
最終 link に入る transitive code / compiler runtime / libc 等は別に照合し、実際の source / patches /
build flags と配布物を対応付ける。

| Component | 確認した条件・一次資料 |
|---|---|
| SQLite 3.54.0 | Library の public-domain dedication。[Copyright](https://sqlite.org/copyright.html)。Pinned archive の notice 照合は残る |
| LZ4 1.10.0 library | BSD-2-Clause。[lib/LICENSE](https://raw.githubusercontent.com/lz4/lz4/v1.10.0/lib/LICENSE)。CLI 側の GPL code と区別 |
| Jansson 2.15.1 | MIT と dtoa.c の Lucent notice を含む完全な [LICENSE](https://raw.githubusercontent.com/akheron/jansson/v2.15.1/LICENSE) |
| curl 8.23.0 | Pinned archive の `COPYING` を確認。Copyright / permission notice を維持 |
| OpenSSL 3.5.9 | Apache-2.0 の [LICENSE.txt](https://raw.githubusercontent.com/openssl/openssl/openssl-3.5.9/LICENSE.txt)。該当する notices / changes を保持 |
| GLib / GObject / GIO 2.90.1 | [LGPL-2.1-or-later](https://raw.githubusercontent.com/GNOME/glib/2.90.1/LICENSES/LGPL-2.1-or-later.txt)。Static inclusion の source / object / relink 条件を満たす材料が必要 |

特に LGPL static linking は、binary とライセンス名一覧だけでは配布準備完了としない。
Library modification / debugging / relink の権利と対応 material を維持する必要がある。
依存の license は本体 license を自動的に選択するものではない。

本体 MIT の承認待ちは解消済み。配布 material を確定し、新しい artifact と照合してから
P4 の改名回帰・P5 の asset / installer / publication gate を完了させる。
詳細は [third-party policy](THIRD_PARTY.ja.md) と [移行ガイド](MIGRATION.ja.md) を参照する。
