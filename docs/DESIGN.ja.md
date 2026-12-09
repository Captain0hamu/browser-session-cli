# 設計案

Status: planning only / executable proposal: `bsess`

## 1. 目的と境界

ユーザーが指定したローカルブラウザの profile/tab/URL/context について、
Cookie と認証情報の関連候補を調査する native C17 CLI を作る。
ブラウザを起動・終了する基盤と live backend を設け、採用された制御機能を追加できる構造にする。

既存の `firefox-local` は「ローカル保存ファイルから読む」方式の参考にするが、
動作や性能が完全に正しい reference implementation としては扱わない。
新 repo へ実データや旧ツールを自動コピーしない。

### session という語の区別

1. **Browser state**: ウィンドウ、タブ、履歴位置、browser context。
2. **Web session**: session ID、認証 token、関連 Cookie、CSRF 情報。
3. **Session-only Cookie**: 永続期限を持つ Cookie と異なる lifetime 分類。

`-s` は 2 の出力モデルを選択する。3 の lifetime filter ではない。

## 2. CLI の軸

### 範囲と出力モデルは独立

| オプション | 意味 |
|---|---|
| `-f`, `--fetch` | 認証・session・CSRF に関係しそうな候補だけを抽出 |
| `-a`, `--all` | 現在指定している scope 内の選択対象をすべて表示 |
| `-c`, `--cookie` | Cookie records |
| `-s`, `--session` | 関連情報の candidate bundle と判定根拠 |
| `-b`, `--browser` | `firefox` / `chrome` |
| `--profile` | Profile ID または path。曖昧な場合は自動選択しない |
| `--tab` | 選択した browser/profile 内の tab reference |
| `--url` | 対象 URL。live tab を選ぶ場合はその URL との不一致を検査 |
| `--context` | Container / browser context の指定 |
| `--top-level-site` | Partition/SameSite の判定材料。取得できない場合に補う任意指定 |
| `--instance` | 管理下の live browser instance の明示指定 |
| `--backend` | `auto` / `offline` / `live` |
| `--format` | `text` / `json` / `ndjson` |
| `--redact` | 値を伏せて metadata と判定根拠だけ表示 |
| `--output` | 新規ファイルに安全に保存。既存ファイルを暗黙に上書きしない |

`-f` と `-a` は排他。指定漏れで大量の秘密値を出さないように、
抽出時はどちらかを明示する。`-c` と `-s` は併用可能で、省略時は `-s`。
引数なしは help を表示し、ブラウザを自動走査しない。
値を抽出する操作は browser と、少なくとも tab または URL の指定を必須とする。
Tab と URL を併記した場合、URL は対象の一致検査にも使う。
Scope を解決できなければ error にし、`-a` だけで profile 全体へ範囲を広げない。

`fetch` はデータ抽出の名前。HTTP 送信、token refresh、認証の試行はしない。
将来の HTTP 実行は、採用された場合でも独立した `request` コマンドにする。
抽出はブラウザを暗黙に起動しない。Live は明示した接続先または管理下 instance に限る。
`browser launch` と通常の UI ログインでは、ブラウザ自身の通信が発生し得る。
「fetch が HTTP 操作ではない」と「実行中ブラウザが通信しない」は同義ではない。

### 組み合わせの意味

| 指定 | 出力 |
|---|---|
| `-s -f` | 通常の session に関連しそうな最小候補セットと根拠 |
| `-c -f` | その候補セットに関係する Cookie records |
| `-c -a` | scope 内の全 Cookie records。sid も通常の Cookie として含む |
| `-s -a` | 全 candidate bundles と未分類対象の詳細。必要性を断定しない |
| `-c -s -a` | Cookie の全件表示と session 分析を併記 |

「全件」は、保存済み Cookie backend ならその backend から取得できた全件。
メモリ・DOM・localStorage・HTTP header まで取得したという意味にはしない。
出力には、取得元・含まれないデータ・フィルター条件を明示する。

### 将来の使用例（未実装）

```text
bsess profiles -b firefox
bsess tabs -b firefox --profile <profile-id>
bsess -b firefox --profile <profile-id> --tab <tab-ref> -s -f
bsess -b firefox --profile <profile-id> --tab <tab-ref> -c -s -a
bsess -b chrome --profile <managed-profile-id> --tab <tab-ref> -s -f --backend live
bsess doctor -b chrome
bsess completion bash
bsess browser launch chrome --temporary
bsess browser stop --instance <owned-instance-id>
```

短縮形の結合 `-sf` / `-ac` も通常の option parser として検証する。
`--` 以降をどう扱うか、長短オプションの混在、重複指定、invalid enum の挙動を統一する。

## 3. Scope と一貫したデータモデル

共通 record は少なくとも以下を持つ。

- Browser / backend / profile / context / source version。
- URL、取得時刻、snapshot generation、stale/live の区別。
- Top-level site と、その情報が取得済み／指定済み／不明であること。
- Cookie name/value/domain/host-only/path/expiry/Secure/HttpOnly/SameSite。
- Session-only / persistent / unknown の lifetime。
- Container ID と partition key を含む origin attributes の損失のない表現。
- 認証・refresh・ID token・CSRF・未分類という role。
- Rule ID、出典、判定根拠、欠けている要素、server validation の有無。
- 各項目の取得済み／未対応／拒否／欠損の状態。

