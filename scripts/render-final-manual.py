"""Render the OpenDAW Markdown manual as an offline site and six indexed PDFs."""
import argparse
from html import escape
from pathlib import Path
import re
import shutil
import sys
from urllib.parse import unquote, urlsplit

from bs4 import BeautifulSoup
from markdown_it import MarkdownIt
from reportlab.lib import colors
from reportlab.lib.enums import TA_LEFT
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (
    BaseDocTemplate, Frame, Image, KeepTogether, PageBreak, PageTemplate, Paragraph, Spacer, Table, TableStyle,
)
from reportlab.platypus.tableofcontents import TableOfContents


FILES = {
    'de': ('OpenDAW-1.0.1-Benutzerhandbuch-DE.pdf', 'OpenDAW-1.0.1-Schnellstart-DE.pdf',
           'OpenDAW-1.0.1-MCP-Referenz-DE.pdf'),
    'en': ('OpenDAW-1.0.1-User-Manual-EN.pdf', 'OpenDAW-1.0.1-Quickstart-EN.pdf',
           'OpenDAW-1.0.1-MCP-Reference-EN.pdf'),
}
MD = MarkdownIt('commonmark', {'html': False}).enable('table')
INK = colors.HexColor('#172433')
ACCENT = colors.HexColor('#116B64')
MEDIUM = colors.HexColor('#42596A')
PALE = colors.HexColor('#EAF4F2')
CSS = """html{color:#172433;background:#ecf0f3;font:16px/1.65 system-ui,sans-serif}
body{margin:0} header{background:#123433;color:#fff;padding:1rem max(5vw,1.3rem)}
header a{color:#fff;text-decoration:none;font-weight:650} main{max-width:68rem;margin:auto;padding:2rem max(4vw,1rem) 4rem;background:#fff}
h1,h2,h3{line-height:1.2;color:#123433;overflow-wrap:anywhere;scroll-margin-top:1rem}
h1{font-size:clamp(1.7rem,5vw,2.4rem)} h2{margin-top:2rem;border-top:1px solid #bfd4cf;padding-top:1.25rem}
h3{margin-top:1.65rem} a{color:#065e59} img{max-width:100%;height:auto;border-radius:.25rem;border:1px solid #c8d6d3}
table{width:100%;border-collapse:collapse;display:block;overflow:auto} th,td{border:1px solid #c6d9d4;padding:.55rem .65rem;text-align:left;vertical-align:top}
th{background:#e8f4f1} code{background:#edf4f3;padding:.08em .2em;overflow-wrap:anywhere}
pre{background:#eff5f5;padding:1rem;overflow:auto} pre code{padding:0} blockquote{margin:1rem 0;padding:.1rem 1rem;border-left:3px solid #16877e;background:#f2f7f6}
@media print{html,main{background:white}header{background:white;color:#123433}header a{color:#123433}a{color:inherit}}
"""


def slug(value):
    value = value.strip().casefold()
    value = re.sub(r'[^\w\s-]', '', value)
    return re.sub(r'\s+', '-', value)


def soup_for(source):
    soup = BeautifulSoup(MD.render(source.read_text(encoding='utf-8-sig')), 'html.parser')
    seen = set()
    for heading in soup.find_all(re.compile(r'^h[1-6]$')):
        anchor = slug(heading.get_text())
        unique = anchor
        repeat = 1
        while unique in seen:
            unique = f'{anchor}-{repeat}'
            repeat += 1
        seen.add(unique)
        heading['id'] = unique
    return soup


def website(source, output):
    shutil.copytree(source, output, dirs_exist_ok=True, ignore=shutil.ignore_patterns('*.pdf'))
    (output/'manual.css').write_text(CSS, encoding='utf-8')
    for path in sorted(source.rglob('*.md')):
        rel = path.relative_to(source)
        soup = soup_for(path)
        title = soup.h1.get_text() if soup.h1 else path.stem
        for link in soup.find_all('a', href=True):
            href = link['href']
            split = urlsplit(href)
            if not split.scheme and not split.netloc and split.path.lower().endswith('.md'):
                link['href'] = re.sub(r'\.md(?=([?#]|$))', '.html', href, count=1, flags=re.I)
        depth = '../' * (len(rel.parts) - 1)
        locale = 'en' if rel.parts[0] == 'en' else 'de'
        page = (f'<!doctype html>\n<html lang="{locale}"><head><meta charset="utf-8">'
                f'<meta name="viewport" content="width=device-width, initial-scale=1">'
                f'<title>{escape(title)}</title><link rel="stylesheet" href="{depth}manual.css"></head>\n'
                f'<body><header><a href="{depth}README.html">OpenDAW 1.0.1</a></header><main>\n'
                + str(soup) + '\n</main></body></html>\n')
        (output/rel.with_suffix('.html')).write_text(page, encoding='utf-8', newline='\n')


