"""元のゲームに無い日本語の文 (docs/DEST.md)。ja_own.png の 1 行 24 画素が 1 文で、並びは下の OWN のとおり。convert_ja.py が読む。
文を変えた時だけ: python ja_own.py [書体.ttc]      既定は BIZ UDPGothic Bold (Windows に入っている。SIL OFL の公開版 BIZUDPGothic-Bold.ttf でも同じ)"""
import os, sys
PNG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ja_own.png"); ROW = 24; TOP = 3      # 元の絵と同じく、漢字の上端が行の頭から 1 画素目に来るように読む
OWN = {
    "CARD": "メモリーカード", "NOCARD": "メモリーカードがありません。", "REMOVED": "メモリーカードが抜かれました。", "FORMAT": "メモリーカードが初期化されていません。", "CHANGED": "メモリーカードが交換されました。",
    "GONE": "このリプレイはもうありません。", "BROKEN": "このリプレイは壊れています。", "NEWER": "新しいバージョンで作られたリプレイです。", "CANCEL": "中止しました。何も変更していません。", "MEM": "メモリーが足りません。", "NOUSE": "メモリーカードを使用できません。",
    "TAGNEW": "新しいバージョン", "TAGBAD": "壊れています", "ROOM": "使えるブロック数", "BEST": "そのまま", "SMALL": "小さくする", "TINY": "小さくする (ほかの車なし)", "NOROOM": "空きが足りません",
    "ALL": "全部", "LAST": "最後の", "LASTABOUT": "最後の約", "ABOUT": "約", "PACK": "ファイルを小さくしています。", "SAVED": "リプレイを保存しました。", "ERASED": "リプレイを消去しました。", "FILER": "本体のメニューの「ファイル」で消去してください。",
    "MORE": "ほかに", "HON": "本", "WAIT": "お待ちください。", "STOPPING": "中止しています。", "STOP": "Bボタンで中止", "KEEPIN": "メモリーカードを抜いたり、電源を切ったりしないでください。",
    "NODISC": "ディスクを元に戻してください。  START: 本体のメニュー", "OTHER": "別のディスクです。",
    # SAVE & LOAD の画面と知らせ、OPTIONS の開放の行
    "S_NOCARD": "メモリーカードがありません。", "S_WAIT": "お待ちください。", "S_HERE": "このゲームはここに保存されています。", "S_ANOTHER": "別のゲームデータがあります。", "S_NONE": "ゲームデータはありません。", "S_NEWER": "新しいバージョンのゲームデータです。", "S_OVER": "ゲームデータを上書きしますか？", "S_LOAD": "ゲームデータを読み込みますか？",
    "S_LOSE": "保存していない変更は失われます。", "S_REPLACE": "今の記録と設定は置き換わります。", "S_AUTO": "自動保存:", "S_AUTOOFF": "自動保存: オフ", "S_SAVED": "ゲームを保存しました。", "S_LOADED": "ゲームを読み込みました。", "O_ALL": "最初から全開放", "O_RULES": "原作どおり",
    # 運転手の画面の乗り物、リプレイの操作の案内、下の1行の知らせ
    "X_TAXI": "X: タクシー", "X_BIKE": "X: 自転車", "X_BABY": "X: ベビーカー", "X_HORSE": "X: 馬車", "R_KEYS": "A B X Y L R: カメラ   スティック: 速さ   START: 一時停止", "R_TAPE": "スティック: 速さ   スティック下: 表示   START: 一時停止",
    "N_DEMO": "デモンストレーション   STARTボタンを押してください。", "N_LOADING": "読み込み中です。", "N_VIEW": "Xボタン: 視点の確認",
}
def load():
    import numpy as np
    from PIL import Image
    a = np.asarray(Image.open(PNG).convert("L")).astype(float); assert a.shape[0] == ROW * len(OWN), "ja_own.png と文の数が違う: ja_own.py を動かす"
    return {k: a[ROW * i + TOP:ROW * (i + 1)] for i, k in enumerate(OWN)}
def main():
    from PIL import Image, ImageDraw, ImageFont
    fn = sys.argv[1] if len(sys.argv) > 1 else "C:/Windows/Fonts/BIZ-UDGothicB.ttc"; f = ImageFont.truetype(fn, 15, index=1 if fn.lower().endswith(".ttc") else 0)
    im = Image.new("L", (512, ROW * len(OWN))); d = ImageDraw.Draw(im)
    for i, t in enumerate(OWN.values()): assert f.getlength(t) < 508, t; d.text((2, ROW * i + TOP + 14), t, font=f, fill=255, anchor="ls")
    im.save(PNG, optimize=True); print(PNG, im.size, f.getname())
if __name__ == "__main__": main()
