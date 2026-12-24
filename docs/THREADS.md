# 同時に動くもの (スレッド・割り込み・ロック)

ソースを読んでまとめた表。「試験済み」と書いた所だけ、PC の試験 (最後の節) で確かめた。

## スレッド (KallistiOS 2.2.2、優先度は 10。先読みは急ぐ間だけ 9)

| 名前 | 場所 | すること | 起こし方 / 終わり方 |
|---|---|---|---|
| main | viewer.c | ゲーム、描画、`aud_update`、メニュー、読み込み | — |
| disc | viewer.c `io_thread` | `sound_io` → `vo_io` (`read_pass`) → `read_land` → 街のチャンク 1 個 (`io_chunk`) | `io_sem` / 終わらない |
| 先読み | viewer/readahead.c `work` | 次の画面のファイルを 128 KB ずつメイン RAM へ (`LOAD.md`)。ファイルは開かず、セクタだけを読む | `change` / 終わらない |
| card | progress.c | メモリーカード。リプレイの保存も `prog_call` でここ | `go`/`jst` / 終わらない |
| movie | movie.c `read_thread` | 動画ファイルの先読み | `sem`、`quit` を立てて join。閉じるのは join の後 |
| (起動時だけ) | viewer.c `banks_thread` | ロゴの間に効果音を音のメモリーへ写す | `banks_stop` を立てて join |

## 割り込みの中で動くもの

| 場所 | すること | 注意 |
|---|---|---|
| crash.c `on_vblank` | 見張り (`crash_watchdog`)。0 になると赤い画面 | 待つ側は、待ちが長くなる前に値を入れ直す |
| diag.c `on_vblank` | ログをシリアルへ | — |
| fs_iso9660 → disc.c `__wrap_cdrom_get_status` | ふたの見張り。`lost`、`seen` を書く | ロックは取れない |
| KOS `cdrom_vblank`、G1 DMA | 読み込みの終わり (`dma_done`) | — |
| maple | コントローラー、振動、VMU | — |

## ロックと順番

いつも左から右へ取る。逆の順番は、読んだ範囲では見つからなかった。

    sound.c lock → gdrom.c disc_lock → KOS cache_mutex → _g1_ata_mutex
    sound.c lock → audio.c slock
    gdrom.c disc_lock → KOS cache_mutex → readahead.c lock

- `sound.c lock`: 曲とせりふを開く・足す・閉じる。disc スレッドは読んでいる間も持つので、main は場面の切り替え (`sound_quiet`、`sound_city`、`sound_scene(-1)`) でだけ取る。運転中は取らない。
- `readahead.c lock`: 一番内側。ドライブが読んでいる間は放す。`malloc` が失敗した時の `ra_give` もこれだけを取る。
- `audio.c slock`: `aud_stream_close` と `aud_update`。main は trylock なので待たない。
- `viewer.c io_lock`: `fd` の seek と read の組。

## 共有する変数

| もの | 書く側 → 読む側 | 守り方 |
|---|---|---|
| ストリームの輪 `wr`,`in` / `rdp` | 開いた側 1 つ → main | 書く側が 1 つだけなら安全。`__sync_synchronize` の後に `in` を書く |
| ストリーム 0 と 3 (曲) | disc (開くのは main のことも) | `sound.c lock` |
| ストリーム 1 | せりふ = disc、動画と観客 = main | **開いた側だけが足す**。`speech_low()` は `speech` が開いている時だけ真 |
| ストリーム 2 (歓声) | main だけ。データは disc がカウントダウンの間に読む (`stage_sound_more`) | 大きさ、壁、ポインターの順に書く。次の読み込みの前に `late_go` が 0 になるのを待つ |
| `io_chunk`、`land_ask` | main が頼み、disc が -1 に戻す | -1 以外の間、main は触らない |
| `say_want`、`long_want` | main → disc | volatile。頼みが重なると古い方が消えることがある |
| `vo.job` | main ↔ disc | volatile。切り替えの前に `pass_wait` |
| `land_buf`、`land_got` | disc → main | `land_ask` が -1 の間だけ main が読む。読めなかった時は `land_got` を -1 にして、main がもう一度頼む |
| チャンクの `slot[i].state` | main が 1、disc が 2 か 3 | データの後に書く。CPU が 1 個なので、普通の int で足りる |
| `V[].on`,`slot`、`VS[]` (せりふの置き場) | main ↔ disc | 選ぶ所は `irq_disable`。RAM に置いた行は main、ほかは disc が読む (`filling[2]`) |
| `replay_card.c` の `B` | main ↔ card | `st` が 1 の間は card だけが触る (`done` と `cancel` を除く) |
| `lost` | 割り込み、disc → main | main だけが `disc_wait` で 0 に戻す |