def audit_site(output):
    pages = {file: BeautifulSoup(file.read_text(encoding='utf-8'), 'html.parser') for file in output.rglob('*.html')}
    anchors = {file: {tag['id'] for tag in html.find_all(id=True)} for file, html in pages.items()}
    checked = 0
    for page, html in pages.items():
        for element in html.find_all(['a', 'img', 'link']):
            reference = element.get('src' if element.name == 'img' else 'href')
            if not reference:
                continue
            target = urlsplit(reference)
            if target.scheme or target.netloc:
                assert element.name == 'a' and target.scheme in ('https', 'http', 'mailto'), (page, reference)
                continue
            file = (page.parent/unquote(target.path)).resolve() if target.path else page
            assert file.is_relative_to(output) and file.is_file(), (page, reference)
            if target.fragment and file in pages:
                assert unquote(target.fragment) in anchors[file], (page, reference)
            checked += 1
    return len(pages), checked


def fonts(font_dir):
    filenames = ('regular.ttf', 'bold.ttf', 'italic.ttf', 'mono.ttf')
    for label, file in zip(('Body', 'BodyBold', 'BodyItalic', 'Code'), filenames):
        pdfmetrics.registerFont(TTFont(label, str(font_dir/file)))
    pdfmetrics.registerFontFamily('Body', normal='Body', bold='BodyBold', italic='BodyItalic', boldItalic='BodyBold')


def styles():
    body = ParagraphStyle('Body', fontName='Body', fontSize=9.6, leading=14.0, textColor=INK, spaceAfter=7,
                          alignment=TA_LEFT, splitLongWords=True)
    return {
        'body': body,
        'cover': ParagraphStyle('Cover', parent=body, fontName='BodyBold', fontSize=32, leading=38,
                                textColor=INK, spaceAfter=20),
        'subtitle': ParagraphStyle('Subtitle', parent=body, fontSize=12, leading=18, textColor=MEDIUM, spaceAfter=18),
        'h1': ParagraphStyle('Chapter', parent=body, fontName='BodyBold', fontSize=20, leading=27, textColor=ACCENT,
                             spaceBefore=12, spaceAfter=12, keepWithNext=True),
        'h2': ParagraphStyle('Topic', parent=body, fontName='BodyBold', fontSize=13.2, leading=18, textColor=ACCENT,
                             spaceBefore=10, spaceAfter=5, keepWithNext=True),
        'h3': ParagraphStyle('Tool', parent=body, fontName='BodyBold', fontSize=10.4, leading=15,
                             textColor=INK, spaceBefore=9, spaceAfter=4, keepWithNext=True),
        'small': ParagraphStyle('Small', parent=body, fontSize=8.5, leading=12.4, spaceAfter=4),
        'code': ParagraphStyle('Code', parent=body, fontName='Code', fontSize=8.1, leading=11.2,
                               backColor=PALE, borderPadding=6, spaceBefore=4, spaceAfter=9),
        'caption': ParagraphStyle('Caption', parent=body, fontSize=8.5, leading=12, textColor=MEDIUM, spaceAfter=9),
    }


def inline(node):
    if isinstance(node, str):
        return escape(node)
    value = ''.join(inline(child) for child in node.children)
    if node.name in ('strong', 'b'):
        return f'<b>{value}</b>'
    if node.name in ('em', 'i'):
        return f'<i>{value}</i>'
    if node.name == 'code':
        return f'<font face="Code">{value}</font>'
    if node.name == 'br':
        return '<br/>'
    if node.name == 'a':
        href = node.get('href', '')
        if href.startswith(('https://', 'http://')):
            return f'<link href="{escape(href, quote=True)}" color="#116B64">{value}</link>'
        return f'<font color="#116B64">{value}</font>'
    return value


def picture(source, img, sty):
    rel = unquote(img['src'])
    file = (source.parent/rel).resolve()
    image = Image(str(file))
    scale = min(493/image.imageWidth, 278/image.imageHeight, 1)
    image.drawWidth = image.imageWidth * scale
    image.drawHeight = image.imageHeight * scale
    return KeepTogether([image, Spacer(1, 5), Paragraph(escape(img.get('alt', '')), sty['caption'])])


