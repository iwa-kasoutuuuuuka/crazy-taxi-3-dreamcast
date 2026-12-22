# 全体の比較検査
修正を1つ取り込むたびに、前の良い状態と同じかを1回の命令で調べる。エミュレーターは使わない。作成 2026-12-22。

```
bash tools/regress/run.sh            # src を基準と比べる。30行以内で OK / CHANGED / FAULT
bash tools/regress/accept.sh         # 直前の run.sh が見た状態を新しい基準にする
```
Git Bash でも WSL でもよい。順番は「取り込む → `run.sh` → 変化が狙い通りなら `accept.sh`」。

| 終わりの値 | 意味 | すること |
|---|---|---|
| 0 `OK` | 基準と同じ | なし |
| 1 `CHANGED` | 絵、動き、数が変わった | `build/regress/last/sheet.png`(前・後・差)と行の内容を見て、意図した変化なら `accept.sh` |
| 2 `FAULT` | 異常終了、メモリーの誤り、あふれ、漏れ、コンパイル失敗など | 直す。`accept.sh` は断る(`FORCE=1` で「既知」として受け入れる) |
| 3 | 検査できなかった | 表示を読む |

全部の項目は `build/regress/last/report.txt`。基準は `build/regress/ref`(その時のソースも `ref/src` に入る。`diff -r` で違いを見られる)、1つ前は `ref.prev`。

設定(前に付ける): `RUNS="ac menus x"` 一部だけ(`x` = クレイジーX全部。`accept.sh` には使えない)、`JOBS=4` 並列数、`NODC=1` Dreamcast用コンパイラーを省く、`KEEP=1` 全部の絵を `last/pics` へ、`TOL=150` 許す画素数。別の写しを調べる: `NAME=test bash tools/regress/run.sh 写しのsrc`。

## 時間
@TIME@

## 調べること
- **PC版**(ASan と UBSan つき、時計と順番が決まっていて毎回同じ結果): `tools/regress/runs.txt` の一覧。3都市を各30秒、クレイジーXの全ステージを12秒、付属リプレイ6本と自分の走りの再生、車15台、全メニュー画面と設定・記録・保存、時間切れと結果、手動の運転(ダッシュ、ホップ、後退、一時停止)
- 必ず異常とするもの: 異常終了、範囲外の読み書き、頂点バッファのあふれ、不正な頂点、解放済みや範囲外のテクスチャ、描画中の解放、RAM/VRAMの不足、街を出入りした後の増加(漏れ)、終わらない処理
- 基準と比べるもの: 頂点と三角形の数、頂点バッファ・RAM・VRAMの最悪値、読み込みの回数と量、描かれなかった部品、車の位置(1フレームごと)、遊びの流れ(客、時間、結果)、新しい警告文
- 絵: 決まった場面をPVRの描き方で描いて(`host/soft.c`)基準と比べる。150画素を超える差だけ報告。車の位置が先に変わった回の絵は `car elsewhere` と分けて数える
- **Dreamcast用コンパイル**: 失敗、新しい警告、プログラムの大きさ、16MBに収まるか(スレッドなどは見積もり)

ソースは最初に写す(写す間に変わったら写し直す)。検査中に変わったファイルは `the tree changed while this ran` に出る。それは今回の結果に入っていない。
データ(`build/data` など)も `tools/setup/build_disc.sh` の一覧から写し、変わったファイル名を出す。

## 分からないこと
- 速さ、描画の重さ、実機だけの不具合(整列、キャッシュ、割り込み、DMA)。`src/dc/` の `crash` `audio` `sound` `movie` `gdrom` `diag` はコンパイルだけで、動かさない
- 音、動画、振動。音のためのRAMも数に入らない
- SH-4 の `-ffast-math` で変わる計算。PCとは最後の桁が違う
- 決まった走り以外の場所、長時間の遊び(`tools/soak`)、元のゲームとの違い(`tools/look`)
- 変化が良いか悪いか。同じでないことだけが分かる。車の動きを変える修正では、その後の絵も数も変わる

## 直し方
- 走りを足す: `runs.txt` に1行。ボタン操作は `scripts/`(言葉は `host/script.h`、`shot 名前` で絵)。クレイジーXは `CX_STAGES` の数だけ自動で増える
- 新しいKOSの命令で「PC compiler」が失敗: `src/host/kos.h` か `src/host/host.c` に足せばここでも使われる。`host/host.c` は動きを決めるために置き換えているものだけ
- 新しいモジュール: `src/dc/viewer/Makefile` の `OBJS` から自動で入る。PCで作れないものは `build.sh` の除外に足す
- メニューの並びが変わると `scripts/menus.txt` が途中で止まり `script` の異常になる。合わせて直す

## 見つける力の確認
`tools/regress/selftest.sh`(WSL)が、基準のソースの写しに既知の故障を1つずつ入れて調べる。@SELF@
