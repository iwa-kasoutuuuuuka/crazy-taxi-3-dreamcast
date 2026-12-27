# 移植のノウハウ / Know-how of the port

日本語と英語の併記。各節は、日本語、英語の順。直す時は両方を直す。 / Japanese and English side by side: in each section the Japanese comes first, then the English. When you change one, change the other.

作成 2026-12-25、追記 2026-12-27(完成版まで。18回の実機テストを経て、完成版は実機で「問題なし」)。Xbox版をDreamcastへ作り直す中で分かったことを、次に同じような作業をする人が使える形でまとめた。個々の数字と経緯は、各節のリンク先にある。

確かさの印:

| 印 | 意味 |
|---|---|
| **[実]** | この移植を動かした実機(GDEMU、VGA)で確かめた |
| **[他]** | ほかの作者が実機で測った値。こちらでは確かめていない |
| **[験]** | エミュレーター、PC版、元のコードとの比較で確かめた |
| **[読]** | KallistiOS や元のプログラムを読んで分かった |
| **[予]** | 計算モデルの予測 |

**English**

Written 2026-12-25, extended 2026-12-27 (up to the finished version: after 18 console test sets, the finished version ran on the console with "no problem"). What we learned while remaking the Xbox version for the Dreamcast, in a form that the next person doing similar work can use. Single figures and the history are behind the links in each section.

How sure we are:

| Mark | Meaning |
|---|---|
| **[HW]** | Confirmed on the console that ran this port (GDEMU, VGA) |
| **[Other]** | Measured on a console by other authors; not confirmed by us |
| **[Test]** | Confirmed with an emulator, the PC version, or a comparison with the original code |
| **[Read]** | Learned by reading KallistiOS or the original program |
| **[Model]** | Predicted by the timing model |

## 1. 先に知っておきたかった18のこと / 18 things we wish we had known first

1. **エミュレーターで動くことは、実機で起動する証拠にも、速い証拠にもならない。** 1回目のイメージは Flycast では動き、実機では起動しなかった [実]。
2. **最初の1日で、小さな物を実機で動かす。** 起動の問題は、ゲームを作り込む前に見つけた方が安い(3章)。
3. **元の機械語をPC上で動かして、移植したCと毎ステップ比べる。** 「それらしい動き」を目で合わせるより速く、確実だった(2章)。
4. **速さは、実機を模した計算モデルで見る。** そして実機の値で定数を直す。直す前の予測は、実機よりCPUで1.16倍、GPUで1.14倍甘かった [実] (4章)。
5. **大きな得は、見えない物を送らないことから来る。** 命令を縮めるのはその次(5章、6章)。
6. **ディスクの待ちは、転送量ではなく「命令の回数」と「遊んでいるドライブ」で決まる**(8章)。
7. **1つのデータには、それを使うプログラムと、そこから作った表がある。** 片方だけ替えると静かに壊れる。組であることを番号やハッシュで確かめる(11章)。
8. **比べる相手は「何も省かない絵」。** 前の版と比べると、両方で欠けている物は見つからない(10章)。
9. **検査の道具も間違える。** わざと壊した物を見つけられるかを試す(10章)。
10. **利用者に頼む操作は1つ、返してもらうのは写真1枚にする**(12章)。
11. **「直った」は、実機の答えが来てから言う。** それまでは「直したはず。実機では未確認」と書く。
12. **確かめた事実、推定、仮定を分けて書く。** 後で誤りと分かった記述の多くは、推定を事実のように書いた所だった。
13. **長く遊び続けた後を試す。** 1回目の街では起きず、何度か始め直した後にだけ起きる不具合がある。メモリーの断片化がその代表で、PC版の検査では見つからない(7章)。
14. **エラーの記録は、中身を最後まで読んでから判断する。** 「メモリー不足」の1件を害の無い物と見て「使ってよい」と伝え、後で取り消した。実際は、客が出ない回の印だった(12章)。
15. **エラーの印は、害があるかを実機で試してから直す。** 描画のエラー 0200 は何版もかけて減らしたが、最後に試すと、出ても絵は1画素も変わらなかった [実] (6章)。先に試していれば、急がずに済んだ。
16. **測る道具が、答えを1つずらすことがある。** 0200 の境を、1枚後の絵で数えて「192枚」と書き、後で170枚に直した。答えの分かっている場合を必ず混ぜる(4章)。
17. **「前より減った」は、2回測るまで言わない。** 488回が2回に減ったと伝えた後、同じイメージの2度目の計測は39回だった。遊び方で変わる数は、コマ数で割った割合で比べる(4章)。
18. **診断機能は、最初から「丸ごと外せる」形で作る。** 完成版で外す時、診断の中にゲームに必要な処理が混じっていた(13章)。

**English**

1. **Running in an emulator proves neither that the game starts on the console nor that it is fast.** Our first image ran in Flycast and did not start on the console [HW].
2. **Get something small running on the console on the first day.** Boot problems are cheaper to find before the game is built (chapter 3).
3. **Run the original machine code on the PC and compare the ported C with it at every step.** This was faster and more reliable than matching "plausible movement" by eye (chapter 2).
4. **Judge speed with a timing model of the console**, and correct its constants with measurements from the console. Before the correction, the real times were 1.16 times the predicted ones for the CPU and 1.14 times for the GPU [HW] (chapter 4).
5. **The big gains come from not sending what cannot be seen.** Shaving instructions comes after that (chapters 5 and 6).
6. **Disc waiting is decided by the number of commands and by the time the drive sits idle, not by the amount transferred** (chapter 8).
7. **Each piece of data has a program that uses it and tables made from it.** Replacing only one of them breaks things silently. Confirm that they belong together with a number or a hash (chapter 11).
8. **Compare against a picture in which nothing is left out.** Comparing with the previous version never finds what is missing from both (chapter 10).
9. **Test tools are wrong too.** Check that they find something you broke on purpose (chapter 10).
10. **Ask the user for one action, and for one photo in return** (chapter 12).
11. **Say "fixed" only after the console has answered.** Until then write "should be fixed; not confirmed on the console".
12. **Keep confirmed facts, inferences and assumptions apart in writing.** Most statements that later proved wrong were inferences written as facts.
13. **Test after a long session.** Some faults never appear in the first city, only after several restarts. Memory fragmentation is the typical case, and tests on the PC version do not find it (chapter 7).
14. **Read an error record to the end before judging it.** We took one "out of memory" record as harmless, told the user the version was fine, and had to take that back. It was in fact the sign of a run without any customers (chapter 12).
15. **Test on the console whether an error flag does any harm before fixing it.** We reduced rendering error 0200 over several versions; when we finally tested it, not one pixel changed when it occurred [HW] (chapter 6). Testing first would have removed the hurry.
16. **A measuring tool can shift the answer by one.** We counted the 0200 threshold one picture late, wrote "192 triangles" and later corrected it to 170. Always include a case whose answer is known (chapter 4).
17. **Do not say "it went down" until you have measured twice.** After we reported a drop from 488 to 2, a second measurement of the same image gave 39. For numbers that depend on how someone plays, compare the rate per frame (chapter 4).
18. **Build the diagnostics from the start so that they can be removed as a whole.** When we took them out for the finished version, code the game needs was mixed in with them (chapter 13).

## 2. 元のゲームを読む / Reading the original game

### 進め方 / How we went about it

- 機械的な変換(x86→C)はしない。200MHz・16MBでは速さもメモリーも足りず、描画も全部置き換えになる。**データは変換、描画と入出力は新しく書く、動きと規則は式と定数を忠実に移す**、と分けた([PLAN](PLAN.md))。
- 読む順番: ファイルを展開する → 読み込み処理から形式を決める → 全ファイルを端まで読めるか試す → 定数の表 → 毎フレームの処理。
- 形式の仮説は、**全データで**確かめる。例: 衝突の面の最後の4バイトは「予備」ではなく頂点の数だった。間違えていると地面に穴があき、客の接地率が約75%に落ちる。正しい組み合わせなら約100%になるので、判定に使えた([GAMEDATA](GAMEDATA.md))。

**English**

- We did no mechanical translation (x86 to C). With 200 MHz and 16 MB, both speed and memory fall short, and all the rendering has to be replaced anyway. We split the work: **convert the data, write rendering and input/output anew, and carry over movement and rules faithfully, formulas and constants included** ([PLAN](PLAN.md)).
- Reading order: unpack the files → work out the formats from the loading code → check that every file can be read to its end → tables of constants → the work done each frame.
- Test a guess about a format on **all of the data**. Example: the last 4 bytes of a collision face were not padding but the number of vertices. If this is wrong, the ground has holes and only about 75% of the customers stand on it. The right combination gives about 100%, so this could serve as the test ([GAMEDATA](GAMEDATA.md)).

### 元のコードと並べて比べる / Comparing side by side with the original code

- `tools/phys_emu.py` は、必要なx86命令だけを実行する小さなエミュレーター。音、描画、振動の呼び出しは空にする。付属のリプレイを入力にして、86,400フレームを関数ごとに比べた([PHYSICS](PHYSICS.md))。
- **毎ステップ、状態を元にそろえてから1ステップだけ進めて比べる。** 流しっぱなしの比較は良否の判定に使えない。元のコード同士でも、位置を0.00003ずらすだけで20〜35ステップ後に0.1離れる [験]。
- 差が出たら「丸めだから」で終わらせない。片寄りが無いか、差を足し合わせて見る。丸めと思っていた早いずれの中に、本物の誤りが4つあった([CRAZYX2](CRAZYX2.md) 11章): 定数の桁(10430.38f でなく倍精度の 10430.37806021874)、開始の高さ、開始の傾き、最初の1ステップの順番。
- **処理の順番も移す。** 規則と車とカメラのどれを先に動かすかで、1ステップの遅れが生まれる。カメラが1コマ遅れていただけで、速く走った時の車の大きさが10〜15%違って見えた。
- 使わなくてよい物は移さず、見つからない物は「見つからない」と書く。
- **おかしく見える物が、原作どおりのこともある。** 滝に入ると画面が水色だけになるのは、原作の形と絵を同じカメラで描いても同じだった [験]。直す前に、元のデータで描いてみる。
- 逆に、関数を正しく移しても、**渡すデータが足りない**ことがある。リプレイの横のカメラが壁の中に入ったのは、道の点の組を1つしか渡していなかったため。原作は2組から近い方を選ぶ [験]。
- **向きの間違いは、同じ種類がまとまって隠れている。** 上の矢印が逆、と実機で言われて調べると、目的地の矢印、客の声の左右、白煙の出る車輪も逆だった [実]。PC版の絵の比較は前の版が相手なので、最初からの間違いは見つからない。元のコードの出す向きと、数で比べる(`tools/arrow_check.py`、`tools/sides_check.py`)。
- 走行中の表示も、元の描画コードを動かして1ステップずつ比べられる(`tools/hud_check.py`)。目で見て合わせた後でも、多くの違いが見つかった。

