# クレイジータクシー3 Dreamcast版
Xbox版のデータを解析し、KallistiOSで作り直しているDreamcast版。最終更新 2026-12-22。目標は全場面60fps。計画と経緯は [PLAN.md](PLAN.md)。

## 試し方
| イメージ | 形式 | 大きさ |
|---|---|---|
| `build/disc/gdemu/02/`(フォルダーごと) | **GDEMU用** GD-ROM、2352バイト/セクター(最新版) | 約247MB |
| `build/disc/gdi/ct3dc.gdi`(同じフォルダーの `track01`〜`03` も必要) | GD-ROM | 約157MB |
| `build/disc/ct3cd/ct3cd.cdi` | CD-R | 約180MB |

`gdemu` と `gdi` は最新版。`ct3cd.cdi` は1つ前の版で、隠し車種などは入っていない。Flycast v2.7(`emulator/flycast/flycast.exe`)では3つとも題名画面まで起動する。
**対象はGDEMU(実機)。まだ実機では一度も動かしていない。** `build/disc/gdemu/02` をSDカードの直下へ置く。`02` が使用済みなら空いている次の番号に変える(`01` はふつうメニュー用)。SDカードはFAT32の128GBが使える(利用者がGDEMUの実機で確認済み)。起動しなければ `ct3cd.cdi` を同じように番号のフォルダーへ入れて試す。

## 進み具合(全体で約92%、重みは目安)
課題と対策は [ISSUES.md](ISSUES.md)。

| 分野 | 状態 | 残り |
|---|---|---|
| 街の表示、運転、当たり判定、一般車、歩行者、小物 | 3都市で動く | 高速化、絵の総点検 |
| 通常モード(客、料金、時間、結果) | 遊べる。乗車から着席まで絵で確認 | 手に持つ物、運転手の身振り、乗車時のカメラ |
| 車と運転手 | 12台・12人と隠し車種3つ(人力車、乳母車、馬車)。運転手選択でX。今は最初から選べる(元は開放が必要) | 乳母車の客の向き |
| クレイジーX | 全25ステージ。ピン倒しの 2-F は、試験運転では70本中54本まで | 転がる球、UFO、歓声の音、1-B の専用カメラ |
| リプレイ | 直前の走り(約8分)と付属15本 | カードへの保存、近くの車の再現 |
| メニュー、設定、記録、メモリーカード | 動く。曲の選択と振動も効く | 日本語の案内文 |
| 音楽、効果音、声 | 元の音と波形で比較し、曲の出だしの乱れと大きすぎる音量を修正 | クレイジーXの専用音。**耳での確認はまだ** |
| 動画 | 起動時、街の紹介、街の中の大画面 | - |
| 終了後の場面 | エンディングとスタッフロール、開放の通知、GAME OVER | 元のポーズ画面、クレイジーXの地図 |

Flycastでの速さ: 測った場面(3都市、クレイジーX 1-F と 1-D など)はどれも約60fps。Flycastは描画の重さを再現しないので、**実機の速さの証拠にはならない**。計算による実機の予測([HWMODEL](HWMODEL.md))では、都市の約4分の1のフレームが60fpsに届かない(最大約20ミリ秒)。高速化の第2弾を進めている。

## 文書
- 計画と形式: [PLAN](PLAN.md) [FORMATS](FORMATS.md) [GAMEDATA](GAMEDATA.md) [DCPACK](DCPACK.md) [COL2](COL2.md)
- 運転: [PHYSICS](PHYSICS.md) [HIT](HIT.md) [CAMERA](CAMERA.md) [TRAFFIC](TRAFFIC.md)
- 絵: [RENDER](RENDER.md) [SCENERY](SCENERY.md) [FX](FX.md) [HARDWARE](HARDWARE.md) [HWMODEL](HWMODEL.md) [HWSAFE](HWSAFE.md) [SPEED](SPEED.md) [PVR_NOTES](PVR_NOTES.md) [DCSPLAT](DCSPLAT.md)
- 人と物: [CHARS](CHARS.md) [MOTION](MOTION.md) [PEDS](PEDS.md) [PASSENGER](PASSENGER.md)
- 遊び: [GAME](GAME.md) [MODES](MODES.md) [CRAZYX](CRAZYX.md) [CRAZYX2](CRAZYX2.md) [ENDING](ENDING.md) [REPLAY](REPLAY.md) [UI](UI.md) [OPTIONS](OPTIONS.md) [CARS12](CARS12.md) [MISC](MISC.md)
- 音と動画: [AUDIO](AUDIO.md) [AUDIOCHECK](AUDIOCHECK.md) [MOVIE](MOVIE.md)

