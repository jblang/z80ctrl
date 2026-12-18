#!/usr/bin/env python3
"""Build the MkDocs NG site from tracked Markdown, assets and the Doxygen reference."""

import argparse
import json
import logging
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from urllib.parse import quote, unquote, urlsplit

try:
    from markdown.extensions import Extension
    from markdown.treeprocessors import Treeprocessor
    from mkdocs.commands.build import build
    from mkdocs.config import load_config
    from mkdocs.plugins import BasePlugin
    from mkdocs.structure.files import File
    from mkdocs.utils import get_relative_url
    import pymdownx.superfences
except ModuleNotFoundError as error:
    sys.exit(f'{error}. Install the Pages tools with "{sys.executable}" -m pip install -r docs/requirements.txt')

from check_links import ROOT, slug


ASSET_SUFFIXES = {".bin", ".com", ".csv", ".gif", ".jpg", ".pdf", ".png", ".prg", ".svg"}
DRAFTS = "docs/drafts/"
GETTING_STARTED = "docs/getting-started/"


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True)


class RepositoryLinks(Treeprocessor):
    """Send links outside the published site to the corresponding Git revision."""

    def __init__(self, source, current, guide_views, files, repository, revision):
        super().__init__()
        self.source = source
        self.current = current
        self.guide_views = guide_views
        self.files = files
        self.repository = repository
        self.revision = revision

    def run(self, root):
        for element in root.iter():
            attribute = {"a": "href", "img": "src"}.get(element.tag)
            if not attribute:
                continue
            url = urlsplit(element.get(attribute, ""))
            if url.scheme or url.netloc or not url.path:
                continue
            target = (ROOT / self.source.parent / unquote(url.path)).resolve().relative_to(ROOT)
            name = target.as_posix()
            local = self.files.get_file_from_path(self.guide_views.get(name, name))
            if not local and target.name == "README":
                local = self.files.get_file_from_path(name + ".md")
            if local:
                path = get_relative_url(local.src_uri, self.current)
                element.set(attribute, url._replace(path=quote(path)).geturl())
                continue
            view = "tree" if (ROOT / target).is_dir() else "blob"
            if element.tag == "img":
                view = "raw"
            link = f"{self.repository}/{view}/{self.revision}/{quote(name)}"
            element.set(attribute, urlsplit(link)._replace(query=url.query, fragment=url.fragment).geturl())


class LinkExtension(Extension):
    def __init__(self, links):
        super().__init__()
        self.links = links

    def extendMarkdown(self, md):
        # Run after parsing Markdown but before MkDocs resolves relative links.
        md.treeprocessors.register(self.links, "repository_links", 2)