**English**

- `tools/phys_emu.py` is a small emulator that runs only the x86 instructions needed. Calls for sound, drawing and vibration are left empty. With the supplied replays as input, we compared 86,400 frames function by function ([PHYSICS](PHYSICS.md)).
- **At every step, set the state to that of the original, advance one step only, and compare.** A free-running comparison cannot decide right or wrong: even two runs of the original code, started 0.00003 apart, differ by 0.1 after 20 to 35 steps [Test].
- Do not close a difference with "that is just rounding". Add the differences up and look for a bias. Four real errors were hiding in an early drift we had taken for rounding ([CRAZYX2](CRAZYX2.md) chapter 11): the digits of a constant (double-precision 10430.37806021874, not 10430.38f), the starting height, the starting tilt, and the order of the very first step.
- **Carry over the order of processing too.** Whether rules, car or camera move first creates a delay of one step. A camera one frame late was enough to make the car look 10 to 15% different in size at high speed.
- Leave out what is not used, and write "not found" about what you cannot find.
- **What looks wrong may be how the original is.** Driving into the waterfall turns the whole screen light blue; drawing the original shapes and textures with the same camera gave the same result [Test]. Draw it from the original data before fixing it.
- Conversely, a correctly ported function may be **given too little data**. The side camera of the replay went into a wall because we passed only one set of road points. The original picks the nearer of two sets [Test].
- **Direction errors of the same kind hide together.** When the user reported from the console that the arrow at the top pointed the wrong way, we looked further and found the destination arrow, left and right of the customers' voices, and the wheels that give off white smoke reversed as well [HW]. The picture comparison of the PC version uses the previous version as its reference, so it cannot find an error that was there from the start. Compare directions as numbers with those the original code produces (`tools/arrow_check.py`, `tools/sides_check.py`).
- The on-screen display while driving can also be compared step by step by running the original drawing code (`tools/hud_check.py`). It found many differences even after we had matched everything by eye.

### 浮動小数点 / Floating point

- `-ffast-math` は、関数の区切りが変わるだけで最後の1ビットが変わる。5,000ステップ後には物の位置がずれた。物理の関数は、**埋め込ませずに別の関数のまま**にする(`APART`)。`sqrtf` も1命令の「関数」にする([SPEED](SPEED.md))。
- `fabsf` と `memcpy` を組み込みの命令に替えるのは、描くファイルだけにする。KallistiOS の設定では、どちらも関数の呼び出しになっている。
- PCでの一致は、SH-4での一致を意味しない。物理を触ったら、SH-4のプログラムの新旧を同じ入力で動かして比べる。

**English**

- With `-ffast-math`, merely moving a function boundary changes the last bit. After 5,000 steps objects were in different places. Keep physics functions **as separate functions that are never inlined** (`APART`). Make `sqrtf` a one-instruction "function" as well ([SPEED](SPEED.md)).
- Replace `fabsf` and `memcpy` with built-in instructions only in the files that draw. With KallistiOS's settings both are function calls.
- Agreement on the PC does not mean agreement on the SH-4. After touching the physics, run the old and new SH-4 programs with the same input and compare them.

## 3. 実機で起動させる / Getting it to start on the console

[BOOT](BOOT.md)、[HWSAFE](HWSAFE.md)

- 起動しなかった1回目と、起動した2回目の違いは3つ [実]。どれが決め手かは切り分けていない。最有力は1つ目。
  1. `1ST_READ.BIN` を**ディスクの終わり近く**(100分より後ろ)に置く
  2. `IP.BIN` の 0x100 に `TOC1` の目次を書く
  3. track03 を 549150 まで伸ばす
- `mkisofs -C 0,45000` で普通に作ると、起動ファイルが先頭近くに来る。Flycast の代替BIOSは名前だけで探すので、これに気づけない。
- 配るイメージは必ず `tools/setup/hand_out.sh` で作る。エミュレーター用の出力を渡さない。
- GD-ROM用の `1ST_READ.BIN` は素のまま、CD-R用はスクランブルする。
- KallistiOS は低密度側をマウントする。データを高密度側(トラック3)に置くなら、`cdrom_read_toc` を包んで高密度側の目次を返す(`gdrom.c`)。
- **起動の段階ごとに画面全体の色を変える。** 文字が出る前に止まっても、どこまで進んだかが分かる。
- 切り分けのため、三角形だけの小さなイメージも一緒に渡す。
- **起動は、待ち時間に別の仕事を重ねると短くなる。** 絵と音の用意の間に、ディスクのスレッドが先に読む。危ない変更なので、何かが失敗したら自分で元の遅い順番へ戻り、X を押したままの電源でも遅い起動になるようにした。試験版で実機を通してから本命へ入れた [実] ([LOAD](LOAD.md))。
- GDEMU: カードはFAT32(128GBで確認 [実])、フォルダーの番号は途中を空けない。容量のために中身を削る必要はない。

**English**

[BOOT](BOOT.md), [HWSAFE](HWSAFE.md)

- Three things differed between the first set, which did not start, and the second, which did [HW]. We have not separated which one was decisive; the first is the most likely.
  1. Put `1ST_READ.BIN` **near the end of the disc** (beyond the 100-minute mark)
  2. Write the `TOC1` table of contents at 0x100 of `IP.BIN`
  3. Extend track03 to 549150
- An ordinary `mkisofs -C 0,45000` puts the boot file near the front. Flycast's replacement BIOS finds it by name alone, so the emulator does not reveal this.
- Always make images for hand-out with `tools/setup/hand_out.sh`. Never hand out the output meant for the emulator.
- `1ST_READ.BIN` stays plain for GD-ROM and is scrambled for CD-R.
- KallistiOS mounts the low-density side. To keep the data on the high-density side (track 3), wrap `cdrom_read_toc` and return the table of contents of the high-density side (`gdrom.c`).
- **Change the colour of the whole screen at each stage of the boot.** Even if it stops before any text appears, you can see how far it got.
- Hand out a small image with just a triangle as well, to narrow a fault down.
- **Starting gets faster when other work is laid over the waiting time.** While picture and sound are being set up, the disc thread already reads ahead. This is a risky change, so if anything fails the program returns to the original slow order by itself, and holding X while switching on also gives the slow start. It went into the main version only after a trial version had passed on the console [HW] ([LOAD](LOAD.md)).
- GDEMU: the card is FAT32 (confirmed with 128 GB [HW]), and the folder numbers must have no gaps. There is no need to cut content for size.

## 4. 速さを正しく測る / Measuring speed correctly

[HWMODEL](HWMODEL.md)、[CONSOLE10](CONSOLE10.md)

**English**

[HWMODEL](HWMODEL.md), [CONSOLE10](CONSOLE10.md)

### Flycast で分かること、分からないこと / What Flycast can and cannot tell you

| 分かる | 分からない |
|---|---|
| 手順どおり動くか、絵が崩れないか、読み込みの順番 | 描画の時間(実機で33〜1,049msの絵を約7msと出す [他]) |
| 同じプログラム同士の、CPUの大まかな比 | キャッシュミス、ストアキューの待ち、ディスクの速さ |
| | 奇数番地の読み書きで止まること、本物のBIOSの決まり |

**English**

| It can tell | It cannot tell |
|---|---|
| Whether things run in order, whether the picture breaks, the order of loading | Rendering time (it reports about 7 ms for pictures that take 33 to 1,049 ms on the console [Other]) |
| A rough CPU ratio between two versions of the same program | Cache misses, store queue waits, disc speed |
| | Stops caused by unaligned reads and writes, the rules of the real BIOS |

### 計算モデル / The timing model

- `tools/hw/sh4sim.c` は本物のELFを1命令ずつ実行し、キャッシュとストアキューも数える。`pvrmodel.c` はタイルごとに塗って時間を出す。
- 実機の25か所に合わせて直した定数: ストアキュー32バイト = 24サイクル(前は9)、三角形1枚・1タイルの準備 = 17.5(前は14)、VQの表の読み損ね = 9(前は3)。割り込みは1コマ0.25〜0.5ms。
- その後の実機の計測6回で、30か所の平均は CPU が予測の1.01〜1.03倍、GPU が0.99〜1.03倍に収まった [実]。ただし場所ごとには外れる。13回目の 2-I は、GPU が予測の1.22〜1.33倍だった(抜きの重なる面の見積もりが甘く、直して0.91〜1.05倍)。
- 直した後も、**初めて見る場所では±10%外れる**と見る。16.67msの限度に対し、15msを超える予測は「遅れるかもしれない」と扱う。

**English**

- `tools/hw/sh4sim.c` executes the real ELF instruction by instruction and counts the caches and the store queues too. `pvrmodel.c` fills tile by tile and gives the time.
- Constants corrected to match 25 places on the console: 32 bytes through a store queue = 24 cycles (was 9), setting up one triangle in one tile = 17.5 (was 14), a miss on a VQ codebook = 9 (was 3). Interrupts take 0.25 to 0.5 ms per frame.
- In the six console measurements since then, the average over 30 places was 1.01 to 1.03 times the prediction for the CPU and 0.99 to 1.03 times for the GPU [HW]. Single places can still be off. In the 13th set the GPU in 2-I took 1.22 to 1.33 times the prediction (overlapping punch-through surfaces were estimated too low; after the correction, 0.91 to 1.05 times).
- Even after the correction, expect **±10% error in a place seen for the first time**. Against the limit of 16.67 ms, treat a prediction above 15 ms as "may be late".

### 測り方の落とし穴 / Pitfalls of measuring

