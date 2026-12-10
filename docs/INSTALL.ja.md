# Install / update / rollback / uninstall

[0.3.0 を公開済み](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0)。配布 binary / installer の対象は Linux x86_64。
公開 assets の匿名 HTTPS 取得、`SHA256SUMS` の8 entries、実 network install / uninstall を検証した。
ここでは公開版、検証済み local assets、開発版 main、source install を区別する。
開発版 main の PATH 自動設定は実装済みだが、immutable な0.3.0 tag の installer には含まれない。
実測は [VALIDATION](VALIDATION.ja.md)、旧名互換は [MIGRATION](MIGRATION.ja.md) を参照する。

## 要件と assets

- Linux x86_64のみ。Kernel >=5.3は pidfd API の前提条件で、5.3で動作試験をした証拠ではない。
  今回の kernel 実測は6.18系。新しい kernel でも seccomp / sandbox policy が API を拒否し得る。
- Bootstrap は POSIX sh、Linux/GNU 系の core tools（`stat -c` / `mv -T` 等）、`flock`、
  `sha256sum` または `shasum` を使う。HTTPS download 時は curl も必要。
  開発版 PATH 設定には `cp --attributes-only --preserve=mode,ownership,xattr`、
  `dd iflag=skip_bytes,count_bytes status=none`、`grep -a -F -x -b` 等も必要。
  BusyBox の同名 command があるだけでは、この bootstrap の要件を満たすとは限らない。
- Installed CLI は native executable。Nix / Python / compiler は CLI の runtime 要件ではない。
  Browser / geckodriver / OS key service の要件は [DISTRIBUTION](DISTRIBUTION.ja.md)。

Release 定義は [release.json](../release.json)。0.3.0の asset names:

```text
seshpeek-0.3.0-linux-x86_64
seshpeek-0.3.0-linux-x86_64.LICENSE
seshpeek-0.3.0-linux-x86_64.THIRD_PARTY_NOTICES
seshpeek-0.3.0-linux-x86_64-materials.tar.gz
seshpeek-0.3.0-source.tar.gz
SHA256SUMS
install.sh
release.json
README.txt
```

Binary だけでなく対応する source / notices / relink materials の取得経路も保持する。
同じ配布元の unsigned checksum は破損検出であり、署名者の真正性を保証しない。署名済みとは表示しない。

## 1. 配布 binary をユーザー領域へ導入

既定 prefix は `$HOME/.local`。実行ファイルは `$HOME/.local/bin/seshpeek` と旧名 `bsess`。
Nix、compiler、管理者権限は通常利用に不要。

### 公開0.3.0の network install

