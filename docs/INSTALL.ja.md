# Install / update / rollback / uninstall

更新: 2026-12-09。**Linux x86_64の P3 / P4 / P5 local gate は通過。Remote 改名・CI / release 公開はまだ未完了。**
以下は手元で検証した assets を使う手順であり、公開 download URL が利用可能という案内ではない。
実測は [VALIDATION](VALIDATION.ja.md)、旧名互換は [MIGRATION](MIGRATION.ja.md) を参照する。

## 要件と assets

- Linux x86_64のみ。Kernel >=5.3は pidfd API の前提条件で、5.3で動作試験をした証拠ではない。
  今回の kernel 実測は6.18系。新しい kernel でも seccomp / sandbox policy が API を拒否し得る。
- Bootstrap は POSIX sh、Linux/GNU 系の core tools（`stat -c` / `mv -T` 等）、`flock`、
  `sha256sum` または `shasum` を使う。HTTPS download 時は curl も必要。
- Installed CLI は native executable。Nix / Python / compiler は CLI の runtime 要件ではない。
  Browser / geckodriver / OS key service の要件は [DISTRIBUTION](DISTRIBUTION.ja.md)。

Release 定義は [release.json](../release.json)。0.3.0の asset names:

```text
seshpeek-0.3.0-linux-x86_64
seshpeek-0.3.0-linux-x86_64.LICENSE
seshpeek-0.3.0-linux-x86_64.THIRD_PARTY_NOTICES
seshpeek-0.3.0-linux-x86_64-materials.tar.gz
SHA256SUMS
install.sh
release.json
README.txt
```

Binary だけでなく対応する source / notices / relink materials の取得経路も保持する。
同じ配布元の unsigned checksum は破損検出であり、署名者の真正性を保証しない。署名済みとは表示しない。

## 手元の検証済み assets から導入

Script を読んでから、absolute な asset directory と user prefix を明示する。
既存の未知の files / symlinks を上書きしない。`--dry-run` は prefix を作成しない。

```bash
less /absolute/path/to/release-assets/install.sh
sh /absolute/path/to/release-assets/install.sh \
  --artifact-dir /absolute/path/to/release-assets --prefix "$HOME/.local" --dry-run
sh /absolute/path/to/release-assets/install.sh \
  --artifact-dir /absolute/path/to/release-assets --prefix "$HOME/.local"
"$HOME/.local/bin/seshpeek" --version
"$HOME/.local/bin/seshpeek" --help
```

`bin/seshpeek` と `bin/bsess` は同じ導入内容への入口。Shell startup / PATH は自動編集しない。
sudo、browser 設定変更、既存 profile の移動、daemon 常駐は行わない。
公開後の network mode も固定 version と HTTPS / checksum を使うが、現時点で予定 URL の成功を前提にしない。

## Lifecycle と中断時

```bash
# 別の固定 version の検証済み assets が用意できた場合のみ:
sh /absolute/path/to/new-assets/install.sh --prefix "$HOME/.local" \
  --update --version X.Y.Z --artifact-dir /absolute/path/to/new-assets
sh /absolute/path/to/release-assets/install.sh --prefix "$HOME/.local" --rollback
sh /absolute/path/to/release-assets/install.sh --prefix "$HOME/.local" --uninstall
```

`X.Y.Z` は実際に用意した固定 version に置き換える。Test-only0.3.1を公開版として案内しない。
Concurrent operation は `flock` で拒否する。Install / update / rollback は検証付き journal と atomic pointers を使い、
SIGTERM / SIGKILL 中断後の次回実行で復旧する。壊れた journal / ownership / checksum は推測して上書きせず error。
Verified older generations と小さな history journals は uninstall まで保持するため、disk 上に previous 一世代だけとは限らない。
Uninstall は検証した owned files のみを対象とし、prefix 内の無関係な files を残す。
検証できない abandoned material は診断を出して保持する。残存物を解決するために prefix 全体を削除しない。

## 開発者向け明示 smoke

`tests/smoke_install.py` は private temporary prefix だけを使用し、通常のユーザー install を変更しない。
別途 build した test-only upgrade binary が必要。公開 asset を生成・公開する harness ではない。

```bash
python3 tests/smoke_install.py /absolute/path/to/release-assets \
  --upgrade-binary /absolute/path/to/test-only-upgrade/seshpeek --upgrade-version 0.3.1
```

Install / aliases / help、native CLI synthetic suite、test-only update、rollback、再度 CLI suite、
uninstall と foreign files 保持を確認する。友人端末でもまず synthetic data を使い、browser data を共有しない。