- **自動運転は狭い範囲しか通らない。** 街を碁盤の目に分け、数千か所に車を置いて調べる(`tools/gpu/sweep`)。
- 4コマごとに見ると山を見逃す。火の輪は、直す途中の版で、4コマごとなら15.7ms、毎コマなら17.2msだった [予]。
- 測ったデータが、ディスクに入っている物と同じかを確かめる。古いデータで出した値を、今の版の値として書いてしまったことがある。
- 時計を1/60秒に固定した測定では、「遅れたので次に2回計算し、また遅れる」という**30fpsのわな**が見えない。実時間で進める測り方(`real=1`)も使う。
- KallistiOS の時計は0.25%遅く進み、1秒ごとに2.5ms飛ぶ [読][験]。平均は正しいが、最大値と「遅れたコマ」に偽物が混じる。`evenclock.c` で直した。直した後の飛びは、実機で 0.0ms [実]。
- 無関係な変更でも、コードとデータの置き場所が動くだけで0.1〜1ms変わる。小さな得は、置き場所を変えた版とも比べる。
- 音のファイル無し、割り込み無しで測っていないかを確かめる。含まれない分は、項目に分けて見積もる(ふつう約0.5ms、99%で約1.3ms [予])。
- **「遅れたコマ」は、画面が書きかわる時に新しい絵が無かった回数で数える。** 1周の時間が 17.5ms を超えた数では、間に合ったコマも数えてしまう。場面の切り替わりと読み込みの直後は除く([DIAG](DIAG.md))。
- **割り込みで数える物は、どの絵の分かを確かめる。** `pvr_wait_ready()` は描き始めで戻るので、その後に数えると1枚前の絵の分になる。エラーが出ないはずの設定で1枚だけ数えられたのが、ずれの証拠だった [実]。
- **同じイメージを2回以上測る。** 速さの平均の差は 0.15ms 以内で、1回でも足りた。一方、遊び方で決まる物(エラーの回数、遅れたコマ)は、2回と39回のように大きく変わった [実]。
- コンパイラの設定だけでは、ほとんど速くならなかった [予]: `-fipa-pta` は効果なし。描くファイルのLTOは、クレイジーX S-S で約0.2ms速くなるだけで、ほかはほぼ変わらない。呼ばれない所を `-Os` にしてもRAMが48KB空くだけ。データキャッシュの半分を作業場所(OCRAM)にすると遅くなった。

**English**

- **Automatic driving covers only a small area.** Divide the city into a grid and put the car in thousands of places (`tools/gpu/sweep`).
- Looking at every 4th frame misses peaks. In an unfinished version the ring of fire took 15.7 ms when every 4th frame was checked, and 17.2 ms when every frame was [Model].
- Check that the data you measured is the data on the disc. We once wrote down values from old data as those of the current version.
- With the clock fixed at 1/60 second you cannot see the **30 fps trap**: "it was late, so the next frame computes twice and is late again". Also measure in real time (`real=1`).
- The KallistiOS clock runs 0.25% slow and jumps 2.5 ms every second [Read][Test]. Averages are right, but maxima and "late frames" include false ones. `evenclock.c` fixes this. After the fix the jump on the console is 0.0 ms [HW].
- An unrelated change can move the result by 0.1 to 1 ms merely by shifting where code and data lie. Compare small gains with a version whose placement was shifted too.
- Check that you are not measuring without the sound files or without interrupts. Estimate what is not included item by item (usually about 0.5 ms, about 1.3 ms at the 99th percentile [Model]).
- **Count "late frames" as the times the screen was refreshed with no new picture ready.** Counting loops longer than 17.5 ms includes frames that were in time. Leave out the moments right after scene changes and loading ([DIAG](DIAG.md)).
- **When counting in an interrupt, make sure which picture the count belongs to.** `pvr_wait_ready()` returns when rendering starts, so a count taken after it belongs to the previous picture. A single count in a setting that should give no errors was the evidence of the shift [HW].
- **Measure the same image at least twice.** Average speeds differed by at most 0.15 ms, so once would have been enough for those. What depends on the player (number of errors, late frames) varied widely, such as 2 against 39 [HW].
- Compiler settings alone brought almost nothing [Model]: `-fipa-pta` had no effect. LTO for the drawing files gained about 0.2 ms in Crazy X S-S and almost nothing elsewhere. `-Os` for code that is not called only frees 48 KB of RAM. Using half of the data cache as working memory (OCRAM) made it slower.

## 5. CPUを軽くする / Making the CPU work lighter

[SPEED](SPEED.md)、[RENDER](RENDER.md)

効いた手:

| 手 | 効果の例 | 印 |
|---|---|---|
| 変換した頂点を一時バッファへ書かず、ストアキューで直接送る | 街に近い試験で 35.1 → 13.8ms | [他] |
| 帯順の16バイト頂点、計算済みの色とヘッダー、手書きのループ | 街の描画の平均 11.9 → 4.5ms | [験] Flycast |
| 塊ごとに、裏向きと画面外をまとめて捨てる | 送る頂点 43%減 | [験] |
| 元のゲームの「この区画から見える物の一覧」を使う | SMALL APPLE で頂点 15,720 → 9,872 | [験] |
| どこからも見えない部品の表(`.pvs`)をPCで作る | WEST COAST で送る頂点が約4割減 | [予] |
| 遠い車を粗いモデルにする | 1-F で車の頂点 26,929 → 9,174 | [験] |
| 当たり判定の組を、格子で先に絞る | 約180個の総当たり 0.78ms を削減 | [予] |
| 震える小物の下の地面を覚えておき、毎回探さない。手前の帯も手書きの命令にする | 3-B の最大 15.93 → 15.62ms | [予] |

- 32バイトの頂点が一番速いが、街全体ではRAMに入らない。**RAMに入る形の中で一番速い物**を選ぶ。
- データキャッシュは16KBの直接対応。番地の下14ビットが同じ物は追い出し合う。よく使う変数を1か所に固め、集計はループの中の局所変数で行い、最後に1回書く。
- 命令キャッシュは8KB。関数をどの番地に置くかで、1枚が最大1.3ms 変わる(モデルの値)。平均では30か所で0.69ms軽くなる予測で、この変更を含む14回目は、実機で平均0.58ms短くなった [実]。置き場所は `src/dc/viewer/places.ld` で決め、`tools/hw/place/place.sh` が作る。大きな変更の後は作り直す([SPEED](SPEED.md) の「キャッシュの中の置き場所」)。
- 部品を外した版に同じ置き場所の表を使うと、外した分がすき間として残る(約90KB増えた)。測り直さなくても、元の答えから外した部品を除いて並べ直せばよい。よく使う関数は、全部が同じキャッシュの行に載った([FINAL](FINAL.md))。
- **たまに長い1コマは、平均の仕事ではなく「待ち」を疑う。** SMALL APPLE の長い1枚は、街の大画面の色の表を送る前の待ちだった。待たずに次のコマへ回すと、最大が 15.8 → 13.5ms [実]。
- 画面の手前で切る処理は遅い。切る帯だけを遅い道に回し、残りは速い道で送る。
- 物理は1/60秒に固定し、描画が遅れたら回数で追いつく。**1枚で全部を取り返さず**、時間に入る分だけ計算する。
- 重い仕事は数コマに分ける。曲の輪を満たす処理を分けただけで、最大値の山が下がった。
- 最後の備えとして、CPU・GPUの時間と頂点数を見て、見える距離を縮める。戻す時は縮める時よりずっとゆっくり。

**English**

[SPEED](SPEED.md), [RENDER](RENDER.md)

What worked:

| Method | Example of the effect | Mark |
|---|---|---|
| Send transformed vertices directly through the store queues, without a temporary buffer | 35.1 → 13.8 ms in a test close to a city | [Other] |
| 16-byte vertices in strip order, precomputed colours and headers, hand-written loops | average city drawing 11.9 → 4.5 ms | [Test] Flycast |
| Reject back-facing and off-screen clusters as a whole | 43% fewer vertices sent | [Test] |
| Use the original game's "list of what can be seen from this block" | SMALL APPLE vertices 15,720 → 9,872 | [Test] |
| Compute a table of parts that cannot be seen from anywhere (`.pvs`) on the PC | about 40% fewer vertices sent in WEST COAST | [Model] |
| Use coarse models for distant cars | car vertices in 1-F 26,929 → 9,174 | [Test] |
| Narrow collision pairs down with a grid first | removes 0.78 ms of testing about 180 objects against each other | [Model] |
| Remember the ground under shaking props instead of searching each time; hand-written code for strips near the viewer too | 3-B maximum 15.93 → 15.62 ms | [Model] |

- 32-byte vertices are the fastest, but a whole city of them does not fit in RAM. Choose **the fastest form that fits in RAM**.
- The data cache is 16 KB and direct-mapped. Data whose addresses share the low 14 bits evict each other. Pack frequently used variables together, and keep totals in local variables inside loops, writing them once at the end.
- The instruction cache is 8 KB. The addresses of the functions change one frame by up to 1.3 ms (value from the model). The model predicted 0.69 ms less on average over the 30 places, and the 14th set, which contains this change, was 0.58 ms faster on average on the console [HW]. The placement is set in `src/dc/viewer/places.ld`, made by `tools/hw/place/place.sh`. Remake it after large changes (see "キャッシュの中の置き場所", placement in the caches, in [SPEED](SPEED.md)).
- If you use the same placement table for a version with parts removed, the removed parts stay as gaps (about 90 KB more). There is no need to measure again: take the original answer, leave out the removed parts and lay the rest out again. All of the hot functions ended up on the same cache lines ([FINAL](FINAL.md)).
- **For an occasional long frame, suspect a wait, not the average work.** The one long frame in SMALL APPLE was a wait before sending the palette of the big screen in the city. Leaving it to the next frame instead of waiting cut the maximum from 15.8 to 13.5 ms [HW].
- Clipping at the near plane is slow. Send only the strips that need it down the slow path and the rest down the fast one.
- Fix the physics at 1/60 second and catch up with extra steps when drawing is late. **Do not make up for everything in one frame**; compute only what fits in the time.
- Spread heavy work over several frames. Just splitting the refill of the music ring buffer lowered the peaks.
- As a last safeguard, watch CPU and GPU time and the number of vertices, and shorten the view distance. Restore it much more slowly than you shorten it.

## 6. GPU(PowerVR2)を軽くする / Making the GPU (PowerVR2) work lighter

[GPU](GPU.md)、[PVR_NOTES](PVR_NOTES.md)、[DCSPLAT](DCSPLAT.md)

**English**

[GPU](GPU.md), [PVR_NOTES](PVR_NOTES.md), [DCSPLAT](DCSPLAT.md)

### 重くなる原因と直し方 / What makes it slow, and the cures

