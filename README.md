# browser-session-cli

Firefox と Google Chrome の browser session を CLI から調査・制御する、
Linux/NixOS 向け native C ツールの設計リポジトリです。

**現状は設計のみです。実装・ビルド・Chrome 起動・shell completion はまだありません。**
以下のコマンドはすべて将来の仕様案で、現在は実行できません。

## 設計の中心

- `-f / --fetch`: 通常の session に関連しそうな認証・CSRF 情報を候補として抽出。
  HTTP リクエストは送信しません。
- `-a / --all`: 指定した URL/tab/context に属する対象データを省略せず表示。
  全サイト・全プロファイルの一括走査を意味しません。
- `-c / --cookie`: Cookie record を出力。
- `-s / --session`: 認証情報の関連セット候補・根拠・不足情報を出力。
- Firefox の保存データと live browser backend を分離。
- Google Chrome は Nix 経由の一時利用。専用の user data directory で起動。
- Bash/Zsh/Fish の tab completion。最初の実機検証対象は Bash。
- C 化の前後で IO・SQLite・解析・接続の時間を分けて測定。

## 資料

| ファイル | 内容 |
|---|---|
| [設計](docs/DESIGN.ja.md) | CLI、backend、データモデル、性能・検証方針 |
| [追加機能候補](docs/FEATURES.ja.md) | 採用前の提案と追記用フォーム |
| [OpenCode 用 goal prompt](docs/GOAL_PROMPT.ja.md) | この repo 内で単独貼付して使う実装依頼文 |

## 次の実装を依頼する方法

1. `docs/FEATURES.ja.md` の提案から採用したいものを選びます。
2. `docs/GOAL_PROMPT.ja.md` 末尾の「採用した追加機能」に追記します。
3. この repo を作業ディレクトリとして OpenCode を開き、`/goal` の入力先へ
   **そのファイルの本文全体**を貼り付けます。

```bash
cd /path/to/browser-session-cli
cat docs/GOAL_PROMPT.ja.md
opencode .
```

`/goal` 自体の引数形式やファイル展開はここでは仮定していません。
通常の実装プロンプトとしても同じ本文を利用できます。

## 公開データ

この初期版には文書と `.gitignore` だけを含めています。
既存ツール、実 Cookie、token、プロファイル、個人の URL、認証情報は含めていません。
Public repository であることと OSS license の付与は別で、license は未選定です。
