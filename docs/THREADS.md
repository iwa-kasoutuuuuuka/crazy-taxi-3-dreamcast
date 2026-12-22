# 同時に動くもの (スレッド・割り込み・ロック)

ソースを読んでまとめた表。「試験済み」と書いた所だけ、PC の試験 (最後の節) で確かめた。

## スレッド (KallistiOS 2.2.2、優先度は全部 10)

| 名前 | 場所 | すること | 起こし方 / 終わり方 |
|---|---|---|---|
| main | viewer.c | ゲーム、描画、`aud_update`、メニュー、読み込み | — |
| disc | viewer.c `io_thread` | `sound_io` → `vo_io` (`read_pass`) → `read_land` → 街のチャンク 1 個 (`io_chunk`) | `io_sem` / 終わらない |
| card | progress.c | メモリーカード。リプレイの保存も `prog_call` でここ | `go`/`jst` / 終わらない |
| movie | movie.c `read_thread` | 動画ファイルの先読み | `sem`、`quit` を立てて join。閉じるのは join の後 |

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

- `sound.c lock`: 曲とせりふを開く・足す・閉じる。disc スレッドは読んでいる間も持つので、main は場面の切り替え (`sound_quiet`、`sound_city`、`sound_scene(-1)`) でだけ取る。運転中は取らない。
- `audio.c slock`: `aud_stream_close` と `aud_update`。main は trylock なので待たない。
- `viewer.c io_lock`: `fd` の seek と read の組。

## 共有する変数

| もの | 書く側 → 読む側 | 守り方 |
|---|---|---|
| ストリームの輪 `wr`,`in` / `rdp` | 開いた側 1 つ → main | 書く側が 1 つだけなら安全。`__sync_synchronize` の後に `in` を書く |
| ストリーム 0 と 3 (曲) | disc (開くのは main のことも) | `sound.c lock` |
| ストリーム 1 | せりふ = disc、動画と観客 = main | **開いた側だけが足す**。`speech_low()` は `speech` が開いている時だけ真 |
| ストリーム 2 (歓声) | main だけ | — |
| `io_chunk`、`land_ask` | main が頼み、disc が -1 に戻す | -1 以外の間、main は触らない |
| `say_want`、`long_want` | main → disc | volatile。頼みが重なると古い方が消えることがある |
| `vo.job` | main ↔ disc | volatile。切り替えの前に `pass_wait` |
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
- 模型なので、実機の速さや音の質は確かめられない。card スレッドと `read_land` は入っていない。