class ProjectPages(BasePlugin):
    def on_config(self, config):
        self.repository = (os.getenv("GITHUB_SERVER_URL", "https://github.com") + "/"
                           + os.getenv("GITHUB_REPOSITORY", "jblang/z80ctrl"))
        self.revision = git("rev-parse", "HEAD").strip()
        self.extensions = config.markdown_extensions
        config.mdx_configs["toc"] = {"slugify": lambda text, separator: slug(text)}
        for item in config.nav:
            if isinstance(item, dict) and isinstance(item.get("Blog"), str):
                index = Path(item["Blog"])
                blog = Path(config.docs_dir) / index.parent
                posts = [
                    post.relative_to(config.docs_dir).as_posix()
                    for post in sorted(blog.glob("*.md"), reverse=True)
                    if post.name != index.name
                ]
                item["Blog"] = [{"Archive": index.as_posix()}, *posts]

    def on_files(self, files, *, config):
        # Getting Started views share the Markdown of their canonical guides.
        menu = next(item["Getting Started"] for item in config.nav if "Getting Started" in item)
        self.start_pages = {uri for entry in menu for uri in entry.values() if uri.endswith(".md")}
        self.guide_views = {}
        for uri in sorted(self.start_pages):
            if uri.startswith(GETTING_STARTED):
                source_uri = "docs/" + uri.removeprefix(GETTING_STARTED)
                source = files.get_file_from_path(source_uri)
                if source is None:
                    raise ValueError(f"Missing source for {uri}: {source_uri}")
                self.guide_views[source_uri] = uri
                files.append(File.generated(config, uri, abs_src_path=source.abs_src_path))

        # Only the root README is an index. Keep existing nested README URLs.
        for file in files:
            if file.src_uri.endswith("/README.md"):
                file.dest_uri = file.url = file.src_uri.removesuffix(".md") + ".html"

    def on_page_markdown(self, markdown, *, page, config, files):
        current = source = page.file.src_uri
        if current.startswith(GETTING_STARTED):
            source = "docs/" + current.removeprefix(GETTING_STARTED)
            page.canonical_url = files.get_file_from_path(source).page.canonical_url
            page.meta["print"] = False
        if current.startswith((DRAFTS, GETTING_STARTED)):
            page.meta["noindex"] = True
        views = self.guide_views if current in self.start_pages else {}
        links = RepositoryLinks(Path(source), current, views, files, self.repository, self.revision)
        config.markdown_extensions = [*self.extensions, LinkExtension(links)]

    def on_post_page(self, output, *, page, config):
        # Doxygen has its own navigation. Keep the guide open alongside it.
        api_url = get_relative_url("doxygen/index.html", page.url)
        anchor = f'<a href="{api_url}"'
        return output.replace(anchor, f'{anchor} target="_blank" rel="noopener"')


def stage_sources(directory):
    # Preserve repository-relative paths without exposing the entire checkout.
    for name in filter(None, git("ls-files", "-z").split("\0")):
        path = Path(name)
        if any(part.startswith(".") for part in path.parts):
            continue
        if path.name == "README":
            path = path.with_suffix(".md")
        elif path.suffix != ".md" and path.suffix.lower() not in ASSET_SUFFIXES:
            continue
        destination = directory / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, destination)


def stage_doxygen(directory):
    # Generate directly in the staging tree so stale local HTML cannot leak into Pages.
    settings = (ROOT / "firmware/Doxyfile").read_text(encoding="utf-8")
    settings += f'\nOUTPUT_DIRECTORY = "{directory.as_posix()}"\nHTML_OUTPUT = doxygen\nGENERATE_XML = NO\n'
    subprocess.run(["doxygen", "-"], input=settings, text=True, cwd=ROOT, check=True)

    # Doxygen's local reference points to source Markdown. Only rewrite the site copy.
    link = re.compile(r'href="\.\./\.\./\.\./(docs/[^"#]+)\.md(#[^"]*)?"')
    for page in (directory / "doxygen").glob("*.html"):
        html = page.read_text(encoding="utf-8")
        rewritten = link.sub(r'href="../\1.html\2"', html)
        if html != rewritten:
            page.write_text(rewritten, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new directory for the generated site")
    args = parser.parse_args()
    logging.basicConfig(level=logging.WARNING)
    # MkDocs cleans site_dir before building. Never accept an existing directory.
    args.output.mkdir(parents=True, exist_ok=False)
    with TemporaryDirectory() as temp:
        stage_sources(Path(temp))
        stage_doxygen(Path(temp))
        config = load_config(str(ROOT / "docs/mkdocs.yml"), docs_dir=temp,
                             site_dir=str(args.output.resolve()))
        config.plugins["z80ctrl"] = ProjectPages()
        build(config)

        # The bundled search plugin indexes pages even when omitted from navigation.
        index_path = args.output / "search/search_index.json"
        index = json.loads(index_path.read_text(encoding="utf-8"))
        index["docs"] = [entry for entry in index["docs"]
                         if not entry["location"].startswith((DRAFTS, GETTING_STARTED))]
        index_path.write_text(json.dumps(index, separators=(",", ":")), encoding="utf-8")


if __name__ == "__main__":
    main()