[Release](https://github.com/Captain0hamu/seshpeek/releases/tag/v0.3.0) に9 assets を公開した。
その固定 version の `install.sh` を file として保存する。Main の script を0.3.0の script として使わない。
Download と実行を分離し、`curl | sh` は使わない。

```bash
curl -fL -o seshpeek-install-0.3.0.sh \
  https://github.com/Captain0hamu/seshpeek/releases/download/v0.3.0/install.sh
less seshpeek-install-0.3.0.sh
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local" --dry-run
sh seshpeek-install-0.3.0.sh --version 0.3.0 --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --version
seshpeek --help
```

同じ配布元の unsigned checksum は署名や配布元の真正性保証ではない。
公開 binary の SHA-256 は `a41194536e615853eedd3059a06f8f358fc2ad2c6bda31567e714bd720e85b63`。
Private HOME / prefix への実 network install で aliases / help / version、tag の CLI14 tests、
uninstall 時の foreign file 保持・stable lock / receipts を確認した。
同じ配布 assets を手元に保存した場合は次の手順も使える。

### 手元の検証済み assets から導入

Script を読んでから、absolute な asset directory と user prefix を明示する。
既存の未知の files / symlinks を上書きしない。`--dry-run` は prefix を作成しない。

```bash
less /absolute/path/to/release-assets/install.sh
sh /absolute/path/to/release-assets/install.sh \
  --artifact-dir /absolute/path/to/release-assets --prefix "$HOME/.local" --dry-run
sh /absolute/path/to/release-assets/install.sh \
  --artifact-dir /absolute/path/to/release-assets --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
seshpeek --version
seshpeek --help
```

0.3.0 の script は shell startup / PATH を自動編集しない。
sudo、browser 設定変更、既存 profile の移動、daemon 常駐は行わない。
Network mode も固定 version と HTTPS / checksum を使う。

## PATH を通す

### 現在の shell

Bash / Zsh:

```bash
export PATH="$HOME/.local/bin:$PATH"
seshpeek --help
```

Fish:

```fish
set -gx PATH $HOME/.local/bin $PATH
seshpeek --help
```

### 次回以降も有効にする — 手動

Source install と0.3.0 installer のどちらでも必要に応じて行う。
既存の PATH 設定を確認し、同じ行を繰り返し追加しない。

- Bash: `~/.bashrc` に `export PATH="$HOME/.local/bin:$PATH"` を一度追加し、新しい shell を開く。
  Login shell から `.bashrc` を読まない構成では、実際に使う `.bash_profile` / `.profile` 側へ設定する。
- Zsh: `${ZDOTDIR:-$HOME}/.zshrc` に同じ `export` 行を一度追加し、新しい shell を開く。
- Fish: `fish_add_path "$HOME/.local/bin"` を実行する。Fish 自身の user PATH 設定として永続化される。

手動設定は installer の所有物ではないため、uninstall で自動削除されない。
Source install は installer を呼ばず、PATH 自動設定も使わない。

### 開発版 main: installer 所有の PATH 設定

**実装・private HOME での native lifecycle 検証済み。公開0.3.0の script にはないため、上記0.3.0の実行例には渡さない。**
開発版の `install.sh --help` で flags を確認し、内容を読んだ上で、手元の検証済み assets を指定する。
Main の script と0.3.0 tag の script は同じ version 表記でも同一ではない。

```bash
less ./install.sh
sh ./install.sh --artifact-dir /absolute/path/to/verified-assets \
  --prefix "$HOME/.local" --path auto --shell bash --dry-run
sh ./install.sh --artifact-dir /absolute/path/to/verified-assets \
  --prefix "$HOME/.local" --path auto --shell bash
```

| Option | 動作 |
|---|---|
| `--path auto` | 既定。対応 shell の startup file に所有 block を冪等に追加する |
| `--path print` | Startup file を変更せず、手動設定用 command を表示する |
| `--path none` | PATH 設定を行わない |
| `--shell bash\|zsh\|fish` | 任意。省略時は `$SHELL` の basename で判定する |
| `--dry-run` | Startup file を含め、変更しない |

Shell 未設定 / 未対応なら自動編集せず案内する。明示指定が必要なら `--shell` を使う。
自動設定先は次のとおり。

- Bash: `~/.bashrc` と login profile 一つ。既存の `.bash_profile` → `.bash_login` → `.profile` の順で選び、
  どれもなければ `.profile` を使う。
- Zsh: `${ZDOTDIR:-$HOME}/.zshrc` と `.zprofile`。
- Fish: `${XDG_CONFIG_HOME:-$HOME/.config}/fish/config.fish`。

設定後は新しい terminal を開くか、installer が表示した現在の shell 向け command を実行してから
`seshpeek --help` を使う。**子 process の installer は、親 shell の環境を変更できない。**

Home Manager / Nix 等で startup file を管理している場合、symlink を上書きしない。
`--path print` または `--path none` を選び、表示された PATH 相当を自身の宣言的な設定へ組み込む。
Symlink、他者所有、hardlink、不正な権限、変更された所有 block 等は自動編集を拒否する。
拒否を避けるために既存設定を削除したり、symlink を通常 file に置き換えたりしない。
Prefix / assets 自体の安全な path 検査は `print` / `none` でも維持される。

Rollback は startup file を変更しない。Uninstall の既定 `auto` は検証できた自身の block / snippet のみ除去し、
周囲のユーザー設定と小さな所有記録を残す。編集済み / unsafe な設定は診断して保持する。
`--uninstall --path print` / `none` は PATH cleanup も行わない。
現在開いている shell の PATH は uninstall 後も自動変更されない。
Main の native smoke では実 Bash の PATH 解決、CLI14 tests を2回、test-only upgrade / rollback、
uninstall 後の rc 復元、reinstall 後の stable lock inode 維持を確認した。
これは公開0.3.0 script に PATH 自動設定があるという意味ではない。

## 2. 通常の Linux source install

[Debian / Ubuntu・Fedora・Alpine の build 手順](BUILDING.ja.md) を参照する。
`cmake --install build --prefix "$HOME/.local"` の後は、上記の PATH 設定で `seshpeek` を直接実行する。
これは installer の version / rollback / ownership 管理とは別方式。同じ prefix で混在させない。
macOS は [Homebrew + 実験的 Firefox offline build](BUILDING.ja.md#macos--実験的-firefox-offline) を使う。
Native arm64 / x86_64 CI の synthetic gate は通過したが、Mac 配布 binary / installer、signing / notarization は未提供。

## 3. Nix — Linux の任意経路

Checkout から `nix run . -- --help` で一時実行、`nix profile install .` でユーザー profile へ導入できる。
PATH は Nix 自身の導入設定を使い、この installer の PATH block は使わない。
NixOS system 設定を変更する必要はない。開発環境は `nix develop`。
Flake 出力は Linux x86_64 / aarch64。Native ARM の成功は別の検証であり、公開0.3.0の target は x86_64 のみ。
macOS にこの Nix 手順は案内せず、上記 Homebrew 経路を使う。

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

Uninstall は canonical root を atomic に退役先へ移し、checksum 付き receipt で中断後の cleanup を再開する。
Canonical root の作成・退役・復旧・EXIT cleanup は同じ stable prefix lock で直列化し、
旧 process が再作成後の新 root を片付けないようにする。
`PREFIX/share/.seshpeek-installer.lock` は uninstall 時も unlink せず、reinstall 後も同じ inode を使う。
`PREFIX/share/.seshpeek-retired.XXXXXXXX/` 内にはサイズ制限付きの小さな receipt を意図的に残す。
したがって「uninstall は PREFIX/share を空にする」「lock を毎回削除する」という契約ではない。
未検証 draft は保持し、receipt の検証ができなければ推測して削除しない。

## 開発者向け明示 smoke

`tests/smoke_install.py` は private temporary prefix だけを使用し、通常のユーザー install を変更しない。
別途 build した test-only upgrade binary が必要。公開 asset を生成・公開する harness ではない。

```bash
python3 tests/smoke_install.py /absolute/path/to/release-assets \
  --upgrade-binary /absolute/path/to/test-only-upgrade/seshpeek --upgrade-version 0.3.1
```

Install / aliases / help、native CLI synthetic suite、test-only update、rollback、再度 CLI suite、
uninstall / reinstall / uninstall と foreign files 保持、stable lock の device / inode 不変を確認する。
友人端末でもまず synthetic data を使い、browser data を共有しない。
