この repo に、Firefox と Google Chrome の browser session を CLI から調査・制御する
native C ツールを end-to-end で実装してください。
この文書は、実装を依頼する時点で OpenCode の /goal に貼るための本文です。
この repo 内で単独の入力として使い、過去のチャット履歴は必要としません。

## 最初に読むもの

- AGENTS.md
- docs/DESIGN.ja.md
- docs/FEATURES.ja.md
- このプロンプト末尾の「採用した追加機能」

repo は現時点では設計文書だけです。既存のビルドや動作確認があると仮定しないでください。
現在のファイルと git status を調べ、他の作業を壊さずに進めてください。

## 成果物と対象

- 実行ファイル名は bsess。
- 実装言語は C17。主処理を Python/C++/Node の wrapper に置き換えない。
- 対象は Linux/NixOS x86_64、Firefox、実際の Google Chrome。
- CMake/Ninja と Nix dev shell、再現できる build/test/install 手順を用意する。
- Nixpkgs と依存は実装環境で確認して flake.lock 等に固定する。version を捏造しない。
- Browser/build/protocol/schema の対応状況を実行時に検出し、未対応を成功扱いしない。
- 既存の firefox-local や NixOS 設定は別途の明示指示なしに変更しない。
- README、CLI reference、backend capability matrix、tests、completion、benchmark を揃える。
- コードコメント・CLI 文字列は English、設計・利用説明は自然な日本語にする。

## 必須 CLI

抽出範囲:
- -f / --fetch: 普段の session に関連しそうな認証・CSRF 情報の候補だけ。
- -a / --all: 指定した URL/tab/context 内で、選択した source が取得できる全対象。
- -f と -a は排他。秘密値を抽出する操作ではどちらかを明示する。
- fetch は情報抽出であって HTTP リクエスト送信ではない。

出力モデル:
- -c / --cookie: Cookie records。sid も Cookie として存在するなら含む。
- -s / --session: 関連候補の bundle、判定根拠、不足情報。
- -c と -s は併用可能。省略時は -s。
- -s は session-only Cookie の lifetime filter ではない。
- -sf / -ac 等の結合短縮形も含め、通常の option parser として扱う。
- 引数なしは help。全サイト・全 profile を暗黙に走査しない。

対象指定と出力:
- -b / --browser firefox|chrome
- --profile、--tab、--url、--context、--top-level-site、--instance、--backend auto|offline|live
- --format text|json|ndjson、--redact、--output
- profiles、tabs、doctor、completion、browser launch/stop の command 群。
- Profile/tab/URL の曖昧さや不一致は検出する。別タブに黙って切り替えない。
- 値の抽出は browser と tab または URL を必須とし、scope 不足時は error にする。
- -a だけで profile 全体や全サイトへ範囲を拡大しない。
- Offline tab index には snapshot generation を関連付ける。
- --all は cross-site/cross-profile 全件取得を意味しない。
- stdout は data、stderr は診断、exit code はカテゴリごとに一定にする。
- 抽出からブラウザを暗黙に起動しない。Live は管理下または明示した instance に接続する。
- browser launch と UI ログインがブラウザ自身の通信を伴うことは別途明示する。
- Text/JSON の両方で、取得 source、stale/live、対応外、0件、不足条件を表現する。

## Browser backend

共通 C core と browser/backend adapter を分離し、capability を宣言する。

Firefox offline:
- Profile registry、mozLz40/LZ4、session JSON、履歴 index、Cookie SQLite を確認して実装。
- Cookie schema と origin attributes を確認し、unknown を false/空値に捏造しない。
- Direct read と exclusive lock 時の取得を区別する。
- コピーする場合は DB+WAL を扱い、変更検出、rollback journal、partial IO、
  private temp permissions、cleanup を実装する。
- 元 DB と lock file は変更・削除しない。
- quick_check と前後 stat の比較を atomic snapshot の保証と誤記しない。
- Memory-only Cookie が取得できない場合は、その限界を出力する。

Firefox live:
- 公開されている WebDriver BiDi 等の interface を実 browser build で検証して利用する。
- 既存ブラウザへ無設定で attach できると仮定しない。
- Managed instance と既に設定済みの instance を区別する。
- 未対応 capability と手動設定が必要な箇所を明示する。

Google Chrome:
- Chromium へ黙って置き換えず、Nix から Google Chrome を一時利用する。
- 実際の package attribute/binary と unfree 許可方法を確認する。
- system 設定や永続 user package profile を変更しない。
- 専用 user data directory と管理下の debugging 接続を使用する。
- Pipe を優先検討し、port なら loopback/動的 port とする。
- Nix store の即時削除まで「一時利用」の意味に含めない。
- 初回ログインは通常のブラウザ UI。temporary profile の終了でログイン状態が消えると説明する。
- 保存型 profile はユーザーの明示選択にする。
- CDP version/capability と context/URL scope を確認して Cookie 等を取得する。
- default profile の暗号化や remote debugging 制限を回避する fallback は作らない。
- Offline Chrome は暗号化/OS key storage/schema の違いを検出し、
  通常のユーザー認証経路が使えない場合は未対応・ロック状態として返す。
