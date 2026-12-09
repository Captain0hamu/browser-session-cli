# Backend capability matrix

この表は実装対象の区分。実機観測の結果・version は `VALIDATION.ja.md` に記録する。

| 機能 | Firefox offline | Firefox managed live | Chrome managed live | Chrome offline |
|---|---|---|---|---|
| Profile の明示選択 | 対象 | Managed instance | Managed instance | 診断のみ |
| 保存済み tab/URL | LZ4 session snapshot | BiDi browsing context | CDP targets | 未対応 |
| Cookie | SQLite + lock fallback | BiDi storage | CDP | 暗号化 provider 未対応 |
| Memory-only Cookie | 取得不可を明示 | Protocol が返す範囲 | Protocol が返す範囲 | 未対応 |
| Browser launch/stop | 対象外 | 専用 profile | 専用 profile | 対象外 |
| Backend 診断 | Schema/source | 接続・version | 接続・version | 未対応理由 |
| Authenticated request | なし | なし | なし | なし |
| DOM/storage/header 収集 | なし | なし | なし | なし |

Offline Chrome の診断は schema/counts の in-memory snapshot のみ。
WAL/rollback の合成 provider はないため、その状態では診断を defer する。
元 profile を SQLite で開かず、SHM を作成・更新しない。
Offline Chrome は平文 SQLite と決め打ちしない。
OS key storage の通常の認証経路を実装していない場合は capability error とし、
key 抽出や remote debugging 制限回避へ切り替えない。

すべての Cookie は request eligibility / server session validity が未検証の候補。
同名 Cookie、container、partition は保持し、未知の値は JSON null で表す。