| 原因 | 見分け方 | 直し方 |
|---|---|---|
| ミップマップが無い | 遠くの細かい絵。1024²を1/16に縮めると23.5ms [他] | 必ず作る。抜きの絵は**透ける割合を元と同じにした**段を作る。平均して半分で切ると、壁になるか棒が消える |
| 圧縮していない絵 | テクスチャの読み損ねが多い | VQにする |
| VQの表の読み直し | 違う表の絵がタイルの中で混ざる | 使う色組を64個以下に減らす。重なる2枚は、**合わせて**64に収める |
| 抜き(パンチスルー)の重なり | 葉、金網、鉄骨 | 見える所だけの台形に切る。隠れる板を省く。まっすぐな棒は不透明の多角形で描く |
| 葉の板が何十枚も重なる | 抜きの絵の重なりのうち、板の中央は葉で詰まっている | 詰まった中央(芯)を不透明で描き、周りだけを抜きで描く。芯の後ろに丸ごと隠れる板は送らない。落下中の遅れ 4.4% → 約0.35% [予]。目の前では穴がふさがって見えるので、近い板はそのまま描く |
| 半透明の広い面 | 全画面1枚で約3.1ms [他] | 不透明にできる部分を不透明の列へ移す。2枚重ねを1枚の絵に焼く |
| 水の中などで、全画面に色を掛ける1枚 | どこを向いても約3ms重い | 色を先に頂点へ掛け、全画面の1枚をやめる。原作が空を霧の色だけにしているなら、同じにする。霧で2%しか残らない所は送らない。平均で WEST COAST 14.45 → 9.30ms、GLITTER OASIS 13.31 → 9.45ms [予] |
| 長く細い三角形 | 塗る画素は少ないのに重い。囲む四角のタイル全部で準備が要る | 長さの方向に切り分ける |
| 地平線の小さな三角形 | 1〜2段のタイルに時間が集まる | 遠くの部品を減らす |

- 手前から順に描いても軽くならないはず(PVR2は画素ごとに選んでから塗る)。試してはいない。
- 台形に切る時、角を絵の端に切り詰めると辺が傾き、見える葉まで切れる。

**English**

| Cause | How to recognise it | Cure |
|---|---|---|
| No mipmaps | Finely detailed textures far away. Shrinking 1024² to 1/16 takes 23.5 ms [Other] | Always make them. For punch-through textures make levels that **keep the same share of transparency as the original**. Averaging and cutting at half turns them into walls or makes the bars vanish |
| Uncompressed textures | Many texture cache misses | Use VQ |
| VQ codebooks being reloaded | Textures with different codebooks mixed within a tile | Reduce to 64 codebook entries or fewer. For two overlapping textures, keep them within 64 **together** |
| Overlapping punch-through | Leaves, wire fences, steel frames | Cut to a trapezoid around the visible part. Leave out hidden boards. Draw straight bars as opaque polygons |
| Dozens of overlapping leaf boards | Much of the overlapping punch-through is the middle of the boards, which is packed with leaves | Draw the packed middle (the core) opaque and only the rim as punch-through. Do not send boards entirely hidden behind a core. Late frames while falling 4.4% → about 0.35% [Model]. Up close the holes would look filled in, so draw near boards as they are |
| Large translucent surfaces | About 3.1 ms for one full-screen layer [Other] | Move whatever can be opaque to the opaque list. Bake two layers into one texture |
| A full-screen layer that tints everything, e.g. under water | About 3 ms more in every direction you look | Multiply the colour into the vertices beforehand and drop the full-screen layer. Where the original shows only fog colour for the sky, do the same. Do not send places of which the fog leaves only 2%. Average WEST COAST 14.45 → 9.30 ms, GLITTER OASIS 13.31 → 9.45 ms [Model] |
| Long, thin triangles | Slow although few pixels are filled. Every tile in the bounding rectangle needs setup | Split them along their length |
| Tiny triangles at the horizon | The time gathers in one or two rows of tiles | Reduce distant parts |

- Drawing from front to back should not help (the PVR2 selects per pixel before shading). We have not tried it.
- When cutting to a trapezoid, clamping the corners to the edge of the texture tilts the sides and cuts off visible leaves.

### 描画のエラーの割り込み / The rendering error interrupts

[PVR_NOTES](PVR_NOTES.md)

| 番号 | 分かったこと | 印 |
|---|---|---|
| 0x0200 ISPのメモリー不足 | 1つのタイル(32×32画素)に、チップが残す半透明の三角形が170枚を超えると出る(512頂点 ÷ 3)。**出ても絵は1画素も変わらず、描画も終わる**(176〜496枚の絵9枚で確認) | [実] |
| 0x0203 タイルの表が一杯 | 2コマに1回出たが、何も描かなくても同じ。KallistiOS が置き場を上の4MBから下の4MBへ替える途中で、そう見えるだけ。害は無い | [実] |
| 0x0202 頂点バッファのあふれ | 資料に「その絵を描いてはいけない」とある。これは本物として扱う | [読] |

- 0200 の数に入る物: 隠れて見えない三角形、画素の無い三角形、帯の中の1枚ずつ。入らない物: 裏向きや小さすぎて捨てられる三角形、抜き(パンチスルー)の物。捨てられるのは、ヘッダーで裏面の判定を付けた時だけ。
- 害は無いが、**1つのタイルに三角形が集まる所は描くのも遅い**。496枚ずつのタイル8つの絵で、GPU が 12.7〜25.5ms 以上かかった [実]。減らす価値があるのは、速さのため。
- 絵を変えずに減らせた手 [験]: どこも透けない物(飛ぶコイン、火花)を不透明の列へ移す。画素の中心を1つも含まない三角形を送らない(`nopixel.h`)。客を乗せた走行で、境を超えたコマが 3072 → 146。
- **小さい物を捨てる設定をむやみに使わない。** 遠くのUFOのガラスの屋根が消えた。
- 最後に残ったのは、遠くの街路樹などの細かい葉。減らすと見た目が変わるので、直さないと決めた。
- **エラーの原因の絵は、実機に言わせる。** 種類ごとに頂点バッファの位置へ印を付け、割り込みの中で混んだタイルを調べると、どの絵が埋めたかが分かる。PCの模型だけで探した時は、39回分の原因を決められなかった。

**English**

[PVR_NOTES](PVR_NOTES.md)

| Number | What we found | Mark |
|---|---|---|
| 0x0200 ISP out of cache | Occurs when more than 170 translucent triangles that the chip keeps fall in one tile (32×32 pixels) (512 vertices ÷ 3). **Not one pixel changes when it occurs, and rendering completes** (confirmed with 9 pictures of 176 to 496 triangles) | [HW] |
| 0x0203 object list full | Appeared once every two frames, but equally when nothing was drawn. It only looks that way while KallistiOS switches its buffers from the upper 4 MB to the lower 4 MB. Harmless | [HW] |
| 0x0202 vertex buffer overflow | The documentation says that the picture must not be rendered. Treat this one as real | [Read] |

- Counted towards 0200: triangles that are hidden, triangles without any pixel, each single triangle of a strip. Not counted: triangles discarded as back-facing or too small, and punch-through ones. Triangles are discarded only when culling is set in the header.
- It is harmless, but **tiles in which many triangles gather are also slow to draw**. A picture with 496 triangles in each of 8 tiles took the GPU from 12.7 to more than 25.5 ms [HW]. The reason to reduce them is speed.
- Ways to reduce them without changing the picture [Test]: move things with no transparency at all (flying coins, sparks) to the opaque list; do not send triangles that contain no pixel centre (`nopixel.h`). In drives carrying customers, frames over the threshold fell from 3072 to 146.
- **Do not casually use the setting that discards small triangles.** The glass roof of a distant UFO disappeared.
- What remained at the end was fine foliage such as distant street trees. Reducing it would change the look, so we decided not to fix it.
- **Let the console tell you which drawing caused the error.** Mark positions in the vertex buffer by type and examine the crowded tile in the interrupt; that shows what filled it. With the PC model alone we could not settle the cause of the 39 occurrences.

### ビデオメモリー / Video memory

- 画面2枚1.23MBに、**頂点バッファとタイルの表が2面ずつ**加わる。残りがテクスチャ。最初にこの表を作る。
- チップは帯を短く切り、頂点を重ねて保存する。設定を三角形2枚から6枚にすると、保存量の最大が 1,135,760 → 890,712 バイトになる計算。
- 送った頂点の数ではなく、チップが今しまっている量を見て残りを判断する(`PVR_TA_VERTBUF_POS`)。
- タイルの予備の一覧(OPB)は、大きな物が目の前に来た時に急に要る。普段の最大55,296に対し、135,296要る場面が後から見つかった。

**English**

- Two screens take 1.23 MB, to which **two sets of vertex buffers and tile tables** are added. The rest is for textures. Make this table first.
- The chip cuts strips into short pieces and stores the shared vertices again. By calculation, changing the setting from 2 to 6 triangles lowers the peak stored amount from 1,135,760 to 890,712 bytes.
- Judge what is left by the amount the chip has stored so far (`PVR_TA_VERTBUF_POS`), not by the number of vertices sent.
- The spare tile lists (OPB) are suddenly needed when something large comes right in front of the viewer. Against a usual maximum of 55,296, we later found a scene that needs 135,296.

### 表示の間違いになりやすい所 / Where display errors come from

- `pvr_wait_ready()` は、描画が**始まった**時に戻る。テクスチャを捨てる時は `pvr_wait_render_done()` も待つ [読]。
- **霧の色と表は、描画の途中でもすぐ変わる。** 前の絵を描いている間に書き換えると、その絵の残りに新しい色が付く。大きく変える時だけ、描画の終わりを待つ [読]。
- 画面全体の背景の色のように、前の値を覚えて変化した時だけ設定する物は、ほかの場所で設定し直した時に、覚えた値も捨てる。リプレイの始めに違う色が残った [験]。
- 描画の終わりを待つ `pvr_wait_render_done()` と `thd_sleep` は10ms刻み。毎コマの待ちには使わない。
- 確保も転送も32の倍数に**切り上げる**。転送だけ切り上げると、次の領域の管理情報を壊す。
- 奥行き補正の機能は無い。1/w を少し大きくして送る。同じ面に重なる層は元の順番に頼るので、並べ替えない。
- 「画面の外」と「切り取りの枠の外」は違う。3つの角がすべて枠の外でも、画面を横切る大きな三角形がある。

**English**

- `pvr_wait_ready()` returns when rendering has **started**. Before discarding a texture, also wait with `pvr_wait_render_done()` [Read].
- **Fog colour and fog table change at once, even in the middle of rendering.** Rewriting them while the previous picture is being drawn gives the rest of that picture the new colour. Wait for the end of rendering only when changing them a lot [Read].
- For settings that are remembered and written only when they change, such as the background colour, discard the remembered value whenever another place sets them. A wrong colour remained at the start of a replay [Test].
- `pvr_wait_render_done()`, which waits for the end of rendering, and `thd_sleep` work in steps of 10 ms. Do not use them to wait in every frame.
- **Round up** to a multiple of 32 both when allocating and when transferring. Rounding up only the transfer destroys the bookkeeping of the next block.
- There is no depth bias. Send a slightly larger 1/w instead. Layers lying on the same surface rely on the original order, so do not sort them.
- "Off the screen" and "outside the clipping rectangle" are different things. A large triangle can cross the screen with all three corners outside the rectangle.