def pdf_elements(source, kind, sty, skip_title):
    parsed = soup_for(source)
    story = []
    title_skipped = False
    for node in parsed.children:
        if not hasattr(node, 'name') or not node.name:
            continue
        if node.name in ('h1', 'h2', 'h3', 'h4'):
            if node.name == 'h1' and skip_title and not title_skipped:
                title_skipped = True
                continue
            key = node.name if node.name in sty else 'h3'
            heading = Paragraph(inline(node), sty[key])
            if (kind == 'manual' and node.name == 'h1') or (kind != 'manual' and node.name == 'h2'):
                heading.toc = (node.get_text(), f'{source.stem}-{node["id"]}')
            story.append(heading)
        elif node.name == 'pre':
            code = escape(node.get_text().strip()).replace('\n', '<br/>')
            story.append(Paragraph(code, sty['code']))
        elif node.name == 'table':
            rows = [[Paragraph(inline(cell), sty['small']) for cell in row.find_all(['td', 'th'], recursive=False)]
                    for row in node.find_all('tr')]
            if rows:
                columns = len(rows[0])
                grid = Table(rows, colWidths=[493/columns]*columns, repeatRows=1, hAlign='LEFT', splitByRow=True,
                             splitInRow=True)
                grid.setStyle(TableStyle([('BACKGROUND',(0,0),(-1,0),PALE), ('VALIGN',(0,0),(-1,-1),'TOP'),
                                          ('LINEBELOW',(0,0),(-1,-1),0.35,colors.HexColor('#C2D3D0')),
                                          ('LEFTPADDING',(0,0),(-1,-1),6), ('RIGHTPADDING',(0,0),(-1,-1),6)]))
                story += [grid, Spacer(1, 7)]
        elif node.name in ('ol', 'ul'):
            for index, item in enumerate(node.find_all('li', recursive=False), 1):
                marker = f'{index}. ' if node.name == 'ol' else '• '
                story.append(Paragraph(marker + inline(item), sty['small'] if kind == 'mcp' else sty['body']))
        elif node.name == 'blockquote':
            story.append(Paragraph(inline(node), sty['body']))
        elif node.name == 'p':
            if node.img:
                story.extend(picture(source, image, sty) for image in node.find_all('img'))
            else:
                value = node.get_text().strip()
                if ' · ' in value and len(value) < 130 and len(node.find_all('a')) >= 3:
                    continue
                story.append(Paragraph(inline(node), sty['small'] if kind == 'mcp' else sty['body']))
    return story


class ManualPDF(BaseDocTemplate):
    def __init__(self, path, title, lang):
        super().__init__(str(path), pagesize=A4, title=title, author='OpenDAW', leftMargin=51, rightMargin=51,
                         topMargin=58, bottomMargin=49)
        self.locale = lang
        self.addPageTemplates(PageTemplate(id='main', frames=[Frame(51, 49, 493, 735, leftPadding=0, rightPadding=0)],
                                           onPage=self.decorate))

    def decorate(self, canvas, document):
        width, height = A4
        canvas.setStrokeColor(colors.HexColor('#B9CFCB'))
        canvas.line(51, height-39, width-51, height-39)
        canvas.setFillColor(ACCENT)
        canvas.setFont('BodyBold', 9)
        canvas.drawString(51, height-31, 'OpenDAW 1.0.1')
        canvas.setFillColor(MEDIUM)
        canvas.setFont('Body', 8.5)
        canvas.drawRightString(width-51, 28, ('Seite ' if self.locale=='de' else 'Page ') + str(document.page))

    def afterFlowable(self, flowable):
        if hasattr(flowable, 'toc'):
            title, anchor = flowable.toc
            self.canv.bookmarkPage(anchor)
            self.canv.addOutlineEntry(title, anchor, level=0, closed=False)
            self.notify('TOCEntry', (0, title, self.page, anchor))


def pdf(source, output, lang, title, kind):
    sty = styles()
    document = ManualPDF(output, title, lang)
    toc = TableOfContents()
    toc.levelStyles = [ParagraphStyle('TOC', parent=sty['body'], leading=16, spaceAfter=4)]
    first = 'Deutsch' if lang == 'de' else 'English'
    story = [Spacer(1, 15), Paragraph(escape(title), sty['cover']), Paragraph(first, sty['subtitle'])]
    if kind == 'manual':
        cover = source/'assets'/('arranger.png' if lang == 'de' else 'ubuntu-arranger.png')
        image = Image(str(cover))
        width, height = image.imageWidth, image.imageHeight
        scale = min(493/width, 340/height)
        image.drawWidth, image.drawHeight = width*scale, height*scale
        story += [Spacer(1, 15), image, PageBreak()]
    story += [Paragraph('Inhaltsverzeichnis' if lang == 'de' else 'Contents', sty['h1']), toc, PageBreak()]
    if kind == 'manual':
        for section in sorted((source/lang).glob('[0-9][0-9]-*.md')):
            story.extend(pdf_elements(section, kind, sty, False))
    else:
        section = source/lang/('quickstart.md' if kind=='quickstart' else 'mcp-reference.md')
        story.extend(pdf_elements(section, kind, sty, True))
    document.multiBuild(story)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=lambda p: Path(p).resolve())
    parser.add_argument('font_dir', type=Path)
    parser.add_argument('--check-only', action='store_true')
    args = parser.parse_args()
    if not args.check_only:
        args.output.mkdir(parents=True, exist_ok=True)
        website(args.source, args.output)
        fonts(args.font_dir)
        for lang, files in FILES.items():
            titles = ('Benutzerhandbuch', 'Schnellstart', 'MCP-Referenz') if lang=='de' else ('User Manual', 'Quickstart', 'MCP Reference')
            for file, title, kind in zip(files, titles, ('manual', 'quickstart', 'mcp')):
                pdf(args.source, args.output/'PDF'/file, lang, title, kind)
                print(file, flush=True)
    count, links = audit_site(args.output)
    print(f'{count} offline HTML pages, {links} checked local links and images')


if __name__ == '__main__':
    main()
