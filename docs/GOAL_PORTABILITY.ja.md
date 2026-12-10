# Active goal: distro / CPU / macOS portability

更新: 2026-12-10。ユーザーの明示依頼により、Linux x86_64 の配布だけに限定していた
[前 goal](GOAL_REMAINING.ja.md) の次に、この porting goal を実装する。
README の刷新は副作業であり、主目標は環境依存の調査・除去と実行検証。

## 対象と維持する契約

- Native C17、CMake / pkg-config を維持する。Nix は任意の再現 build 手段であり runtime の必須条件にしない。
- Linux: NixOS / Debian に加えて異なる distro / libc を検証し、x86_64 と aarch64 を対象にする。
- macOS: arm64 / x86_64 の OS adapter、profile / browser discovery、key storage、build / tests を順に扱う。
  未実装 capability を Linux の API や鍵で代用しない。Apple SDK / runner の不足は具体的に記録する。
- URL / tab / profile / context の scope、旧 CLI / schema、secret 保護、元 profile 非変更を維持する。
- PID reuse 対策・owned-process cleanup・OS key service の通常認可を弱めない。
  同等の停止保証を実装できない OS の managed launch は、起動前に明示的に拒否する。
- 実 Google Chrome が供給されない OS/CPU は Chromium へ置き換えず、その capability を明示する。
- Windows は今回の追加対象ではない。既存 browser installation / system configuration は変更しない。

## 実装順と gate

1. コード・build・tests・installer の OS / distro / architecture 固有部分を実ファイルから棚卸しする。
2. NixOS 固定 path、cross compile 時の target executable 実行、CPU 固定 build 定義を解消する。
3. Linux の複数 distro / libc、aarch64 の build と synthetic tests を実行する。
   Emulation / cross compile / native 実行は別の結果として記録する。
4. macOS の共通 POSIX 部分と Darwin 固有 adapter を分離し、native runner で build / synthetic tests を行う。
   Firefox offline、managed live、Chrome offline / Keychain を capability ごとに検証する。
5. 検証済み target だけを installer / artifacts / CI / 対応表へ追加する。
   ELF と Mach-O、GNU と BSD tools、signing / notarization は別の配布 gate。

## 完了の条件

- 対象ごとの取得・処理・出力・診断・cleanup の実装と再現 build / test 手順が存在する。
- 非 Nix 環境で build / synthetic tests が通り、実 browser は dedicated profile と loopback site で確認する。
- OS / arch / libc / toolchain / browser version と観測範囲を記録する。
- 未検証 target を「対応済み」にしない。外部 runner / SDK / browser の欠如は未完了 gate として残す。
- README は pentest tool らしい読みやすい入口へ刷新するが、見栄えのため capability を誇張しない。

## 既存 release との分離

`v0.3.0` は既に検証した Linux x86_64 の固定 tag。進行中の release workflow と新 port を混ぜず、
tag / assets を上書きしない。`release.json` の配布 target は、この goal の実測 gate を通すまで拡張しない。
履歴の検証記録は保持する。
