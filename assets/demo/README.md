# 合成データによる実 TUI デモ

![合成 Firefox のタブを選択し、伏せ字の session 候補を表示、戻る・ヘルプを操作する実 TUI 録画](tui.gif)

`tui.gif` は実際の `seshpeek tui` に PTY 経由でキーを送り、その ANSI 出力を
pyte で解釈して Pillow で描画したもの。UI のモックや架空の抽出結果ではない。
公開用 artifact のみを置き、生成器・tests は verification checkout に分離している。

## 実測した対象

- 2026-12-12、Linux/NixOS x86_64、native C17 Release build。
- Source: `a7f2273fc6704e5faa184e59f4cbcd1e77fb74e0`、実行結果 `seshpeek 0.4.1`。
  今後の統合 UI、公開 v0.5.0、別 OS の映像ではない。
- Generator/tests: verification commit `ab3f638` の `tools/demo.py` / `tests/test_demo.py`。
- nixpkgs: `e713fda5ec9fad59317d86214b1ee646a11896ea`（source の flake.lock）。
  Python 3.14.10 / pyte 0.8.2 / Pillow 13.0.0 / DejaVu Sans Mono 2.37。
- 106 列 × 32 行、1096 × 708 pixels、11 frames、15.2 秒でループ。
  フォントファイル、binary、GIF、生成器、承認済み合成 payload、各 screen と
  PTY bytes の SHA-256 は [`tui.json`](tui.json) に記録。
- `j` → `k` → Enter → `j` → Enter → `j` × 26 → `h` → `h` → `?` → `?` → `q`。
  最終 `q` は録画後の終了確認。各 frame は固定 sleep ではなく画面の完了条件で取得し、
  再生時の滞在時間は JSON に固定している。

タブ・Cookie は一時領域に新規作成した SQLite / mozLZ4 fixture のみ。
URL は `studio.test` / `docs.test` / `shop.test`、値は `DUMMY-*` / `TEST-*`。
HOME / XDG / TMPDIR は使い捨て領域、desktop environment は引き継がず、
`--profile` と `--redact` を常に指定する。実 profile の指定オプションはない。
HTTP、browser 起動、実 profile の検査、認証成功の検証は行っていない。
これは OS の強制隔離機構を提供するものではなく、合成データ専用の offline 操作である。
デモ実行時も `b` による profile 探索先は使い捨て HOME/XDG に限定される。

初期 CLI の合成 tab 一致、PTY 内に全 dummy 値がないこと、伏せ字の `sessionid`、
正常終了と terminal attributes の復元を生成時に確認する。
verification の `test_demo.py` は実 PTY/GIF、interactive の `q` / SIGTERM 終了を含む
5 tests が成功した。raw PTY bytes や一時 profile は公開・保存しない。

## 再生成

Source checkout の root で実行する。`TOOLS` は上記 verification checkout の絶対パス。
binary は自分でこの source から build する。既存の browser profile は一切不要。

```sh
TOOLS=/absolute/path/to/verification-checkout
nix develop --command cmake -S . -B /tmp/opencode/demo-build -G Ninja -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
nix develop --command cmake --build /tmp/opencode/demo-build

FONT_ROOT=$(nix build --no-link --print-out-paths --impure --expr '(builtins.getFlake (toString ./.)).inputs.nixpkgs.legacyPackages.${builtins.currentSystem}.dejavu_fonts')
nix shell --impure --expr 'let pkgs = import (builtins.getFlake (toString ./.)).inputs.nixpkgs {}; in pkgs.python3.withPackages (p: [p.pyte p.pillow])' --command \
  python3 "$TOOLS/tools/demo.py" --binary /tmp/opencode/demo-build/seshpeek \
  --font "$FONT_ROOT/share/fonts/truetype/DejaVuSansMono.ttf" --output "$PWD/assets/demo/tui.gif"

nix shell --impure --expr 'let pkgs = import (builtins.getFlake (toString ./.)).inputs.nixpkgs {}; in pkgs.python3.withPackages (p: [p.pyte p.pillow])' --command \
  env DEMO_BINARY=/tmp/opencode/demo-build/seshpeek DEMO_FONT="$FONT_ROOT/share/fonts/truetype/DejaVuSansMono.ttf" \
  python3 -m unittest discover -s "$TOOLS/tests" -p test_demo.py -v
```

Pillow / pyte は開発用だけで、native binary の runtime 依存ではない。
別の binary/UI ではキーの完了条件や scroll 量の更新が必要になる場合がある。
画面には実測 timing / process usage が含まれるため、同じ fixture / 操作を再現しても
GIF や PTY hash が毎回一致するという意味での bit-for-bit 再現性は主張しない。

## 手元で操作する

```sh
python3 "$TOOLS/tools/demo.py" --binary /tmp/opencode/demo-build/seshpeek --run
```

こちらは Python 標準 library のみ。終了・捕捉可能な signal で自分の子 process を回収し、
一時 fixture を削除する。録画には `--output /absolute/path/to/tui.gif` を使う。
`--run` と `--output` は同時指定できない。
