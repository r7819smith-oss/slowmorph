#!/usr/bin/env python3
"""Turn the Genvolve guides (docs/*.md) into printable PDFs.

    pip install markdown            # once
    python3 tools/docs/make_pdf.py OUTDIR

Writes OUTDIR/Genvolve-User-Guide.pdf, Genvolve-Developer-Guide.pdf and Genvolve-Handover.pdf
with headless Chromium (Playwright). Links to other repo files become GitHub
links; links inside a guide stay clickable in the PDF.
"""
import pathlib, re, subprocess, sys, tempfile, datetime

import markdown

HERE = pathlib.Path(__file__).resolve().parents[2]          # sequencer/
REPO = "https://github.com/r7819smith-oss/slowmorph/blob/main/sequencer/"
GUIDES = [("docs/USER_GUIDE.md", "Genvolve-User-Guide.pdf"),
          ("docs/DEVELOPER_GUIDE.md", "Genvolve-Developer-Guide.pdf"),
          ("docs/HANDOVER.md", "Genvolve-Handover.pdf")]

CSS = """
@page { size: A4; margin: 16mm 15mm 18mm 15mm; }
body { font: 10.5pt/1.45 -apple-system, "Helvetica Neue", Arial, sans-serif; color: #1d1d1f; }
h1 { font-size: 24pt; margin: 0 0 4mm; color: #0b5d4b; }
h2 { font-size: 15pt; margin: 9mm 0 3mm; padding-bottom: 1.5mm; border-bottom: 2px solid #0b5d4b; color: #0b5d4b; break-after: avoid; }
h3 { font-size: 12pt; margin: 5mm 0 2mm; break-after: avoid; }
p, li { orphans: 3; widows: 3; }
table { border-collapse: collapse; width: 100%; margin: 2mm 0 4mm; font-size: 9.5pt; break-inside: auto; }
tr { break-inside: avoid; }
th, td { border: 1px solid #cfd8d5; padding: 1.4mm 2mm; vertical-align: top; text-align: left; }
th { background: #e8f2ef; }
code { font: 9pt Menlo, Consolas, monospace; background: #f2f4f3; padding: 0 1mm; border-radius: 1mm; }
pre { background: #f2f4f3; padding: 3mm; border-radius: 2mm; font-size: 7.4pt; line-height: 1.3; overflow: hidden; white-space: pre; break-inside: avoid; }
pre code { background: none; padding: 0; }
a { color: #0b5d4b; text-decoration: none; }
hr { border: 0; border-top: 1px solid #cfd8d5; margin: 5mm 0; }
.stamp { color: #667; font-size: 9pt; margin-bottom: 6mm; }
"""

def to_html(md_text, title):
    md_text = re.sub(r"\]\((\.\./)?(README\.md|NOTES\.md)(#[^)]*)?\)",
                     lambda m: "](" + REPO + m.group(2) + (m.group(3) or "") + ")", md_text)
    md_text = re.sub(r"\]\(((USER|DEVELOPER)_GUIDE\.md|HANDOVER\.md|ableton-starter-pack\.md)\)",
                     lambda m: "](" + REPO + "docs/" + m.group(1) + ")", md_text)
    md_text = re.sub(r"\]\(\.\./(mac/[^)]+)\)", lambda m: "](" + REPO + m.group(1) + ")", md_text)
    body = markdown.markdown(md_text, extensions=["tables", "fenced_code", "toc"],
                             extension_configs={"toc": {"slugify": slug}})
    stamp = datetime.date.today().strftime("%-d %B %Y")
    body = body.replace("</h1>", f"</h1><div class=stamp>{stamp}</div>", 1)
    return f"<!doctype html><meta charset=utf-8><title>{title}</title><style>{CSS}</style>{body}"

def slug(value, sep):   # GitHub-style anchors, so the Contents links work
    value = re.sub(r"[^\w\- ]", "", value.strip().lower())
    return value.replace(" ", "-")

JS = """
const { chromium } = require('playwright');
(async () => {
  const [src, out] = process.argv.slice(2);
  const b = await chromium.launch();
  const p = await b.newPage();
  await p.goto('file://' + src);
  await p.pdf({ path: out, format: 'A4', printBackground: true, displayHeaderFooter: true,
    headerTemplate: '<span></span>',
    footerTemplate: '<div style="font-size:8px;width:100%;text-align:center;color:#888">Genvolve · <span class=pageNumber></span> / <span class=totalPages></span></div>',
    margin: { top: '16mm', bottom: '18mm', left: '15mm', right: '15mm' } });
  await b.close();
})();
"""

def main():
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        js = pathlib.Path(tmp) / "pdf.js"
        js.write_text(JS)
        for md, pdf in GUIDES:
            text = (HERE / md).read_text()
            title = text.splitlines()[0].lstrip("# ")
            html = pathlib.Path(tmp) / (pdf + ".html")
            html.write_text(to_html(text, title))
            subprocess.run(["node", str(js), str(html), str(out / pdf)], check=True)
            print("wrote", out / pdf)

if __name__ == "__main__":
    main()
