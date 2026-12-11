# 開発への参加

通常の runtime ビルドは C17 / CMake のみです。Python・browser・検証 checkout は
runtime の依存ではありません。テスト時だけ、次の入口が検証ツールを自動取得します。

```sh
git clone https://github.com/Captain0hamu/seshpeek.git
cd seshpeek
./dev test --nix
./dev test --nix --test tui
./dev test --nix --sanitize
```

`--nix` は任意です（flakes 有効の Nix が必要）。検証側の lock 済み `#tests` 環境を使い、
アプリ側 flake の override は不要です。省略時は host の C compiler、CMake、pkg-config、
開発 libraries、Python 3、テスト用 GI / cryptography / Bash / Zsh / Fish 等が必要です。
依存不足なら `./dev test --nix` を使用してください。

`verification.json` の **exact commit** だけを `.cache/verification` に取得します。
branch tip を追従せず、手入力の SHA や第2 checkout は通常不要です。
`build-dev/host`・`build-dev/nix` 配下を通常 / sanitizer 別に使います。
ソースやテストの未 commit 編集も対象ですが、これは **working tree に対するローカル test** です。
CI / release の clean checkout・exact SHA・provenance 検査を代替しません。

## テストを編集・追加する場合

テスト・配布用 Python は同じ repository の検証 branch 側に置き、アプリ本体へ戻しません。
取得した checkout で作業 branch を作れます（`.cache/` はアプリ側 Git の対象外）。

```sh
git -C .cache/verification switch -c my-test-change
# .cache/verification/tests/ を編集
./dev test --nix --verification .cache/verification
# 別の検証 checkout も指定可能。指定先への fetch / checkout は行わない
./dev test --verification /path/to/verification --test tui
```

既存 suite の登録は検証側 `cmake/register_tests.cmake` が唯一の正です。
新規 test もそこで登録します。main / verification の PR と最終 SHA ペアの固定は
maintainer が統合時に扱います。自動 cache の branch や編集は勝手に破棄しません。

合成 fixture のみ使用し、実 profile・Cookie/token・個人 URL・capture を commit しないでください。
デモは `./dev demo -- --binary /path/to/seshpeek --run` で合成データだけの TUI を起動します。