## 7. メモリー16MBに収める / Fitting into 16 MB of memory

- 街は区画に分けて流し込む。衝突は圧縮すれば街全体を常駐でき(最大1.44MB)、**絵が遅れても床は抜けない**([COL2](COL2.md))。
- 平面は頂点から計算し直せる。持たなくてよい値を探す方が、細かい圧縮より効いた。
- 問題は残量ではなく**断片化**。空きが4〜9MBあっても、街を1〜3回替えると一番大きい空きは0.4〜1.4MBで、3〜4番目の街が読めなくなった [験]。大きな物の場所は、**起動の時に一度だけ**一番大きい街の分を取り、使い回す([LOAD](LOAD.md))。
- **それでも残った。** 街を直した後も、もっと小さい「大きな物」で同じことが起きた(12回目、Flycast で見つけた [験])。どれも異常終了せず、**何かが黙って消えるだけ**なので気づきにくい。

  | 取れなかった物 | 大きさ | 見え方 |
  |---|---|---|
  | 客の姿と声 | 510KB | 客が出ない回が始まる(4回に1回の例) |
  | 線路の車両 | 410KB | 車両が走らない(16回に1回の例) |
  | 車の絵を読む一時の場所 | 256KB | リプレイで、運転手だけが空中に座る |
  | 街の一部 | 87〜117KB | 遠くの部分を33〜71個捨てて、やっと取れる。空きは0.8MB、320個に分かれ、最大57〜97KB |

- 直し方は2段にした。
  1. いつも要る物(客の510KB)は、`main()` の最初に取り、返さない。
  2. 時々要る物は、取れない時に、**読み直せる物を返して場所を作る**。先読み、次に読み込み済みの街の区画の順。番地の一番後ろから返すと、ひと続きの場所が早くできる。最後に、返した区画を読み直す。
- この処理は、読み込み画面の間と、リプレイの場面の変わり目だけで働く。走っている間に区画を返すと、街に穴があく。足りている時の動きは変わらない。
- 効き目 [験]: 自動の遊びで、直す前は58回に1回失敗、直した後は54回で0回(場所を空けたのは6回)。58回に1回の差だけでは証拠として弱い。場所を空けた6回とも、車両も客も出たことの方が確かな材料になる。空けた回は、読み込みが約0.5秒長い。
- 13回目で、題名のデモの短い映像(318KB)も直した。映像が画面全体を隠している間に街の区画を返し、映像の最後の絵を出したまま読み直す。いつも使うメモリーは増えない。32KB以上を取る所の一覧は [MEMORY](MEMORY.md)。
- **断片化はPC版では起きない。** PCのメモリー管理は別物で、合計の上限しかまねできない。Dreamcastのプログラムを Flycast で長く遊び、失敗した大きさと呼んだ番地を記録して見つける。PC版では「何個か返すまで取れない」という故障を入れて(`frag=N`)、直した道の安全だけを試す。
- 大きな場所を取る所を一覧にしておく。1つ見つけたら、同じ大きさの物が全部怪しい。
- 失敗は起きる物として扱う。`malloc` が失敗したら、先読みを返してやり直す。それでもだめなら題名へ戻す。
- KallistiOS の `snd_mem_available()` は、使用中も含めた一番大きい塊を返す。音声RAMの残りではない。

**English**

- Stream the city in blocks. Compressed, the collision data of a whole city can stay resident (at most 1.44 MB), so **the floor holds even when the picture arrives late** ([COL2](COL2.md)).
- Planes can be recomputed from the vertices. Looking for values you need not store worked better than fine-grained compression.
- The problem is not the amount left but **fragmentation**. Even with 4 to 9 MB free, after changing city 1 to 3 times the largest free block was 0.4 to 1.4 MB, and the 3rd or 4th city could not be loaded [Test]. Allocate large things **once, at startup**, for the largest city, and reuse the space ([LOAD](LOAD.md)).
- **Some of it still remained.** After the cities were fixed, the same thing happened with smaller "large things" (12th set, found in Flycast [Test]). None of them crashes; **something just silently disappears**, so it is hard to notice.

  | What could not be allocated | Size | How it looks |
  |---|---|---|
  | Customers' models and voices | 510 KB | A run starts without customers (in one example, 1 of 4) |
  | Railway cars | 410 KB | The trains do not run (in one example, 1 of 16) |
  | Temporary space for reading car textures | 256 KB | In the replay, only the driver sits in mid-air |
  | Part of the city | 87–117 KB | Allocated only after dropping 33 to 71 distant pieces. 0.8 MB is free, split into 320 pieces, the largest 57 to 97 KB |

- The cure has two stages.
  1. What is always needed (510 KB for the customers) is allocated at the very start of `main()` and never returned.
  2. For what is needed now and then, when allocation fails, **give back things that can be read again to make room**: read-ahead data first, then city blocks already loaded. Returning them from the highest address down makes a contiguous space sooner. Finally, read the returned blocks again.
- This works only during loading screens and at scene changes in replays. Returning blocks while driving would leave holes in the city. When there is enough memory, nothing changes.
- Effect [Test]: in automatic play, 1 failure in 58 runs before the fix and 0 in 54 after it (room was made 6 times). A difference of 1 in 58 alone is weak evidence. The better evidence is that in all 6 cases both trains and customers appeared. Loading takes about 0.5 seconds longer when room has to be made.
- In the 13th set we also fixed the short film of the title demo (318 KB). City blocks are given back while the film covers the whole screen, and read again while its last picture stays up. Permanent memory use does not grow. [MEMORY](MEMORY.md) lists every allocation of 32 KB or more.
- **Fragmentation does not occur in the PC version.** The PC's memory manager is a different one, and only the total limit can be imitated. Play the Dreamcast program in Flycast for a long time and record the failed sizes and the calling addresses. In the PC version, inject the fault "fails until several blocks are returned" (`frag=N`) only to test that the repaired path is safe.
- Keep a list of all places that allocate large blocks. When you find one failing, every other of the same size is suspect.
- Treat failure as something that happens. When `malloc` fails, give back read-ahead data and try again. If that fails too, return to the title.
- KallistiOS's `snd_mem_available()` returns the largest block including those in use. It is not the free sound RAM.

## 8. ディスクと読み込み / The disc and loading

[LOAD](LOAD.md)、[HARDWARE](HARDWARE.md)

- 実測したGDEMUのカード: 10回目は、続けて読むと約3.4MB/秒、続きの命令 +0.9ms、離れた場所 +5.5ms。17回目と18回目は約3.1MB/秒、+2.1ms、+2.5ms [実]。最初に仮定した1.5MB/秒、1ms、10msより速かった。

効いた手:

1. **メニューの間に先に読む。** 待ちが長かったのは、選んでいる間ドライブが遊んでいたから。
2. **使う順に並べて圧縮した1本のファイル**(`start.lz`)を作る。命令がほぼ続きになる。同じファイルの写しを何か所に置いてもよい。
3. 全部を待たない。使う直前に、そのファイルだけを待つ。
4. 走り始めに要らない物(大画面の動画、アナウンス)は、カウントダウンの間に読む。**道路と当たり判定は必ず走る前にそろえる。**
5. 近くの区画をまとめて1回で読む。ファイルを並べ替えるだけでは、ほとんど減らない。

守ること:

- 読み込み先は32バイト境界、位置と長さはセクター単位にする。外れるとKallistiOSは1セクターずつキャッシュを通して読む [読]。
- 曲は残り2.5秒で補充を始め、1命令64KBで読む。16KBずつだと、シークの遅いドライブで時間のほとんどを使う。
- 先読みは、ほかの読み手を1命令分より長く待たせない大きさ(128KB)に区切る。
- 仮定の遅いカード(半分の速さ、時々1.5秒の遅れ)でも試す。
- `start.lz` は毎回作り直す。大きさが同じで中身だけ変わると、古い中身が使われる。
- **読み取りの失敗は、本当に起きる。** 15回目の計測で7回失敗し(1つの読み取りが続けて失敗したとみる)、読み込みが約0.7秒延びた [実]。自動でやり直して読めたので、止まらなかった。16〜18回目は0。原因は不明。
- やり直しの間の待ちは、短くする(1回50ms以下)。別の読み方がある物(圧縮した写しと元のファイル)は、早くあきらめて切り替える。
- 失敗した時は、場所、量、種類、時間も残す。回数だけでは、後から原因を調べられなかった。
- 圧縮した写しの目次や中身が壊れて読めた時も試す。塊ごとの合計を比べ、違えば元のファイルから読む。

**English**

[LOAD](LOAD.md), [HARDWARE](HARDWARE.md)

- Measured on a GDEMU card: in the 10th set about 3.4 MB/s for continuous reading, +0.9 ms for a command that follows on, +5.5 ms for a distant one. In the 17th and 18th sets about 3.1 MB/s, +2.1 ms and +2.5 ms [HW]. That is faster than our first assumption of 1.5 MB/s, 1 ms and 10 ms.

What worked:

1. **Read ahead during the menus.** Waits were long because the drive sat idle while the player was choosing.
2. Make **one compressed file in order of use** (`start.lz`). The commands then almost follow on from each other. The same file may be copied to several positions.
3. Do not wait for everything. Wait only for the file you need, just before using it.
4. Read what is not needed at the start of a drive (films on the big screen, announcements) during the countdown. **Roads and collision data must always be complete before driving.**
5. Read neighbouring blocks together in one command. Merely reordering the file hardly reduces the number.

Rules to keep:

- Destination on a 32-byte boundary, position and length in whole sectors. Otherwise KallistiOS reads one sector at a time through its cache [Read].
- Start refilling the music when 2.5 seconds are left, 64 KB per command. With 16 KB a drive with slow seeks spends most of its time seeking.
- Limit read-ahead to pieces (128 KB) that never make another reader wait longer than one command.
- Also test with an assumed slow card (half the speed, occasional delays of 1.5 seconds).
- Remake `start.lz` every time. If only the contents change and the size stays the same, the old contents are used.
- **Read failures really happen.** In the 15th measurement there were 7 failures (we believe one read failed repeatedly), and loading took about 0.7 seconds longer [HW]. Automatic retries succeeded, so nothing stopped. There were 0 in sets 16 to 18. The cause is unknown.
- Keep the waits between retries short (50 ms at most). Where there is another way to read (compressed copy and original file), give up early and switch.
- On a failure, also record position, amount, type and time. With only a count, we could not investigate the cause afterwards.
- Also test the case in which the index or the contents of the compressed copy are read corrupted. Compare a checksum per block, and read the original file if it differs.

