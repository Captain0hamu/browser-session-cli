# Benchmark

環境・数値・測定上の制約は [検証記録](VALIDATION.ja.md#性能) を参照。

```bash
nix develop -c bash -c '
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build
  python3 tests/benchmark.py build/bsess --rows 10000 --rounds 20
'
```

Driver は Python だが、測定する処理本体は C の `bsess` executable。
Source は一時的な synthetic SQLite fixture で、実ユーザーの profile は参照しない。
Process ごとの wall time、`wait4` の CPU/peak RSS/IO counters、
native の stage timing を出力する。

`--python-reference PATH` は既存 reference を変更せず同じ fixture に対して実行する。
出力形式・snapshot strategy の差を表示し、言語だけによる speedup と混同しない。
より大きい fixture は `--rows`、測定回数は `--rounds` で明示する。

0.2.0 でも同じ synthetic Firefox 条件を再測定し、warm median 20.74 ms を観測した。
0.1.0 の reference/native 約4.68倍という記録を、現行版や他端末の速度として流用しない。
Chrome key storage と private-copy の計測、端末間比較は別途必要。