## 解析用のツール
`python tools/xiso.py <ISO> extracted` で展開。`tools/gxmd.py`・`tools/col.py` は検証と統計、`tools/render.py`・`tools/street.py` は表示確認(numpy, pillow, moderngl)、`tools/pvr.py` はDC用テクスチャ変換の試作、`tools/residency.py` はRAM試算。

## Dreamcast版を作る手順
1. `python tools/dc/convert_city.py all`(街3つと車)、`python tools/dc/make_path.py`(走行経路)、`python tools/dc/convert_col.py ac`(`lv` `sa` も)と `python tools/dc/convert_col2.py`(圧縮した衝突)、`python tools/dc/convert_chars.py all`(人物)、`python tools/dc/convert_scenery.py`(空・海)、`python tools/dc/convert_walls.py`(見えない壁と復帰地点)、`python tools/dc/convert_game.py`(客と目的地)、`python tools/dc/convert_fx.py`(効果)、`python tools/dc/convert_audio.py all`(音声)。`physics_ref.c` `hit_ref.c` `camera_ref.c` を変えたら `python tools/dc/gen_physics_col2.py`… `build/data` へ
   続けて `python tools/dc/convert_traffic.py trf` と `pak`(一般車)、`python tools/dc/convert_props.py all`(歩行者と小物)、`python tools/dc/convert_chars.py subset build/data/chars/ped.mot --tags ped`、`python tools/dc/convert_cars.py`(12台)、`python tools/dc/convert_ui.py`・`convert_ui2.py`(画面の素材)、`python tools/dc/convert_movie.py`(動画)、`python tools/dc/convert_pass.py`・`convert_voice.py`(客の体、動き、声)、クレイジーXとリプレイは [CRAZYX](CRAZYX.md) と [REPLAY](REPLAY.md) の手順。その後で、Git Bashで `bash tools/dc/make_packs.sh PYTHON`(ディスク用の街データ、約2分)
2. WSLで `tools/setup/all_gdi.sh` … プログラムとエミュレーター用ディスクを `build/disc` へ。`TAGS="ac x0 r9"` で必要な物だけ作れる
   - `gdi` 題名から遊ぶ(動画と声を含む全部入り)、`menu` `menux` 自動でメニューを操作、`dash` 操作記録つき
   - `ac` `lv` `sa` 自動走行。3文字目は `a`〜`l` = 車、`m` `n` `o` = 隠し車種、`q` = 12秒で終わる回(例 `acq`)
   - `x0`〜`xo` クレイジーXの25ステージ、`e0`〜`e2` エンディング、`n0` 開放の通知、`r0`〜`r5` `ra`〜`ri` 付属リプレイ、`r9` 20秒走って自分の走りを再生
   - データは全部トラック3(高密度域)に置く。KallistiOS は低密度域を読むので、`src/dc/viewer/gdrom.c` が目次の読み込みを高密度域へ替える。40,000セクターの制限はもう無い
3. WSLで `tools/setup/host_viewer.sh`、続けて `python tools/dc/ta_render.py ac_00600` … PC上での検査
4. Git Bashで `bash emulator/run.sh gdi gdi/ct3dc.gdi 45 6` … Flycastで45秒動かし、画面とログを `emulator/work_gdi` へ。自分で遊ぶときは `emulator/flycast/flycast.exe` に `build/disc/gdi/ct3dc.gdi` を渡す

5. GDEMU用: `python tools/dc/make_gdemu.py`(`build/disc/gdi` から作る。EDC/ECCの検査つき)
6. CD-R用: WSLで `bash src/dc/game_images.sh`、続けて `python tools/dc/make_cdi.py build/work_disc/ct3cd.iso build/disc/ct3cd/ct3cd.cdi`(約180MB、中身は `.gdi` と同じ)。

## 操作
(OPTIONS の CONTROLLER SETTING で A / B 型を切替。下は A 型)
- メニュー: 十字キー、A 決定、B 戻る。題名で20秒待つとデモ。動画は START か A で飛ばす
- 運転手選択: 十字キーで運転手、X で乗り物(タクシー、人力車、乳母車、馬車)
- 運転: スティック、R アクセル、L ブレーキ、A Dギア、B Rギア、Y ホップ
- START 一時停止。停止中は B 題名へ、X 視点の確認(X 切替、Y 裏面消去、B 描画距離、スティックとトリガーで移動)
- リプレイ: A 追従、B 車体の6か所(十字キー)、X 周回、Y 道の先(上下で高さ)、R 前から、L 後ろ向き、スティック右で4倍、左で戻し、START 一時停止、停止中のB で一覧へ
