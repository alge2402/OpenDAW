"""Render and audit the bundled manuals for local, script-free viewing."""

import argparse
from collections import Counter
import html
from html.parser import HTMLParser
import json
from pathlib import Path, PurePosixPath
import posixpath
import re
from urllib.parse import unquote, urlsplit, urlunsplit

from markdown_it import MarkdownIt


ROOT = Path(__file__).resolve().parents[1]
CSP = ("default-src 'none'; script-src 'none'; style-src 'unsafe-inline'; "
       "img-src 'self' file:; base-uri 'none'; form-action 'none'")
STYLE = """
:root { color-scheme: light dark; font: 17px/1.6 system-ui, sans-serif; }
body { margin: 0; }
main { max-width: 72rem; margin: auto; padding: 1.5rem clamp(1rem, 5vw, 4rem) 4rem; overflow-wrap: anywhere; }
h1, h2, h3 { line-height: 1.2; margin-top: 1.6em; }
h1 { margin-top: .5em; }
h2 { border-bottom: 1px solid GrayText; padding-bottom: .35em; }
a { text-underline-offset: .15em; }
a:focus-visible { outline: 2px solid LinkText; outline-offset: 3px; }
img { max-width: 100%; height: auto; }
table { border-collapse: collapse; max-width: 100%; }
td, th { text-align: left; vertical-align: top; border: 1px solid GrayText; padding: .35rem .65rem; }
pre { overflow-x: auto; padding: .75rem; background: color-mix(in srgb, CanvasText 8%, Canvas); }
code { font-size: .9em; }
blockquote { border-inline-start: .2rem solid GrayText; margin-inline-start: 0; padding-inline-start: 1rem; }
"""


def local_target(page, url, pages, assets, *, image):
    ref = urlsplit(url)
    if ref.scheme or ref.netloc:
        if not image and ref.scheme == 'https' and ref.netloc:
            return url, False
        raise ValueError(f'Unsupported resource in {page}: {url}')
    path = unquote(ref.path)
    if path.startswith('/') or '\\' in path or ref.query:
        raise ValueError(f'Expected a relative resource in {page}: {url}')
    target = posixpath.normpath(str(page.parent / path)) if path else page.as_posix()
    if image:
        if target not in assets or not target.endswith('.png') or ref.fragment:
            raise ValueError(f'Invalid image in {page}: {url}')
    else:
        if target in pages:
            if ref.fragment and unquote(ref.fragment) not in pages[target]:
                raise ValueError(f'Unknown heading in {page}: {url}')
            if path:
                ref = ref._replace(path=str(PurePosixPath(ref.path).with_suffix('.html')))
        elif target not in assets or ref.fragment:
            raise ValueError(f'Invalid link in {page}: {url}')
    return urlunsplit(ref), True


class Audit(HTMLParser):
    def handle_starttag(self, name, attrs):
        if name in {'script', 'iframe', 'object', 'embed', 'link', 'base', 'form', 'video', 'audio', 'source'}:
            raise ValueError(f'Unexpected active element: {name}')
        for attr, value in attrs:
            if attr.startswith('on') or attr in {'srcset', 'ping', 'poster', 'background'}:
                raise ValueError(f'Unexpected active attribute: {attr}')
            if attr == 'src' and (name != 'img' or urlsplit(value).scheme or urlsplit(value).netloc):
                raise ValueError(f'External resource: {value}')


def render(source, destination):
    markdown = MarkdownIt('commonmark', {'html': False}).enable('table')
    pages = {}
    assets = {path.relative_to(source).as_posix() for path in source.rglob('*')
              if path.suffix in {'.png', '.json'} and path.is_file()}
    tokens_by_page = {}
    for file in sorted(source.rglob('*.md')):
        path = PurePosixPath(file.relative_to(source).as_posix())
        tokens = markdown.parse(file.read_text(encoding='utf-8'))
        ids, counts = set(), Counter()
        title = 'OpenDAW'
        for index, token in enumerate(tokens):
            if token.type != 'heading_open':
                continue
            label = ''.join(child.content for child in tokens[index + 1].children
                            if child.type in {'text', 'code_inline'})
            if token.tag == 'h1':
                title = label
            base = re.sub(r'[^\w -]', '', label.lower()).replace(' ', '-')
            ident = base
            while ident in ids:
                counts[base] += 1
                ident = f'{base}-{counts[base]}'
            ids.add(ident)
            token.attrSet('id', ident)
        pages[path.as_posix()] = ids
        tokens_by_page[path] = title, tokens

    counts = Counter()
    for path, (title, tokens) in tokens_by_page.items():
        for token in tokens:
            for child in token.children or ():
                if child.type not in {'link_open', 'image'}:
                    continue
                image = child.type == 'image'
                attr = 'src' if image else 'href'
                target, local = local_target(path, child.attrGet(attr), pages, assets, image=image)
                child.attrSet(attr, target)
                if not local:
                    child.attrSet('rel', 'noreferrer')
                counts['images' if image else 'local_links' if local else 'external_links'] += 1
        lang = 'en' if path.parts[0] == 'en' else 'de'
        body = markdown.renderer.render(tokens, markdown.options, {})
        page = (f'<!doctype html>\n<html lang="{lang}"><head><meta charset="utf-8">\n'
                f'<meta http-equiv="Content-Security-Policy" content="{html.escape(CSP, quote=True)}">\n'
                '<meta name="viewport" content="width=device-width, initial-scale=1">\n'
                f'<title>{html.escape(title)}</title><style>{STYLE}</style></head>\n'
                f'<body><main>{body}</main></body></html>\n')
        audit = Audit()
        audit.feed(page)
        audit.close()
        target = destination.joinpath(*path.with_suffix('.html').parts)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(page, encoding='utf-8', newline='\n')
    return {'pages': len(pages), 'local_image_files': sum(x.endswith('.png') for x in assets), **counts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--source', type=Path, default=ROOT / 'docs/manual')
    args = parser.parse_args()
    if args.destination.resolve() == args.source.resolve():
        parser.error('Write the generated HTML to a separate directory')
    print(json.dumps(render(args.source.resolve(), args.destination.resolve()), indent=2))


if __name__ == '__main__':
    main()
