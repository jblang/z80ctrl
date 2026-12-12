#!/usr/bin/env python3
"""Build the GitHub Pages site from tracked Markdown and the Doxygen reference."""

import argparse
import os
import re
import shutil
import subprocess
import sys
from html import escape
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

try:
    from markdown_it import MarkdownIt
except ModuleNotFoundError as error:
    sys.exit(f'{error}. Install the Pages renderer with "{sys.executable}" -m pip install markdown-it-py==4.3.0')

from check_links import ROOT, slug


DOXYGEN_HTML = Path("firmware/.doxygen/html")
ASSET_SUFFIXES = {".bin", ".com", ".csv", ".gif", ".jpg", ".pdf", ".png", ".prg", ".svg"}
PAGE_STYLE = """
  :root { color-scheme: light dark; }
  body { font: 1rem/1.6 system-ui, sans-serif; max-width: 70rem; margin: auto; padding: 1.25rem; }
  nav { display: flex; flex-wrap: wrap; gap: 0.5rem 1.5rem; border-bottom: 1px solid GrayText; padding-bottom: 1rem; }
  a { color: LinkText; }
  img { max-width: 100%; height: auto; }
  pre { padding: 1rem; background: color-mix(in srgb, CanvasText 7%, Canvas); overflow: auto; }
  table { display: block; overflow-x: auto; border-collapse: collapse; }
  th, td { border: 1px solid GrayText; padding: 0.35rem 0.6rem; text-align: left; }
"""


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True)


def site_url(source, target):
    return quote(Path(os.path.relpath(target, source.parent)).as_posix())


class PageLinks:
    def __init__(self, source, published, repository, revision):
        self.source = source
        self.published = published
        self.repository = repository
        self.revision = revision

    def run(self, tokens):
        attributes = {"link_open": "href", "image": "src"}
        for token in tokens:
            for child in token.children or ():
                if attribute := attributes.get(child.type):
                    if link := child.attrGet(attribute):
                        child.attrSet(attribute, self.rewrite(link, child.type))

    def rewrite(self, link, tag):
        url = urlsplit(link)
        if url.scheme or url.netloc or not url.path:
            return link

        target = (ROOT / self.source.parent / unquote(url.path)).resolve().relative_to(ROOT)
        if target in self.published:
            path = site_url(self.published[self.source], self.published[target])
            return url._replace(path=path).geturl()

        if tag == "image":
            path = f"{self.repository}/raw/{self.revision}/{quote(target.as_posix())}"
        else:
            view = "tree" if (ROOT / target).is_dir() else "blob"
            path = f"{self.repository}/{view}/{self.revision}/{quote(target.as_posix())}"
        return urlsplit(path)._replace(query=url.query, fragment=url.fragment).geturl()


def add_heading_ids(tokens):
    """Keep GitHub-style heading fragments and return the first heading as the title."""
    used = set()
    title = ""
    for index, token in enumerate(tokens):
        if token.type != "heading_open":
            continue
        heading = tokens[index + 1]
        title = title or "".join(part.content for part in heading.children
                                 if part.type in ("text", "code_inline", "image"))
        base = slug(heading.content)
        name = base
        suffix = 0
        while name in used:
            suffix += 1
            name = f"{base}-{suffix}"
        used.add(name)
        token.attrSet("id", name)
    return title


def write_page(source, output, published, repository, revision):
    path = published[source]
    renderer = MarkdownIt("commonmark").enable("table")
    env = {}
    tokens = renderer.parse((ROOT / source).read_text(encoding="utf-8"), env)
    title = escape(add_heading_ids(tokens) or source.stem)
    PageLinks(source, published, repository, revision).run(tokens)
    body = renderer.renderer.render(tokens, renderer.options, env)
    (output / path).write_text(f"""<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>{title}</title>
  <style>{PAGE_STYLE}</style>
</head>
<body>
  <nav aria-label="Main navigation">
    <a href="{site_url(path, Path('index.html'))}">z80ctrl</a>
    <a href="{site_url(path, Path('docs/README.html'))}">Documentation</a>
    <a href="{site_url(path, Path('doxygen/index.html'))}">Firmware reference</a>
    <a href="{escape(repository, quote=True)}">GitHub</a>
  </nav>
  <main>
{body}
  </main>
</body>
</html>
""", encoding="utf-8")


def copy_doxygen(output, published):
    subprocess.run(["doxygen", "firmware/Doxyfile"], cwd=ROOT, check=True)
    destination = output / "doxygen"
    shutil.copytree(ROOT / DOXYGEN_HTML, destination)

    # The Doxyfile links to Markdown relative to the local HTML output.
    # Redirect those links to the rendered guides in the Pages copy.
    link = re.compile(r'href="\.\./\.\./\.\./(docs/[^"#]+\.md)(#[^"]*)?"')
    for page in destination.glob("*.html"):
        html = page.read_text(encoding="utf-8")
        rewritten = link.sub(
            lambda match: f'href="../{published[Path(match[1])].as_posix()}{match[2] or ""}"', html)
        if html != rewritten:
            page.write_text(rewritten, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new directory for the generated site")
    args = parser.parse_args()
    repository = (os.getenv("GITHUB_SERVER_URL", "https://github.com") + "/"
                  + os.getenv("GITHUB_REPOSITORY", "jblang/z80ctrl"))
    revision = git("rev-parse", "HEAD").strip()

    pages = {}
    assets = set()
    for name in filter(None, git("ls-files", "-z").split("\0")):
        path = Path(name)
        if any(part.startswith(".") for part in path.parts):
            continue
        if path.suffix == ".md" or path.name == "README":
            pages[path] = Path("index.html") if name == "README.md" else path.with_suffix(".html")
        elif path.suffix.lower() in ASSET_SUFFIXES:
            assets.add(path)

    args.output.mkdir(parents=True, exist_ok=False)
    published = {**pages, **{path: path for path in assets}}
    for source, destination in published.items():
        (args.output / destination).parent.mkdir(parents=True, exist_ok=True)
        if source in pages:
            write_page(source, args.output, published, repository, revision)
        else:
            shutil.copyfile(ROOT / source, args.output / destination)
    copy_doxygen(args.output, published)


if __name__ == "__main__":
    main()
