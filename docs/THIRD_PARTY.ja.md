# Third-party software と配布方針

本体は明示承認済みの [MIT License](../LICENSE)。依存 software が全て MIT になる意味ではない。
この文書は配布 policy の概要であり、完全な notice bundle や法的助言の代替ではない。

## Build の区別

- 通常の Nix / native dynamic build と musl/static portable candidate は link closure が異なる。
- Static candidate の直接依存に加え、最終 link に含まれる transitive library、libc、compiler runtime、
  generated code、適用 patch を artifact と対応付けて確認する。
- Browser / driver / OS key service は外部 runtime。配布に含めた場合の条件と、ユーザーが別途導入する条件を混同しない。

直接依存の一次資料は [DISTRIBUTION](DISTRIBUTION.ja.md#license--notices-gate) を参照する。
MIT、BSD、curl、Apache、public-domain dedication 等の notice と、GLib/GObject/GIO の LGPL 条件を別々に保持する。

## Portable artifact の公開 gate

1. 実際の pinned sources / patches / build flags / dependency inventory を保存する。
2. License texts と該当 copyright / permission / NOTICE を抜けなく添付する。
3. LGPL static inclusion は対応 source と必要な app objects / link inputs / relink instructions 等をそろえ、
   library の modification / debugging / relink の権利を維持する。
4. 材料からの relink を実行し、対象 artifact との対応・再実行を確認する。
5. Binary だけでなく必要 material の取得経路も維持し、公開 release に対応付ける。

**2026-12-09 時点で0.3.0の配布 material の技術 gate は通過。公開 gate は未完了。**
28 source components の inventory、212 component notice files、source / patches / recipes、
41 link inputs、12 application objects と static GNU ld2.46 を export した。
Component notices に加えて GPL-3.0 / LGPL-3.0 の license texts も同梱する。
Pristine と modified GLib archive の両 relink で、14 synthetic CLI tests がそれぞれ成功した。
これは技術 material の確認であり、全世界の法的適合性を保証するものではない。
Supporting linker の GPL-3.0-or-later と対応 source / patches は、本体 MIT と分離して保持する。
詳細・artifact hash・観測範囲は [検証記録](VALIDATION.ja.md) を参照する。
