"""article.md -> article.html: open it in a browser, press the button, paste into the editor of note with the formatting.  python docs/note/make_html.py"""
import html, re
from pathlib import Path

here = Path(__file__).parent
title, body = (here / "article.md").read_text(encoding="utf-8").split("\n", 1)
title = title.removeprefix("# ")
inline = lambda s: re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", html.escape(s, quote=False))
out, kind, code = [], None, None


def close():
    global kind
    if kind: out.append(f"</{kind}>")
    kind = None


for line in body.split("\n"):
    if code is not None:
        if line == "```": out.append("<pre><code>" + html.escape("\n".join(code), quote=False) + "</code></pre>"); code = None
        else: code.append(line)
        continue
    m = re.match(r"(- |\d+\. )(.*)", line)
    if m:
        k = "ul" if m[1] == "- " else "ol"
        if kind != k: close(); out.append(f"<{k}>"); kind = k
        out.append(f"<li>{inline(m[2])}</li>"); continue
    close()
    if line == "```": code = []
    elif line.startswith("### "): out.append(f"<h3>{inline(line[4:])}</h3>")
    elif line.startswith("## "): out.append(f"<h2>{inline(line[3:])}</h2>")
    elif line: out.append(f"<p>{inline(line)}</p>")
close()
assert code is None, "a code block is not closed"

(here / "article.html").write_text(f"""<!DOCTYPE html>
<html lang="ja"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>{html.escape(title)}</title>
<style>body{{max-width:680px;margin:0 auto;padding:24px 16px;font:16px/1.9 sans-serif;color:#222;background:#fff}}h2{{margin-top:2.2em}}h3{{margin-top:1.6em}}
pre{{background:#f3f3f3;padding:12px;overflow-x:auto;line-height:1.5;font-size:14px}}.bar{{position:sticky;top:0;background:#fff;padding:10px 0;border-bottom:1px solid #ccc}}button{{font-size:16px;padding:8px 14px;margin-right:8px}}</style></head>
<body><div class="bar"><button onclick="copy('title',this)">1. タイトルをコピー</button><button onclick="copy('body',this)">2. 本文をコピー</button></div>
<h1 id="title">{html.escape(title)}</h1>
<div id="body">
{chr(10).join(out)}
</div>
<script>function copy(id,b){{const s=getSelection(),r=document.createRange();r.selectNodeContents(document.getElementById(id));s.removeAllRanges();s.addRange(r);
const ok=document.execCommand('copy');s.removeAllRanges();const t=b.textContent;b.textContent=ok?'コピーしました':'失敗: 手で選んでコピーしてください';setTimeout(()=>b.textContent=t,2000)}}</script>
</body></html>
""", encoding="utf-8", newline="\n")
print(len(body), "characters,", len(out), "blocks")
