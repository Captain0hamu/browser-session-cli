# seshpeek への移行

更新: 2026-12-09。**P4 local 移行回帰と remote 改名は完了。最新 CI / release 公開は未確認。**
実測は [VALIDATION](VALIDATION.ja.md)、配布 gate は [DISTRIBUTION](DISTRIBUTION.ja.md) を参照する。

## 正式名と定義元

[release.json](../release.json) を名前・version・環境変数 prefix・runtime namespace・配布 target の定義元にする。

| 項目 | 方針 |
|---|---|
| 正式名 / executable | `seshpeek` |
| 旧 entrypoint | `bsess` を0.3.xの互換 entrypoint として保持し、同じ binary を実行 |
| Version | `0.3.0`。公開済みを意味しない |
| 新しい環境変数 prefix | `SESHPEEK_` |
| Runtime namespace | 意図的に `bsess` を継続 |
| Remote 現在地 | `Captain0hamu/seshpeek`。改名・既存 SSH による push を確認 |
| 旧 Remote | `Captain0hamu/browser-session-cli`。新 URL への301 redirect を確認 |

Repository ID `1489413273` は改名前後で保持された。
HTTPS OAuth の workflow write scope では push できなかったが、既存の SSH 認可で成功した。
この操作のための認証情報・鍵・認証設定の変更は行っていない。Tag / release 公開はまだ行っていない。

2026-12-09 の read-only 名称調査では、GitHub repository 完全名検索0件、PyPI/npm は404だった。
検索したサービス・時点での観測であり、名称の世界的な一意性・使用権・商標権を保証しない。

## CLI と scripts

新しい案内は `seshpeek tabs`、`seshpeek urls`、`seshpeek session https://example.test/` を使う。
0.3.xでは旧 `bsess`、flag-only / `extract`、既存 options を互換入口として保持する。
Machine output の `schema_version=1`、field / 型、exit categories は改名で変更しない。
旧 entrypoint からの起動でも新しい version / help は正式名を示す。同じ binary であり旧版を同梱しない。
互換入口の撤去は0.3.xの途中に暗黙で行わず、将来の変更時に別途案内する。

## 環境変数

対応する `SESHPEEK_*` を優先し、未設定の場合だけ旧 `BSESS_*` に fallback する。
新変数を明示した場合、不正値を旧変数で黙って置き換えない。CLI option の優先順位は維持する。
対象は patterns、browser / driver executable 等、従来の対応変数である。
例: `SESHPEEK_PATTERNS`、`SESHPEEK_FIREFOX_BINARY`、`SESHPEEK_GECKODRIVER_BINARY`、`SESHPEEK_CHROME_BINARY`。
`XDG_RUNTIME_DIR` / `TMPDIR` / `NO_COLOR` 等の標準変数は改名しない。

## Runtime と既存 data

0.3.xは `$XDG_RUNTIME_DIR/bsess`、または既存 policy の `$TMPDIR/bsess-UID`（未設定時 `/tmp`）を共有する。
Running managed instances、manifest、300秒の snapshot-bound short refs、ID-only completion cache を
改名だけで見失わないための意図的な互換判断であり、全てを新名 directory へ置換しない。
所有者・permissions・process identity・generation・期限の検証は引き続き必要で、共有は検証の省略ではない。
Browser の既存 user profiles / credentials を移動・rename・削除しない。
`include/bsess*.h` 等の内部名や過去の source paths も、利用者向け branding だけを理由に一括置換しない。

## KWallet の認可

Caller identity は正式名 `seshpeek` を使い、通常の新しいアプリとして OS の認可を受ける。
旧 `bsess` alias 経由でも caller は `seshpeek`。旧 caller の許可を借用・継承したとは扱わない。
ブラウザ側の `Chrome Keys` / `Chrome Safe Storage` はそのままにし、Chrome を名乗らない。
鍵の作成・自動 unlock・空鍵/basic fallback は追加しない。
実 KWallet daemon の認可 UI の確認と synthetic API tests は別であり、新名の認可成功を未実測で主張しない。

## 記録と公開の境界

過去の P1 / P2 / P3 検証にある `bsess`、version、commands、hash は当時の事実として維持する。
旧 artifact の成功・hash を新 `seshpeek` artifact の証拠に転記しない。
0.3.0の配布 material / relink の技術検証は完了した。
Installer 強化後の個別試験・native uninstall / reinstall は通過した。手順は [INSTALL](INSTALL.ja.md)。
以前の Release / ASan・UBSan 全13 suitesは成功したが、最新強化後の全 suite 再確認は実行中。
Remote rename / redirect と push は確認済み。最新 CI / tag / release 公開は別 gate。
Repository の実在・push 成功を、release asset の公開・取得成功と混同しない。
