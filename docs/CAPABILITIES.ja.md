# Backend capability matrix

この表は実装対象の区分。実機観測の結果・version は `VALIDATION.ja.md` に記録する。

| 機能 | Firefox offline | Firefox managed live | Chrome managed live | Chrome offline |
|---|---|---|---|---|
| Profile の明示選択 | 対象 | Managed instance | Managed instance | 明示 directory |
| 保存済み tab/URL | LZ4 session snapshot | BiDi browsing context | CDP targets | 未対応 |
| Cookie | SQLite + lock fallback | BiDi storage | CDP | Private DB+WAL / plaintext・v11 |
| Memory-only Cookie | 取得不可を明示 | Protocol が返す範囲 | Protocol が返す範囲 | 未対応 |
| Browser launch/stop | 対象外 | 専用 profile | 専用 profile | 対象外 |
| Backend 診断 | Schema/source | 接続・version | 接続・version | Schema / OS provider / lock |
| Authenticated request | なし | なし | なし | なし |
| DOM/storage/header 収集 | なし | なし | なし | なし |

Chrome offline の抽出は private DB+WAL snapshot。元 profile を SQLite で開かず、
SHM を作成・更新しない。Hot rollback journal や不安定なコピーは拒否する。
Doctor の schema/counts は in-memory metadata probe のみで、
WAL/rollback 状態では defer する（抽出の snapshot 能力とは区別する）。

通常の OS API から既存の Chrome 項目を取得できた場合だけ `v11` を復号する。
Secret Service と KWallet5/6 を実装。Doctor は鍵を取得せず、
unlock 状態と認可未確認を区別する。実抽出は KWallet caller `bsess` を使用する。
鍵をファイルや出力へ export せず、アプリ所有の鍵 buffer は使用後に消去する。
GIO や OS service 内部のコピー消去までは保証しない。

Cipher/派生方式は Chrome 158 の source revision に固定して照合した。
Schema 10..24 を許容し、24 は host SHA-256 を検証する。
10..23 は digest がないことを明示し、10未満の旧 boolean 列名は未対応とする。
CBC は authenticated encryption ではなく、この digest も改ざん検知保証ではない。
`v10`/basic/空鍵、portal、未知 schema/cipher は未対応。
Key storage の欠落・lock・拒否を区別し、ブラウザ保護や debugging 制限の回避へ切り替えない。

すべての Cookie は request eligibility / server session validity が未検証の候補。
同名 Cookie、container、partition は保持し、未知の値は JSON null で表す。
追加依頼の local fixture での session 復元・認証済み操作検証はテスト harness に限定する。
CLI の個々の抽出結果を server 検証済みへ変更するものではない。
方式と再現は [Chrome offline](CHROME_OFFLINE.ja.md) を参照する。
