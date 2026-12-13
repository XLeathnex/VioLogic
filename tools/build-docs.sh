#!/bin/bash
# Builds docs/VioLogic-Dokumentation.pdf from the chapters in docs/dokumentation/.
#
#   tools/build-docs.sh [output.pdf]
#
# Each chapter is a Markdown file (NN-name.md or NNx-name.md, in file name order) that pandoc turns into
# HTML; diagrams are inline SVG in raw HTML blocks. The chapters are numbered, a table of
# contents with page numbers is made, and Chromium (Playwright) prints A4 pages:
#   1. the body (contents + chapters) with invisible page marks in every heading,
#   2. pdftotext finds the page of each mark, the contents get their page numbers,
#   3. the body again without the marks (they are out of the flow: the pages stay the same),
#   4. the title page on its own (no margins, no footer), then pdfunite puts both together.
# Needs: pandoc, node with playwright (NODE_PATH), pdftotext and pdfunite (poppler).
# DOC_DATE=13.12.2026 fixes the date on the title page (default: today).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/docs/dokumentation"
OUT="${1:-$ROOT/docs/VioLogic-Dokumentation.pdf}"
case "$OUT" in /*) ;; *) OUT="$PWD/$OUT" ;; esac
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

VERSION="$(sed -n 's/^project(ViolinMIDI VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
DATUM="${DOC_DATE:-$(date +%d.%m.%Y)}"

for tool in pandoc node pdftotext pdfunite; do
    command -v "$tool" >/dev/null || { echo "build-docs: $tool fehlt" >&2; exit 1; }
done

# 1. the chapters as HTML fragments
for f in "$SRC"/[0-9][0-9]*-*.md; do
    pandoc -f markdown+fenced_divs+bracketed_spans-implicit_figures -t html5 --no-highlight \
        "$f" -o "$WORK/$(basename "${f%.md}").html"
done

# 2. assemble, number, paginate, print
node - "$SRC" "$WORK" "$OUT" "$VERSION" "$DATUM" "$ROOT" <<'JS'
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const [src, work, out, version, datum, root] = process.argv.slice(2);
const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;');

// --- number the headings, collect the contents
const files = fs.readdirSync(work).filter((f) => /^\d\d[a-z]?-.*\.html$/.test(f)).sort();
let chapter = 0, appendix = 0, mark = 0;
// a chapter may go on in the next file (05a-…, 05b-… without a level-1 heading): the counters carry over
let label = '', h2 = 0, h3 = 0;
const toc = [];
const chapters = files.map((file) => {
  let html = fs.readFileSync(path.join(work, file), 'utf8');
  html = html.replace(/<h([1-3])([^>]*)>([\s\S]*?)<\/h\1>/g, (all, level, attrs, inner) => {
    level = Number(level);
    const classes = (attrs.match(/class="([^"]*)"/) || [, ''])[1].split(/\s+/);
    let id = (attrs.match(/id="([^"]*)"/) || [, ''])[1];
    if (!id) { id = 'h' + (++mark); attrs += ` id="${id}"`; }
    let nr = '';
    if (!classes.includes('nonum')) {
      if (level === 1) {
        label = classes.includes('anhang') ? String.fromCharCode(65 + appendix++) : String(++chapter);
        h2 = 0; h3 = 0; nr = label;
      } else if (level === 2) { h2++; h3 = 0; nr = `${label}.${h2}`; }
      else { h3++; nr = `${label}.${h2}.${h3}`; }
    }
    const key = `@@P${toc.length}@@`;
    const text = inner.replace(/<[^>]+>/g, '');
    if (level <= 2) toc.push({ level, nr, text, id, key });
    const pm = level <= 2 ? `<span class="pm">${key}</span>` : '';
    const nrHtml = nr ? `<span class="nr">${nr}</span>` : '';
    return `<h${level}${attrs}>${pm}${nrHtml}${inner}</h${level}>`;
  });
  return html;
});

const tocHtml = (pages) => {
  const items = toc.map((t, i) => {
    const page = pages ? (pages[i] ?? '') : '000';
    return `<li class="t${t.level}"><span class="nr">${t.nr}</span><a class="titel" href="#${t.id}">${t.text}</a>` +
           `<span class="punkte"></span><span class="seite">${page}</span></li>`;
  });
  return `<section class="toc"><h1 class="nonum">Inhalt</h1><ol>${items.join('\n')}</ol></section>`;
};

const page = (body, title) => `<!doctype html><html lang="de"><head><meta charset="utf-8">
<title>${esc(title)}</title><base href="file://${src}/">
<link rel="stylesheet" href="file://${src}/stil.css"></head><body>${body}</body></html>`;

const footer = `<div style="font-family: Inter, 'DejaVu Sans', sans-serif; font-size: 7.4pt; color: #7d838c; width: 100%;
  margin: 0 18mm 0 20mm; display: flex; justify-content: space-between; border-top: 0.5pt solid #d6d9de; padding-top: 2mm;">
  <span>VioLogic &ndash; Programm- und Architekturdokumentation &middot; Version ${version}</span>
  <span><span class="pageNumber"></span></span></div>`;

const titleHtml = fs.readFileSync(path.join(src, 'titel.html'), 'utf8')
  .replace(/\{\{VERSION\}\}/g, version).replace(/\{\{DATUM\}\}/g, datum);

(async () => {
  const browser = await chromium.launch();
  const ctx = await browser.newContext();
  const pg = await ctx.newPage();
  const bodyPdf = async (html, file) => {
    const htmlFile = path.join(work, 'body.html');
    fs.writeFileSync(htmlFile, html);
    await pg.goto('file://' + htmlFile, { waitUntil: 'load' });
    await pg.evaluate(() => document.fonts.ready);
    await pg.pdf({
      path: file, format: 'A4', printBackground: true, displayHeaderFooter: true,
      headerTemplate: '<div></div>', footerTemplate: footer,
      margin: { top: '19mm', bottom: '21mm', left: '20mm', right: '18mm' },
      outline: true, tagged: true,
    });
  };

  // pass 1: with marks, contents without numbers
  const pass1 = path.join(work, 'pass1.pdf');
  await bodyPdf(page(tocHtml(null) + chapters.join('\n'), 'VioLogic'), pass1);
  const text = execFileSync('pdftotext', ['-layout', pass1, '-'], { maxBuffer: 1 << 28 }).toString();
  const pages = text.split('\f');
  const found = toc.map((t) => {
    const i = pages.findIndex((p) => p.includes(t.key));
    return i >= 0 ? i + 1 : null;
  });
  const missing = toc.filter((t, i) => found[i] === null);
  if (missing.length) console.error('build-docs: no page found for', missing.map((t) => t.text).join(', '));

  // pass 2: numbers in the contents, no marks (absolutely placed: the layout stays)
  const final = (tocHtml(found) + chapters.join('\n')).replace(/<span class="pm">@@P\d+@@<\/span>/g, '');
  const pass2 = path.join(work, 'pass2.pdf');
  await bodyPdf(page(final, 'VioLogic – Programm- und Architekturdokumentation'), pass2);
  const count = (f) => (execFileSync('pdfinfo', [f]).toString().match(/Pages:\s+(\d+)/) || [, '?'])[1];
  if (count(pass1) !== count(pass2)) console.error(`build-docs: page count changed ${count(pass1)} -> ${count(pass2)}`);

  // the title page, without margins or footer
  const titleFile = path.join(work, 'titel.html');
  fs.writeFileSync(titleFile, page(titleHtml, 'VioLogic'));
  await pg.goto('file://' + titleFile, { waitUntil: 'load' });
  await pg.evaluate(() => document.fonts.ready);
  const titlePdf = path.join(work, 'titel.pdf');
  await pg.pdf({ path: titlePdf, format: 'A4', printBackground: true, margin: { top: '0', bottom: '0', left: '0', right: '0' } });
  await browser.close();

  execFileSync('pdfunite', [titlePdf, pass2, out]);
  console.log(`build-docs: ${out} (${Number(count(pass2)) + 1} Seiten, Version ${version})`);
})().catch((e) => { console.error(e); process.exit(1); });
JS
