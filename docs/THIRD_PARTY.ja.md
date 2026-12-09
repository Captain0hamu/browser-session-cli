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

**2026-12-09 時点で新しい配布 material の gate は作業中。**
Exporter や manifest を用意しただけで、complete / compliant / relink verified と表現しない。
過去の static candidate の runtime 成功は、この material gate や新名0.3.0の成功の代替ではない。
