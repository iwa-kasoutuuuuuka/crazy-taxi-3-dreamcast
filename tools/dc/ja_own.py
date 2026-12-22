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