SQLite に存在しない field を `false` や空文字で捏造しない。
同名 Cookie の domain/path/context 差を保持し、単純な dictionary に潰さない。
Candidate bundle は「必要十分な認証セット」ではない。
Refresh token、ID token、access token を同じ用途として扱わない。
Partition key と top-level site が合うことを確認できない Cookie は、
他の partition の値と混ぜず `applicability=unknown` の候補として残す。
SameSite の送信判断には navigation/subresource、method、site 関係等も必要なので、
URL/context だけで HTTP header の正当性を確定しない。
Live backend が実際の文脈を返せる場合も、取得できた情報と推定を区別する。

Tab は backend 内で意味のある ID として表現する。
Offline の window/tab index は snapshot generation とセットにし、
再取得時に URL/context が変わったら別タブへの誤適用を検出する。
Offline で live control ができるふりをしない。

## 4. Backend 分離

```text
CLI parser / command registry
          |
Scope resolver + capability negotiation
          |
     Browser adapter
      /           \
offline files     managed live connection
      \           /
       Normalized records
          |
Rules -> candidate bundles
          |
text / JSON / NDJSON / completion metadata
```

### Firefox offline

- Profile registry と各 Firefox build の保存形式を確認してから読む。
- `mozLz40` / LZ4 session data、履歴 index、partial write、fallback を扱う。
- Cookie DB schema を検出し、必要 field が欠けたら明確に失敗する。
- DB+WAL を一組として扱う。元 DB に対する書き込みや lock file の削除はしない。
- 通常の SQLite read transaction が使える場合と、exclusive lock でコピーが必要な場合を分ける。
- 私有 snapshot は 0700/0600、前後の file identity/size/timestamp を検査する。
- `quick_check` は構造検査であり、atomic snapshot や最新性の証明と混同しない。
- Hot rollback journal、checkpoint 競合、更新継続、部分コピーを扱い、不安定なら失敗する。
- `immutable=1` を live DB に適用して WAL/lock 問題を隠さない。
- SQL は parameter binding、domain/path/context に絞った取得とする。
- Memory-only Cookie の取得漏れを「存在しない」と断定しない。

### Firefox live

WebDriver BiDi 等の公開された interface を候補とし、
実際の browser build・設定・protocol capabilities を測定して対応範囲を決める。
既存 Firefox へ何の設定もなく接続できるとは仮定しない。
Managed instance と手動設定済み instance の attach を区別する。
未対応 capability は backend 固有の error として出す。

### Chrome live と Nix 一時利用

- 対象は Google Chrome。Chromium へ黙って置換しない。
- 実装時に Nixpkgs を `flake.lock` で固定し、実際の package attribute と binary を確認。
- Google Chrome の unfree 許可はこの開発用途だけに明示し、system configuration を変更しない。
- `nix run` / `nix develop` から managed Chrome を利用できるようにする。
- 専用の一時 user data directory、最小限の debugging interface、明示した instance を使う。
- 可能なら inherited pipe、port 方式なら loopback と動的 port を使う。
- Debugging 接続先を外部へ公開せず、別ユーザーからのアクセスも権限設計で検討する。
- CDP version/capability を確認し、URL/context に合う取得 method を選ぶ。
- 初回のログインは通常のブラウザ UI でユーザーが行う。
- 一時 profile は終了後に破棄されるため、次回はログイン状態が消えることを明示。
- 保存を選ぶ場合は別の明示的な managed profile とし、temp と混同しない。
- 自分が起動した process tree だけ停止する。他の Chrome/Firefox を一括 kill しない。
- Nix の一時利用は「system/profile に常設しない」意味。Nix store の即時消去を約束しない。

Chrome 136 以降の公式方針では、通常の default data directory で remote debugging
switch を使う方法は制限されている。専用 user data directory を採用する理由はこれも含む。

https://developer.chrome.com/blog/remote-debugging-port

### Chrome offline

Profile、Cookie DB schema、暗号化、OS key storage の違いを先に検出する。
Firefox と同じ平文 SQLite と仮定しない。Linux の Secret Service 等の通常の
ユーザー認証経路が利用できるか確認し、未対応・ロック中ならその状態を返す。
Key の抽出や browser 保護の回避を fallback として実装しない。
最初の Chrome 機能は managed live backend を優先し、offline を偽装対応しない。

## 5. Rule database

普遍的な「この pair があればログインできる」という DB は前提にしない。
必須部分は framework defaults と cookie-name heuristics を分離する。
Site-scoped な追加設定は候補 G を採用した場合に実装し、基礎 rule schema と混同しない。