## 9. KallistiOS 2.2.2 の落とし穴 / Pitfalls of KallistiOS 2.2.2

ソースを読んで見つけ、多くは模擬環境で起こして確かめた物。実機で起きたと分かっている物ではない。直し方の多くは、リンカーの `--wrap` で関数を包む方法。**KallistiOS 本体を書き換えずに済む。**

| 起きること | 対策 | 場所 |
|---|---|---|
| `printf` がシリアルを1文字ずつ待つ。毎秒340文字で約30ms止まる | 普通のイメージでは出力を止める。試験では溜めて少しずつ送る | `diag.c` |
| 途中で失敗したディスクの読み取りが「成功」になる(BIOSは結果を1回しか答えない) | 答えを番号と一緒に覚える | `gdrom.c` |
| 読み取りに時間の限度が無く、初期化の中断で自分の鍵を待って止まる | 限度を付け、中断、リセット、読み直し | `gdrom.c` |
| 2つのスレッドが同時に読むと、別のセクターの中身を写すことがある | `fs_open` と `fs_read` を1つの鍵で包む | `gdrom.c` |
| ふたが開くと、開いていたファイルが全部無効になる | 3コマ続くまで待ち、同じディスクなら続きから | `disc.c` |
| カードを挿したコントローラーを抜くと、ボタンが押されたままになる | 返事が0.3秒無ければ「何も押していない」とする | `pads.c` |
| 振動の命令が、返事まで最大0.5秒眠る | 自分で列に入れて待たない | `rumble.c` |
| `sem_wait_timed` を使った版が異常終了した(根本の原因は未特定) | `sem_wait` だけを使う | `sound.c` |
| 時計が1秒に2.5ms飛ぶ | 包んで補正する。待ちに使うミリ秒は変えない | `evenclock.c` |
| `vmu_block_write` が中で書き直す間に、差し替えられたカードへ1ブロック書くことがある | 完全には防げない。保存中は抜かないよう画面に出す | [THREADS](THREADS.md) |

- sh-elf-gcc 13.2.0 は、`crazyx_obj.c` で内部エラーになった。`-fno-inline-functions` で避けた。
- スレッドの約束: 1つの音のストリームに足すのは1つのスレッドだけ。鍵を取る順番を1つに決めて表にする。別のスレッドを待つ前に、見張りの時間を延ばす。

**English**

We found these by reading the source and confirmed most of them by provoking them in a simulated environment. They are not known to have happened on the console. Most fixes wrap a function with the linker's `--wrap`, so **KallistiOS itself does not have to be changed.**

| What happens | Countermeasure | Where |
|---|---|---|
| `printf` waits for the serial port letter by letter. 340 letters a second cost about 30 ms | Discard the output in ordinary images. In tests, buffer it and send a little at a time | `diag.c` |
| A disc read that failed midway becomes a "success" (the BIOS gives the result only once) | Remember the answer together with its number | `gdrom.c` |
| Reads have no time limit, and aborting the initialisation hangs waiting for its own lock | Add a limit, then abort, reset and read again | `gdrom.c` |
| When two threads read at once, the contents of another sector may be copied | Wrap `fs_open` and `fs_read` in one lock | `gdrom.c` |
| Opening the lid invalidates every open file | Wait until the state lasts 3 frames; if it is the same disc, continue where you were | `disc.c` |
| Unplugging a controller with a memory card in it leaves buttons pressed | After 0.3 seconds without an answer, treat it as "nothing pressed" | `pads.c` |
| The vibration command sleeps up to 0.5 seconds for its answer | Queue it yourself and do not wait | `rumble.c` |
| A version using `sem_wait_timed` crashed (root cause not identified) | Use only `sem_wait` | `sound.c` |
| The clock jumps 2.5 ms once a second | Wrap and correct it. The milliseconds used for waiting stay as they are | `evenclock.c` |
| While `vmu_block_write` retries internally, one block may be written to a card swapped in meanwhile | Cannot be prevented completely. Tell the player on screen not to remove the card while saving | [THREADS](THREADS.md) |

- sh-elf-gcc 13.2.0 hit an internal compiler error on `crazyx_obj.c`. `-fno-inline-functions` avoided it.
- Rules for threads: only one thread feeds a given sound stream. Fix one order for taking locks and write it in a table. Extend the watchdog time before waiting for another thread.

### 入力 / Input

- 画面1枚に1回だけボタンを読むと、短い押しと同時押しを取りこぼす。同時に押したダッシュの成功率は、計算で60fpsなら50%、20fpsなら22%だった。返事のたびに貯め、**物理の1ステップごとに1つずつ渡す**。
- **画面が変わる時の、押したままのボタン。** 「もう一度?」に A で答えると、A が後退ギアでもあるため、車が後ろへ走り出した。画面を閉じた後のギアは、押し直すまで効かせない(原作と同じ)。操作の配置の全部で試す [験]。
- **演出の間に押したボタンも受け取る。** 題名が暗くなる0.3秒の間に START を押すと、捨てられてデモが始まった。人は、画面が変わりそうな時にこそ押す [験]。
- 遊び、曲線、なめらかさは元の式を移す。省くと「操作が悪い」と言われる [実]。

**English**

- Reading the buttons once per picture misses short and simultaneous presses. By calculation, a dash that needs two buttons at the same time succeeded 50% of the time at 60 fps and 22% at 20 fps. Collect every answer from the controller and **hand one to each physics step**.
- **Buttons still held when the screen changes.** Answering "Once more?" with A made the car start backwards, because A is also reverse gear. Ignore the gear after a screen closes until the button is pressed again (as in the original). Test with every button layout [Test].
- **Accept buttons pressed during transitions too.** START pressed during the 0.3 seconds in which the title fades was dropped, and the demo started. People press exactly when the screen seems about to change [Test].
- Carry over the original formulas for dead zone, curve and smoothing. Leaving them out earns "the controls are bad" [HW].

### 音 / Sound

- 音量は波形の大きさでなく、**元の音量の規則(基準値、設定の曲線、位置の無い音の−6dB)**から決める。エンジンが約9dB大きかったために、「曲が小さい」と言われた [実]。小さいと言われた物を上げる前に、隠している物を探す。
- 長い読み込みの間も音の更新を呼び続ける。止まると輪が古い中身をくり返し、ADPCMの状態もずれて、その後も歪む。
- ループは2周分を符号化して2周目を使うと、つなぎ目で復号の状態がずれない。
- AICAの復号器が1サンプルごとに254/256を掛けるかは、未確認のまま。外れた時の害が小さい「掛けない」方で作った([AUDIO](AUDIO.md))。
- **元の規則どおりが、気持ちよいとは限らない。** 音量を元に合わせた後も「曲がエンジン音に負ける」と言われた。大きさを変えた2つの音をPCで聞き比べてもらい、6dB 上げた方に決めた [実]。実機のイメージを何度も作るより早い。変えた理由は、後で戻されないように書いておく。

**English**

- Set the volume from **the original's volume rules (reference level, curve of the setting, −6 dB for sounds without a position)**, not from the size of the waveform. The engine was about 9 dB too loud, and we were told "the music is too quiet" [HW]. Before raising what is said to be quiet, look for what is covering it.
- Keep calling the sound update during long loads. If it stops, the ring buffer repeats old contents, the ADPCM state goes out of step, and the sound stays distorted afterwards.
- For loops, encode two rounds and use the second; the decoder state then matches at the seam.
- Whether the AICA decoder multiplies by 254/256 at each sample is still unconfirmed. We chose "it does not", which does less harm if wrong ([AUDIO](AUDIO.md)).
- **Following the original rules is not always what feels right.** Even after matching the original volumes we were told "the music loses against the engine". We had the user compare two sounds of different level on the PC and settled on 6 dB more [HW]. That is quicker than making several console images. Write down why it was changed, so that nobody changes it back later.

### 保存 / Saving

- **「保存できない」は、手での保存と自動の保存に分けて聞く。** 手では残り、走った後だけが残っていなかった [実]。
- 記録は、できるだけ早い時点で保存する。結果の画面を待つと、その前に電源を切る人の記録が消える。TIME UP の時に書くようにした。
- 書き込み中の「抜かないで」の文は、どの画面でも出す。
- コントローラーかカードが1回答えないだけで、KallistiOS は「無い」とする。何度か見てから決める。後から差したカードも受け付け、設定と記録は項目ごとに合わせる。

**English**

- **When told "it does not save", ask about manual and automatic saving separately.** Saving by hand worked; only the save after a drive was missing [HW].
- Save records as early as possible. If you wait for the result screen, people who switch off before it lose their record. We now write at TIME UP.
- Show the "do not remove" message on every screen while writing.
- If a controller or card fails to answer just once, KallistiOS reports it as absent. Look several times before deciding. Accept cards inserted later too, and merge settings and records item by item.

## 10. 検査の仕組み / The test system

| 道具 | 見つける物 | 見つけられない物 |
|---|---|---|
| `tools/regress`(PC、約1分。79場面、絵441枚) | 異常終了、メモリーの誤り、漏れ、車の位置と絵の変化 | 速さ、音、実機だけの不具合。変化が良いか悪いか |
| `tools/soak`(PC、自動操作18時間分) | 長く遊んだ時の停止、増え続けるメモリー | 絵の間違い |
| `tools/soak/fault.sh` | 読み取り、RAM、VRAMの失敗からの復帰 | 実機のドライブの本当の答え方 |
| `tools/hw/asm_test` | 手書きのSH-4命令とC版の違い | 実機の丸め方 |
| `tools/hw`、`tools/gpu/sweep` | 重い場所 | ±10%より細かい差 |
| `tools/clear/replay.sh` | 25ステージが今も操作だけで成功するか | 人にとっての難しさ |
| Flycast | 起動の流れ、手書きの命令を通った絵 | 4章の表 |
| Flycast に本物のボタン入力を送り、長く遊ぶ | 断片化、画面の行き来で起きる不具合、計測からQRコードまでの流れ | 4章の表。同じ手順でも、時間のずれで再現しないことがある |
| でたらめな操作(種を決めた乱数、約1,000回、ゲーム内23時間) | 台本に無い順番で起きる停止と、ボタンの取りこぼし | 絵の間違い(一部を目で見るだけ) |
| 別の人による読み直し | 起きにくい順番、鍵、途中で抜ける道 | 動かさないと分からない量や時間 |