- 自分が起動した process tree 以外は停止しない。

## Session 判定とデータ

- 必須部分は framework default names と generic heuristics を区別する。
- Site-specific rule の優先順位や rule test は追加候補 G を採用した場合に実装する。
- sid/sessionid/auth_token/access_token/refresh_token/CSRF 等の候補を根拠付きで扱う。
- Cookie 名の一致だけで「操作可能」「ログイン済み」「必要十分な pair」と断定しない。
- Rule schema/version/revision/source を持ち、実装資料を確認した値だけ登録する。
- Cookie の domain/path/expiry/Secure/HttpOnly/SameSite/lifetime/container/partition を保持する。
- 同名 Cookie を潰さない。異なる context を混ぜない。
- Partition/top-level-site が不明なら applicability=unknown とし、
  SameSite の送信判断を URL だけで確定しない。取得した事実と推定を分ける。
- Chunked Cookie の欠け、重複、base cookie との競合を扱う。
- Refresh token や ID token を access token として自動利用しない。
- Cookie、DOM、browser storage、Authorization header を別 source とする。
- 未採用の source を --all に便乗して収集しない。
- 本体は抽出・分類であり、実サイトへの authenticated request や token refresh は、
  末尾で採用されていない限り実装しない。

## Shell completion

- Bash/Zsh/Fish の生成を同じ command/option 定義から行う構造にする。
- Short/long options、subcommands、browser/backend/format の enum を補完する。
- Profile/tab の動的補完は秘密値を持たない local metadata/cache だけを使う。
- 補完で Cookie DB を読む、ブラウザを起動する、HTTP を送ることは禁止する。
- Cookie/token 値と private URL を補完候補・history・cache に残さない。
- スペース、quoting、Unicode、--flag=value、-- を扱う。
- 現環境の Bash で実際に確認する。Zsh/Fish も利用できる test 環境を用意して個別に検証する。

## 性能と C の品質

- C 化だけを高速化の根拠にしない。旧ツールも SQLite 処理は native library を使っている。
- Profile 解決、LZ4/JSON、DB/WAL copy、SQLite query、live connection、分類、出力を個別計測する。
- 同じ synthetic fixture/条件で wall/CPU、peak RSS、IO、cold/warm、p50/p95 を測る。
- 実測を見て SQL、copy 回数、allocation、接続 round trip、streaming を改善する。
- 成果のない cache や daemon を先に追加しない。
- Cache は file identity/context/generation で失効し、秘密値を恒久保存しない。
- Size/integer overflow、malformed JSON/LZ4、partial IO、timeout、cancel、UTF-8、
  FD leak、resource lifetime、signal 時の後始末、terminal escape を扱う。
- ASan/UBSan と unit/integration tests を実行する。

## 秘密情報と public repo

- 実 browser profile、Cookie/token、個人 URL、HAR、認証済み request、秘密値ログは commit しない。
- Test/CI/benchmark は synthetic data と専用 local fixture を使う。
- 基本 fixtures と local integration smoke は必須。
  候補 C の採用は複数の認証方式と request preview を持つ拡張 fixture site を意味する。
- --output は原則 0600/new file。Symlink/既存 file の暗黙上書きを避ける。
- Logs/diagnostics は原則 redact。JSON 値出力と診断を混ぜない。
- Completion や debug 出力を通した漏えいも検証する。
- GitHub へ push する前に tracked files、diff、generated output、
  公開対象の commit history を確認する。.gitignore だけに依存しない。

## 進め方と完了条件

1. まず環境と repo を調べ、CLI semantics・backend capability・選定依存を短く記録する。
2. 通常の曖昧さは仮定を記載して進め、実装できる部分で確認待ちにしない。
3. Core/Firefox offline/CLI/tests を通し、Nix-managed Chrome と live backend へ進む。
4. Firefox live を実 build で検証する。
5. 最後に採用済み追加機能と実測による性能調整を仕上げる。
6. C build、tests、completion、local fixture、browser 実機確認を行い、失敗は修正する。
7. 接続・ログインが外部依存なら、必要操作と最短の再現コマンドを具体的に示す。
8. Written / built / tests passed / browser launched / target verified を分けて報告する。
9. Browser や protocol が使えない箇所を stub の成功表示で埋めない。
10. End-to-end の対象機能を観測するまで「完全動作」とは言わない。

追加機能については、以下の採用欄だけが要件です。
docs/FEATURES.ja.md に載っているだけの提案は勝手に実装しないでください。
採用欄が空なら必須要件だけ進めてください。
採用欄と必須仕様が矛盾する場合、置き換える仕様を特定して確認してください。

## 採用した追加機能（ここに追記）

この下はユーザーが編集する欄です。候補 ID、条件、成功基準を追記してください。

- 採用する機能:
- 対応する候補 ID（A〜J。自由追加でも可）:
- 期待する CLI:
- 対象 browser / backend / URL scope:
- 入力と出力:
- 成功条件:
- 優先順位:
- 今回は実装しないもの:

## その他の変更・制約（ここに追記）

- （必要に応じて追記）