## 守ること

1. 1 つのストリームに 2 つのスレッドから足さない。長さの計算が負になり、終わらないループになる。
2. 別のスレッドを待つ前に `crash_watchdog` に余裕を持たせる。ドライブの初期化は 11 秒かかることがある。
3. main 以外は、ディスクが無い間 (`disc_give_up()`) 読み直さずにすぐ戻る。main がその終わりを待っていることがある。
4. 読み込みの失敗を「ずっと失敗」にしない。ディスクは戻ってくる。

## 試験

`build/work_threads/test`: 本物の audio.c、sound.c、stage_sound.c、carsound.c、voice.c、movie.c、gdrom.c、disc.c を PC の pthread で動かす。音のチップ、ドライブ、viewer.c のスレッドの部分は模型。

- `build.sh 名前 ソース [オプション]`、`run.sh 名前 場面`。場面: `speech` `lid` `bad` `wait` `skip` `filmlid` `soak`
- `speech_low()` と `FIFO` の確認を両方とも外すと、`speech` で観客のストリームの停止が再現する。
- 模型なので、実機の速さや音の質は確かめられない。

`build/work_threads/full`: 本物の viewer.c とゲーム全体、card スレッド、KOS の vmufs.c を pthread で動かす。カード、ふた、ドライブ、コントローラー、絵を出す所は模型。

- `b.sh 名前 ソース [オプション]`、`camp.sh 記録名 < 一覧` (4 本ずつ)。曲の順番は `songs.py`、カードだけの試験は `cards.sh`、TSan は `tsan3.sh` と `races.py`。
- 行き先の絵は `LANDLID=n`、`LANDBAD=n` で、読む瞬間にふたを開けたり、読めなくしたりできる。
- わざと壊したソース (`mut.sh`: 曲を 1 つ飛ばす) を曲の検査が見つけることを確かめた。

## ThreadSanitizer の報告

TSan は `__sync_synchronize` と「CPU が 1 個」を知らないので、正しい所も報告する。`volatile` を `_Atomic` にした写しで出た報告は次の組だけ。下の旗もアトミックにすると、`sound_ms` (記録に出す数字だけ) と試験の道具の分しか残らない。

| 組 | 判断 |
|---|---|
| チャンクの中身と `slot[].state` | state は中身の後。CPU 1 個なら順番どおり見える |
| `aud_stream_ms`、`aud_stream_left_ms` と `pump`、`put_frame`、`aud_stream_fill` | 数フレームのずれ。早く起こすか、少し早く次の曲を開くだけ |
| `song_over` (main) と `open_song` (`cur`、`tries`) | main では disc を起こすかどうかだけに使う。決めるのはロックの中 |
| `aud_vox_load` と `vstop`、`slot_of` | 止まりかけの声の場所を「使用中」と見るだけ |
| `have_pass` と `read_pass` | `pass_wait` で仕事が無いことを確かめてから変える |
| `dev()` とカードの抜き差し | KOS の `valid`。構造体は解放されない |

## 直せない所 (KOS の動き)

`vmu_block_write` は失敗すると、中で 4 回まで書き直す (模型では 0.7〜0.9 秒)。その間にカードを抜いて別のカードを差すと、1 ブロックが別のカードに書かれ、ほかのゲームのファイルを壊すことがある。
`replay_card.c` の `same()` は次のブロックから先を止めるが、この 1 ブロックは防げない。模型では、差し替えが 0.3〜0.6 秒だと起き (0.47〜0.73 秒後の書き込み)、1 秒以上なら約 5400 回の抜き差しで 0 件。