- **本物のソースをPCで動かす。** 時計と順番を決めれば、同じ入力は毎回同じ結果になり、前後の差がそのまま変更の影響になる。ASanとUBSanも使える。
- PC版はアセンブラの代わりにC版を通る。手書きの部分には、別の検査(`asm_test`)と Flycast が要る。
- 絵は、**何も省かない絵**と比べる。見えない部品の表は、区域の外で画面の最大20.6%を消していた。検査が区域の外を飛ばしていたので、気づけなかった。
- 動いている絵も見る。止めた絵が正しくても、ちらつき、左右の不ぞろい、急な出現がある。
- **検査の検査をする。** 実際にあった間違い: 乱数の種が読み捨てられ、全部同じ走りだった。音のファイル無しで測っていた。足した誤差が毎回上書きされていた。わざと故障を入れて見つけるかを試すと、早く気づける。
- **直した後も、同じ種類の物を探す。** 客を直した版で線路の車両が消え、それを直した版でリプレイの車が消えた。最初の1つで「大きな場所を取る所すべて」を調べていれば、作り直しは1回で済んだ。
- 見えない部品の表は、決めた場所だけでなく、でたらめな目の位置でも調べる。SMALL APPLE では、28,435の見え方のうち4つで1,000画素以上(307,200のうち)が欠けていた [験]。
- 試験は、**配る物そのもの**で最後にもう一度行う。途中の版に合格した試験は、その後に直した分を見ていない。
- **わざと壊す時は、その壊れ方が試験の環境で起きるかも確かめる。** 奇数番地への書き込みで止まる画面を試したら、Flycast は止まらず真っ黒のままだった。不正な命令、カーネルの停止、assert、無限ループの4つに替えて確かめた [験]。
- 時間の値だけでは壊れた絵に気づかない。軽くなった時ほど絵を見る。

**English**

| Tool | What it finds | What it cannot find |
|---|---|---|
| `tools/regress` (PC, about 1 minute; 79 scenes, 441 pictures) | Crashes, memory errors, leaks, changes in car position and picture | Speed, sound, faults only on the console. Whether a change is good or bad |
| `tools/soak` (PC, 18 hours of automatic play) | Stops and growing memory in long sessions | Errors in the picture |
| `tools/soak/fault.sh` | Recovery from failures of reading, RAM and VRAM | How a real drive actually answers |
| `tools/hw/asm_test` | Differences between hand-written SH-4 code and the C version | Rounding on the console |
| `tools/hw`, `tools/gpu/sweep` | Heavy places | Differences finer than ±10% |
| `tools/clear/replay.sh` | Whether all 25 stages can still be cleared by input alone | How hard they are for people |
| Flycast | The boot sequence, pictures that went through the hand-written code | See the table in chapter 4 |
| Long play in Flycast with real button input | Fragmentation, faults when moving between screens, the path from measurement to QR code | See the table in chapter 4. The same steps may not reproduce a fault because the timing shifts |
| Random input (seeded random numbers, about 1,000 runs, 23 hours of game time) | Stops and lost button presses in orders no script contains | Errors in the picture (only some are looked at) |
| A second reader | Unlikely orders, locks, early exits | Amounts and times that show only when it runs |

- **Run the real source on the PC.** With clock and order fixed, the same input always gives the same result, so any difference is the effect of the change. ASan and UBSan can be used too.
- The PC version runs the C version instead of the assembler. The hand-written parts need their own test (`asm_test`) and Flycast.
- Compare pictures with **one in which nothing is left out**. Outside the blocks, the table of invisible parts was removing up to 20.6% of the screen. The test skipped the area outside the blocks, so we did not notice.
- Look at moving pictures too. Even if the still picture is right, there may be flicker, left and right out of step, or things popping up.
- **Test the tests.** Mistakes that really happened: the random seed was ignored and every run was the same drive; we measured without the sound files; an added error was overwritten each time. Injecting a fault on purpose shows such things early.
- **After a fix, look for others of the same kind.** The version that fixed the customers lost the trains, and the version that fixed those lost the car in the replay. Had we checked "every place that allocates a large block" the first time, one rebuild would have been enough.
- Test the table of invisible parts from random eye positions as well as chosen ones. In SMALL APPLE, 4 of 28,435 views were missing 1,000 pixels or more (of 307,200) [Test].
- Run the tests once more at the end on **exactly what will be handed out**. A test passed by an intermediate version has not seen what was changed afterwards.
- **When breaking something on purpose, check that it can break that way in the test environment.** To test the stop screen we wrote to an odd address; Flycast did not stop, and the screen stayed black. We used four other cases instead: an illegal instruction, a kernel panic, an assert and an endless loop [Test].
- Times alone do not reveal a broken picture. The faster it got, the more carefully you should look at the picture.

## 11. データの変換とビルド / Converting data and building

- ISOから全データを**1つの命令**で作り直せるようにする(`tools/setup/all_data.sh`)。後から整えた時、古いデータの混入や、動かなくなった変換の道具が見つかった。
- 順番に意味がある。色や明かりの修正 → 部品の分割や切り詰め → 見えない部品の表 → 圧縮と並べ替え。前の段を変えたら、後ろを全部作り直す。

必ず組で替える物:

| 元 | 一緒に作り直す物 |
|---|---|
| 街の `.pak` `.zon` `.col` | `.pvs`(古い表だと、見える物が消える) |
| `x2i.pak` | `x2i.pvs`(`build_disc.sh` が合わなければ止める) |
| `ui`、`tape.pak`、`cabbie.pak` など | `src/dc/*_data.h` |
| `.sky`、`fx.pak` の新しい形 | プログラム |
| ディスクの中身すべて | `start.lz` |
| 速さや絵を変えたプログラム | 計測の予測の表(`measure_data.h`) |

- 生成したソース(`physics_col2.c` など)を直接直さない。元の `src/reference/` を直して作り直す。
- ビルドが失敗したら、古いイメージを残さない。前のイメージで試してしまう。パイプの途中の失敗も拾う(`set -o pipefail`)。
- 設定(`FINAL=1` など)を替えて組む時は、前の設定の `.o` を必ず捨てる。混ざっても、エラーは出ない。
- 配る前に、イメージの中のファイルを取り出し、試験で使った物と1つずつ比べる。`02` と `03` の違いが、意図した2つだけであることも確かめる。
- 絵や音のデータの形を変えた枝を試す時は、データも枝ごとに分ける。古いデータと組み合わせると、試験が別の理由で失敗する。
- 配った版のELFは残す。赤い画面の番地から、止まった行を調べるのに要る。
- 権利: ISO、変換したデータ、イメージはリポジトリに入れない。道具と自分で書いたソースだけを置く。

**English**

- Make it possible to rebuild all data from the ISO with **one command** (`tools/setup/all_data.sh`). When we tidied this up late, we found old data mixed in and conversion tools that no longer ran.
- The order matters: corrections to colour and lighting → splitting and trimming parts → table of invisible parts → compression and ordering. If you change an earlier stage, remake everything after it.

What must always be replaced together:

| Source | Remake with it |
|---|---|
| The city's `.pak` `.zon` `.col` | `.pvs` (with an old table, visible things disappear) |
| `x2i.pak` | `x2i.pvs` (`build_disc.sh` stops if they do not match) |
| `ui`, `tape.pak`, `cabbie.pak` and so on | `src/dc/*_data.h` |
| New forms of `.sky`, `fx.pak` | The program |
| Anything on the disc | `start.lz` |
| A program whose speed or picture changed | The table of predictions for the measurement (`measure_data.h`) |

- Do not edit generated source (`physics_col2.c` and so on). Fix the original in `src/reference/` and generate it again.
- When a build fails, do not leave the old image. You would test the previous one. Catch failures in the middle of a pipe too (`set -o pipefail`).
- When building with another setting (such as `FINAL=1`), always discard the `.o` files of the previous setting. Mixing them gives no error.
- Before handing out, extract the files from the image and compare them one by one with those used in the tests. Also confirm that `02` and `03` differ only in the two intended places.
- When trying a branch that changes the form of picture or sound data, keep separate data for each branch. Combined with old data, tests fail for other reasons.
- Keep the ELF of every version handed out. You need it to find the line from the address on the red screen.
- Rights: do not put the ISO, converted data or images in the repository. Only tools and source we wrote ourselves go there.

## 12. 実機テストの頼み方 / How to ask for console tests

[TEST_GUIDE](TEST_GUIDE.md)、[DIAG](DIAG.md)

- 1回目から4回目は「動いた」「操作が悪い」という言葉だけが手がかりだった。10回目に自動計測を入れて、初めて数字が取れた。**計測は最初の実機テストから入れておくべきだった。**
- 今の形: 題名画面で1つの操作 → 車が重い場所を自動で回る → 結果をQRコード1枚で表示 → 写真1枚。細かい数字を写真から読むより確かだった。
- 計測中は、1コマに必ず1回だけ計算し、自動で軽くする仕組みも止める。そうしないと予測と比べられない。
- 異常の時は赤い画面に、原因、段階、番地、最後の記録を出す。シリアルケーブルは要らない。
- 配る物は2つまで: 本命と、危ない変更を1つだけ入れた試験版。試験版が動かなくても、本命には影響しない。15回目からは1つだけにした。利用者の手間が減り、答えも早く来た。
- 新しい版を渡したら、古い版は試さなくてよいと書く。フォルダーの場所と手順は全部書く。
- **「コピーしてよい」は、最後の確認の後に1回だけ言う。** 12回目は、早く伝えて取り消すことになった。作り直した版は名前を変え、古い物を片付けてから知らせる。
- 渡す前の最後の確認(今の形): 起動、計測とQRコードの読み取り、長く遊んだ後の街とリプレイ、メニューの行き来、記録画面のメモリー不足とディスクの失敗が0か理由の分かる物か。
- 計測中に画面が消えることや赤い行が出ることは、先に手順書へ書く。書いていないと、故障と思って電源を切られる。
- 記録画面は、最後の1件だけでなく、全部の件の大きさと場所を残す方がよい。今の画面は最後の1件しか出ず、残りは推定になった。
- **害のない知らせで、赤い字を出し続けない。** 赤い行が毎回出ると、利用者は不具合と思い、本物が出た時に見分けられない。無害と確かめたら、数は記録に残し、画面の警告だけをやめる。
- QRコードの中身には版の番号を入れ、読む道具は古い版も読めるようにしておく。前の回の写真が、後から届くことがある。
- **「問題なし」の一言は、項目ごとの答えではない。** 記録には、聞いた項目と、もらった言葉をそのまま書く。
- 確かめたいことは3つまでに絞って番号を付ける。完成版では、起動、1回遊ぶ、電源を入れ直した後の記録の3つだけを頼んだ。
- 操作の説明では、似た操作との取り違えを先に書く。10回目は、十字キーの右の代わりに上が押された。
- セーブの形を変えたら、古い版で読めるかを確かめ、読めない時は断るだけで壊さないようにする。

