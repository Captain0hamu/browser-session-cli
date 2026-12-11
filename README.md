# seshpeek 検証・配布ツール

0.4.x アプリケーションとは別の検証 checkout です。runtime のソース・リリース情報は保持しません。
この root に対する `cmake -S .` ではなく、外部 source を指定します。[MIT License](LICENSE)。

## 2 roots と exact SHA

アプリケーションと検証ツールを、それぞれ指定済みの **40 桁 commit SHA** で別々に checkout してください。
両方とも未追跡ファイルを含め clean である必要があります。以下のパス・SHA は実際の固定入力に置換します。

```sh
export SESHPEEK_SOURCE_DIR=/absolute/path/to/application
export VERIFICATION_DIR=/absolute/path/to/verification
export SOURCE_SHA=APPLICATION_COMMIT_SHA40
export VERIFICATION_SHA=VERIFICATION_COMMIT_SHA40
export BUILD_DIR=/absolute/path/outside-both-checkouts/tests
```

`source/verification.json` があれば検証 SHA の一致も確認します。ビルド・証跡は両 root の外に置きます。
`interface.json` が分離インターフェースを定義し、CMake には `BSESS_VERIFICATION_DIR` で検証 root を渡します。

## tests / native

Nix（flakes 有効）を使う例です。`#tests` は検証依存を提供する開発環境です。

```sh
nix develop "$VERIFICATION_DIR#tests" -c python3 "$VERIFICATION_DIR/tools/verify-source.py" \
  --source "$SESHPEEK_SOURCE_DIR" --source-sha "$SOURCE_SHA" \
  --verification-sha "$VERIFICATION_SHA" --build "$BUILD_DIR" --mode tests
```

`tests` は installer を build 内に生成し、外部 source のビルドと CTest を実行します。
`--sanitize` で ASan/UBSan、`--mode native` でテストなしのビルド、`--mode check` で入力検査のみ。
異なる mode / SHA / sanitizer 設定には別の build directory を使います。
結果と両 commit は `BUILD_DIR/verification-evidence.json` に記録されます。

## portable / export

```sh
PACKAGE=$(sh "$VERIFICATION_DIR/tools/build-portable.sh" --source "$SESHPEEK_SOURCE_DIR")
nix develop "$VERIFICATION_DIR#tests" -c python3 "$VERIFICATION_DIR/tools/export-portable.py" \
  "$PACKAGE" /absolute/path/outside-both-checkouts/materials --archive
```

portable は clean な両 checkout の commit を固定して Nix ビルドします。
export は実際の derivation 入力から `source/application` と `source/verification` を収録し、
`build/provenance.json`、`SHA256SUMS`、2 roots の再ビルド手順 `build/rebuild.sh` を出力します。
通常の source 側 runtime ビルドにはこの checkout や Python は不要です。
配布材料では共通 lock と異なる nixpkgs override を拒否します。
コピーした2 roots の再ビルドは可能ですが、Git revision がないため再 export は拒否します。

## workflow

`.github/workflows/verify-source.yml` は reusable workflow です。呼出側では workflow 自体も検証 commit に固定し、
`source_repository`、`source_sha`、`verification_sha` に repository と同じ exact SHA ペアを渡します。
CI は `source/` と `verification/` に分離して checkout し、テスト・配布証跡に両 SHA を記録します。
リリース準備は `prepare_release: true`、公開処理は別の `publish-assets.yml` が担当します。
branch tip をジョブごとに解決し直さず、既存 tag / release は変更しません。