- Schema version / revision / sources / verified-against を持つ。
- G を採用した場合、generic rule と URL/domain-scoped user rule の優先順位を明示する。
- Cookie 名は設定変更可能なので、framework 検出も candidate と表示する。
- Rule はデータとして読み、任意の shell command や code を実行しない。
- Unknown cookie は残し、勝手に auth_token 等へ名前を置換しない。
- Numbered chunks は scope ごとに扱い、欠け・重複・base cookie との競合を検出する。
- 結合を実装する場合も、検証可能な形式に限り、元 records を保持する。
- CSRF は endpoint、DOM、header、cookie の方式が異なるため、汎用 header を捏造しない。
- 値の形だけで JWT の署名有効性や bearer token としての利用可否を断定しない。

Cookie 分類 DB は参考になるが、認証の必要十分条件を提供するものではない。
https://github.com/jkwakman/Open-Cookie-Database

## 6. Native C と性能

提案 toolchain は C17、CMake、Ninja、GCC/Clang、pkg-config、Nix dev shell。
SQLite3、liblz4、JSON library、HTTP/WebSocket library を
実際の Nixpkgs と利用する protocol に基づいて最小限選び、version を固定する。

単に Python を C に書き直すだけでは十分ではない。
旧ツールも SQLite 部分は native library で、コピー IO が支配的なら C 化の効果は限られる。

計測を以下に分解する。

1. Profile / scope resolution。
2. Session read + LZ4 decode + JSON parse。
3. DB/WAL copy + consistency checks。
4. SQLite query。
5. Live backend connection と protocol round trips。
6. Classification と rendering。

同じ synthetic fixture と出力条件で cold/warm、wall/CPU、peak RSS、
read bytes、copy bytes、p50/p95 を比較する。実データを benchmark artifact にしない。
実装前に「何倍速い」と約束しない。

まず SQL の絞り込み、不要な再 copy/parse/connection の除去、allocation 削減、
bounded streaming output を検討する。キャッシュは profile/context/generation/file identity
で失効し、token 値を恒久保存しない。長時間 daemon は採用されるまで必須にしない。

C の parser、integer overflow、size conversion、所有権、resource cleanup、
timeout、cancel、partial IO、UTF-8、terminal escape、signal handling をテストする。
ASan/UBSan、malformed input、concurrent writers、large fixtures、FD leak も対象にする。
Signal handler 内で unsafe な cleanup 処理を直接実行しない。

## 7. Shell completion

- Bash/Zsh/Fish を同じ command/option registry から生成する設計。
- Short/long options、subcommands、browser/backend/format 等の enum を補完する。
- Profile/tab は秘密値を含まない local metadata/cache からだけ補完する。
- 補完のために Cookie DB を読んだり、Chrome を起動したり、HTTP 送信しない。
- Token、Cookie 値、private URL を候補や shell history に書き出さない。
- スペース、引用符、Unicode、`--flag=value`、`--` を扱う。
- 最初に実機の Bash で検証し、Zsh/Fish は利用可能な環境で個別に検証する。
- `source <(bsess completion bash)` は将来の利用例で、現時点では未実装。

## 8. 出力・秘密情報・エラー

- Text は端末向け、JSON/NDJSON は schema version を持つ machine interface。
- stdout は data、stderr は診断。JSON へ進捗文字列を混ぜない。
- `-f/-a` はユーザーが対象値の抽出を明示する操作。無指定で秘密値を出さない。
- `--redact` は URL query/fragment、Cookie/token、profile 内の private data を含めて設計する。
- `--output` は 0600、新規作成を基本とし、symlink や上書きを扱う。
- 値を argv、通常ログ、completion cache、crash report、Git に保存しない。
- `.gitignore` は補助であり、既追跡ファイルや任意名のログを保護しない。
  公開・push 前は作業 tree だけでなく公開対象 commit history も確認する。
- 端末制御文字は escape し、省略する場合は省略であることと raw 出力方法を明示する。
- 0件、source 不在、backend 未対応、アクセス拒否、競合、入力誤りを区別する。
- Exit code の一覧を実装前に決め、同じカテゴリで一貫させる。

## 9. 実装の段階

1. 実環境の browser/toolchain/protocol 確認、CLI spec と fixtures/test plan を固定。
2. C core、Firefox offline、rules、全出力 mode、Bash completion、unit/integration tests。
3. Nix-managed Chrome、CDP live、通常の UI ログイン後の読み取りと lifecycle。
4. Firefox live の実機 capability を実装し、未対応との差を明示。
5. 実測による性能調整と、採用済みの追加機能。

各段階は単独で検証可能にする。API が足りない箇所を TODO の成功表示で埋めない。
全体完了は Firefox/Chrome の対象機能が end-to-end で動いたときだけ宣言する。
基本的な synthetic fixtures と local integration smoke は必須。
候補 C の採用は、これを複数の認証方式・操作 preview を持つ fixture site に拡張する意味。

## 10. この設計時点で未検証のもの

- C の build と performance。
- Chrome の導入、起動、接続、認証済み context の取得。
- Firefox live の実 build capabilities。
- Shell completion の実装。
- 実サイトの認証成立や server 操作。
- Nix flake と依存 version（実装開始時に実データで固定する）。

文書の存在を runtime の検証結果として扱わない。