**English**

[TEST_GUIDE](TEST_GUIDE.md), [DIAG](DIAG.md)

- From the 1st to the 4th set, words like "it ran" and "the controls are bad" were our only clues. We got numbers for the first time when automatic measurement went into the 10th set. **It should have been there from the first console test.**
- The present form: one action on the title screen → the car visits the heavy places by itself → the result appears as a single QR code → one photo. This was more reliable than reading small digits from a photo.
- During the measurement, compute exactly once per frame and switch off the automatic reduction of detail. Otherwise the result cannot be compared with the prediction.
- On a fault, show the cause, stage, address and last records on a red screen. No serial cable is needed.
- Hand out at most two things: the main version, and a trial version with just one risky change. If the trial does not run, the main version is unaffected. From the 15th set on we handed out only one. It was less work for the user, and the answers came sooner.
- When handing out a new version, write that the old one no longer needs testing. Write out the folder's location and every step in full.
- **Say "you may copy it now" once only, after the last check.** With the 12th set we said it too early and had to take it back. Give a rebuilt version a new name, and tell the user after clearing the old one away.
- The last checks before handing out (present form): starting, measuring and reading the QR code, cities and replays after long play, moving through the menus, and memory shortages and disc failures on the record page being 0 or explained.
- Write in the instructions beforehand that the screen goes dark or a red line appears during the measurement. Otherwise people take it for a fault and switch off.
- The record page should keep the size and place of every event, not just the last. Ours shows only the last one, and the rest had to be inferred.
- **Do not keep showing red text for a harmless notice.** If a red line appears every time, the user takes it for a fault and cannot tell when a real one comes. Once it is proven harmless, keep the count in the record and drop only the warning on screen.
- Put a version number in the QR code, and keep the reading tool able to read old versions. A photo of an earlier set may arrive later.
- **A single "no problem" is not an answer to each item.** Record the items you asked about and the words you received as they are.
- Limit what you want checked to three numbered items. For the finished version we asked only for three: starting, playing once, and the records after switching off and on.
- When explaining controls, first mention similar actions that can be confused with them. In the 10th set, up on the D-pad was pressed instead of right.
- When the save format changes, check whether old saves can be read; if they cannot, only refuse them and never damage them.

## 13. 完成版を作る(診断機能を外す) / Making the finished version (removing the diagnostics)

[FINAL](FINAL.md)

- **ソースは1つにして、組む時の印(`FINAL=1`)で分ける。** 調査用の版をいつでも作れるようにしておく。
- 外す前に、入口を全部洗い出す。ボタンの組み合わせだけでなく、開発の最初に作った確認用の視点、設定画面の細かい1行、起動中の文字、ディスクの設定ファイルで動く試験も残っていた。
- **診断の部品に、ゲームに必要な処理が混じっている。** 一緒に外すと壊れる物:
  - メモリーが取れない時に、先読みと街の区画を返してやり直す処理
  - シリアルポートへの出力を捨てる処理(外すと、1文字ごとに約87マイクロ秒待つ)
  - 固まった時の見張りと、ディスクが無い時の案内
  - 最初のファイルを開く順番(そこでディスクの用意をする)
- 止まった時の画面は、無くすのではなく言い替える。数字の代わりに「電源を入れ直してください」と、利用者にできることを書く。その時は本体の字を読めないことがあるので、文は絵にしてプログラムに入れる。
- 確かめ方: 調査用の版と絵を全部比べ、**違う絵が、外した物だけか**を1枚ずつ見る(441枚のうち10枚)。計測が使えないので、速さは同じ場面を模型で両方走らせて比べる(平均の差 0.04ms 以内 [予])。プログラムの中に、診断の文字が残っていないかも探す。
- プログラムと変数は約110KB小さくなり、その分メモリーに余裕ができた。
- 調査用の版は捨てない。完成版で不具合が出た時、同じ操作を調査用の版で試せば原因を調べられる。

**English**

[FINAL](FINAL.md)

- **Keep one source and separate the versions with a switch at build time (`FINAL=1`).** The version for investigation can then be built at any time.
- List every entrance before removing anything. Besides button combinations, we still had a viewing mode from the earliest development, a small technical line on a settings screen, text during startup, and tests triggered by a settings file on the disc.
- **Code the game needs is mixed into the diagnostics.** Removing these along with them breaks things:
  - Giving back read-ahead data and city blocks and trying again when memory cannot be allocated
  - Discarding output to the serial port (without it, every letter waits about 87 microseconds)
  - The watchdog for hangs, and the message shown when there is no disc
  - The order in which the first file is opened (that is where the disc is set up)
- Reword the stop screen instead of removing it. In place of numbers, write what the user can do: "please switch the console off and on again". The console's font may be unreadable at that moment, so put the text into the program as a picture.
- How to check: compare every picture with the investigation version and look one by one at whether **only what was removed differs** (10 of 441 pictures). Since the built-in measurement is gone, run the same scenes of both versions in the model to compare speed (averages within 0.04 ms [Model]). Also search the program for leftover diagnostic text.
- Program and variables became about 110 KB smaller, which leaves that much more free memory.
- Do not throw the investigation version away. If a fault shows up in the finished version, repeating the same actions in the investigation version lets you find the cause.

## 14. 次の移植での順番 / The order for the next port

1. 起動する小さなイメージを作り、実機で確かめる(3章)。段階の色、赤い画面、計測とQRコードもここで入れる。
2. 実機で基本の値を測る: 頂点の送信、全画面の半透明、テクスチャの縮小、ディスクの速さ。モデルの定数にする。
3. データの形式を全ファイルで読み切り、変換を1つの命令にまとめる。
4. ビデオメモリー、RAM、音声RAMの割り当て表を作る。
5. 街を1つ、流し込みで表示する。同時にPC版と自動の比較検査を作る。
6. 元の機械語と比べながら、車、当たり判定、カメラを移す。
7. 入力と音を元の規則に合わせる。ここまでで一度、人に遊んでもらう。
8. 規則、客、ほかの車、メニュー、保存を足す。取り込むたびに比較検査を通す。
9. 数千か所を調べて重い場所を直す。長時間と故障の試験を回す。
10. 本物のボタン入力で長く遊び、始め直しをくり返す。大きなメモリーを取る所を全部確かめる。**配る前に、配る物そのもので**もう一度行う。
11. 実機の計測を、続けて数回通す。残ったエラーは、害があるかを先に確かめてから、直すか決める。
12. 診断機能を外した完成版を作り、調査用の版と比べ、実機で最後に1回確かめる(13章)。

**English**

1. Make a small image that starts, and confirm it on the console (chapter 3). Put in the stage colours, the red screen, the measurement and the QR code here.
2. Measure the basic values on the console: sending vertices, full-screen translucency, shrinking textures, disc speed. Use them as the constants of the model.
3. Read every file of every data format to its end, and gather the conversion into one command.
4. Make allocation tables for video memory, RAM and sound RAM.
5. Show one city by streaming. Make the PC version and the automatic comparison tests at the same time.
6. Port car, collision and camera while comparing them with the original machine code.
7. Match input and sound to the original rules. Have someone play it at this point.
8. Add rules, customers, other cars, menus and saving. Run the comparison tests at every merge.
9. Check thousands of places and fix the heavy ones. Run the long-session and fault tests.
10. Play for a long time with real button input, restarting again and again. Check every place that allocates large memory. **Before handing out, do it once more with exactly what will be handed out.**
11. Pass several console measurements in a row. For errors that remain, first find out whether they do harm, then decide whether to fix them.
12. Make the finished version without diagnostics, compare it with the investigation version, and check it one last time on the console (chapter 13).

## 15. まだ分かっていないこと / What we still do not know

- 15回目のディスクの読み取りの失敗(7回)の原因。
- 起動の3つの違いのうち、どれが決め手か。
- AICAの復号器の254/256と、ループの終わりの数え方。
- 断片化の直しが、実機でも同じように効くか。数時間続けて遊んだ記録は無い。
- クレイジーXの、実機で測っていない19ステージの速さ。
- 本物の振動パック、本物のGD-ROMドライブ、CD-Rでの動き。試したのはGDEMUだけ。
- コンポジットのテレビでの見え方。測ったのはVGAだけ。

**English**

- The cause of the disc read failures (7) in the 15th set.
- Which of the three boot differences was decisive.
- The 254/256 of the AICA decoder, and how it counts the end of a loop.
- Whether the fragmentation fix works equally well on the console. There is no record of several hours of continuous play.
- The speed of the 19 Crazy X stages not measured on the console.
- Behaviour with a real vibration pack, a real GD-ROM drive and CD-R. We have tried GDEMU only.
- How it looks on a composite TV. We have measured VGA only.

### 答えが出た物 / Answered since

| 前の問い | 答え |
|---|---|
| 描画のエラーの割り込みの種類と原因 | 0203 は見かけだけ、0200 は半透明の集まりすぎ。どちらも害は無い [実] (6章) |
| 11回目と12回目で軽くした場所の速さ | 13回目から18回目まで、測った30か所の平均はすべて60コマの内 [実] |
| ビデオメモリーの2つの組の、どちらに置くと速いか | 入れ替えても、CPUの差は 0.04ms、GPUの差は 0.20ms まで。同じ設定で2回測った時の差より小さく、違いは見えない [実] ([CONSOLE13](CONSOLE13.md)) |
| 時計の飛びの直しが実機で効くか | 飛びは 0.0ms [実] |

最新の状態は [ISSUES](ISSUES.md) を見る。

**English**

| Earlier question | Answer |
|---|---|
| Types and causes of the rendering error interrupts | 0203 is only apparent; 0200 is too many translucent triangles in one place. Both are harmless [HW] (chapter 6) |
| Speed of the places made lighter in the 11th and 12th sets | From the 13th to the 18th set, the averages of all 30 measured places were within 60 fps [HW] |
| Which of the two banks of video memory is faster | Swapping them changes the CPU time by 0.04 ms and the GPU time by up to 0.20 ms. That is less than the difference between two runs with the same setting, so no difference can be seen [HW] ([CONSOLE13](CONSOLE13.md)) |
| Whether the fix for the clock jump works on the console | The jump is 0.0 ms [HW] |

See [ISSUES](ISSUES.md) for the latest state.
