# セキュリティ問題の報告

Cookie/token、browser profile、鍵、私的 URL/title、account identity、認証済み request/response、
秘密を含むログを GitHub issue・PR・この repository へ投稿しないでください。
`--redact` の利用後も、共有前に内容を手動で確認してください。

## 報告方法

GitHub の private vulnerability reporting が有効な場合は、repository の Security タブから非公開で報告してください。
非公開窓口が利用できない場合は、秘密や exploit の詳細を載せず、非公開の連絡方法の相談だけを通常 issue に投稿してください。
非公開受付が設定済み、特定の応答期限が保証される、と本書は主張しません。

最初の連絡には version、OS/arch、build method、影響する操作、synthetic data だけでの再現可否を記載してください。
再現 fixture は架空の profile / URL / Cookie 値にし、実 browser data の送付は不要です。
一般的な不具合も同じ秘密情報の非共有方針で報告してください。

## 対応範囲

現時点では0.3.0移行・公開準備中で、公開版の保守期間や署名済み release を約束するものではありません。
対応・未検証の環境は [移植性](docs/PORTABILITY.ja.md)、実測は [検証記録](docs/VALIDATION.ja.md) を参照してください。
本体は対象 scope の抽出を行い、候補の識別を server 上の認証成立とは扱いません。
