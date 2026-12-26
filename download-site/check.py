"""Check both static sites and the published archive without running the app."""
import argparse
import hashlib
from html.parser import HTMLParser
from pathlib import Path
import re
from urllib.parse import urljoin, urlparse
from urllib.request import urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
ORIGIN = "https://wfz521.com/paneplume/"


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.nodes = []
        self.source = path.read_text(encoding="utf-8")
        self.feed(self.source)
        self.close()

    def handle_starttag(self, tag, attrs):
        self.nodes.append((tag, dict(attrs)))

    def find(self, name):
        return [a for tag, a in self.nodes if tag == name]


def verify(condition, message):
    if not condition:
        raise ValueError(message)


def check_page(folder, relative, version, archive, digest):
    page = Page(folder / relative)
    zh = relative.startswith("zh-CN/")
    lang, name, screenshot = ("zh-CN", "窗翎", "settings.png") if zh else ("en", "PanePlume", "settings.en.png")
    suffix = relative.removeprefix("zh-CN/").removesuffix("index.html")
    canonical = ORIGIN + ("zh-CN/" if zh else "") + suffix
    alternate = ORIGIN + ("" if zh else "zh-CN/") + suffix
    verify(page.find("html")[0]["lang"] == lang, relative + " lang")
    verify(f" · {name}</title>" in page.source, relative + " title")
    verify(not re.search(r"窗翎\s*[·/|]?\s*PanePlume|PanePlume\s*[·/|]?\s*窗翎", page.source), relative)
    links = page.find("link")
    verify([a["href"] for a in links if a.get("rel") == "canonical"] == [canonical], relative + " canonical")
    expected = {"x-default": ORIGIN + suffix, lang: canonical, ("en" if zh else "zh-CN"): alternate}
    verify({a["hreflang"]: a["href"] for a in links if "hreflang" in a} == expected, relative + " alternates")
    verify(any(urljoin(canonical, a["href"]) == alternate for a in page.find("a")), relative + " language link")
    for _, attrs in page.nodes:
        url = urljoin(canonical, attrs.get("src", attrs.get("href", "")))
        if url.startswith(ORIGIN):
            path = folder / urlparse(url).path.removeprefix("/paneplume/")
            if path.is_dir():
                path /= "index.html"
            verify(path.is_file() and path.resolve().is_relative_to(folder.resolve()), f"{relative} -> {url}")
            if urlparse(url).query:
                token = hashlib.sha256(path.read_bytes()).hexdigest()[:12]
                verify(urlparse(url).query == "v=" + token, relative + " stale asset reference")
    if suffix == "":
        verify(f"v{version}" in page.source and digest in page.source, relative + " version or digest")
        verify(f'src="/paneplume/assets/{screenshot}?v=' in page.source, relative + " screenshot")
        verify([a["href"] for a in page.find("a") if "download" in a] == [f"/paneplume/download/{archive}"],
               relative + " archive")
        buttons = page.find("button")
        groups = [a for a in page.find("div") if a.get("class") == "stage"]
        verify(len(groups) == len(buttons) == 3, relative + " demo")
        for i, (group, button) in enumerate(zip(groups, buttons)):
            verify(group["data-group"] == button["data-i"] == str(i), relative + " scene")
            verify(("hidden" not in group) == (button["aria-pressed"] == "true") == (i == 0), relative)
    elif suffix == "privacy.html":
        verify(("遥测" if zh else "telemetry") in page.source, relative + " privacy language")
    elif suffix == "license.html":
        verify(("授权咨询" if zh else "Licensing inquiries") in page.source, relative + " license language")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--online", action="store_true", help="Compare with public downloads at wfz521.com")
    online = parser.parse_args().online
    rc = (ROOT / "src/app.rc").read_text(encoding="utf-8")
    version = re.search(r'VALUE "ProductVersion", "([0-9.]+)', rc)[1]
    site = ROOT / "build" / "site" / version / "paneplume"
    name = f"PanePlume-{version}-win-x64.zip"
    files = {p.relative_to(site).as_posix(): p for p in site.rglob("*") if p.is_file()}
    expected = {f"assets/{p}" for p in ("settings.png", "settings.en.png", "icon.png", "style.css", "preview.js")}
    expected.update({f"download/{name}", f"download/{name}.sha256"})
    pages = [prefix + p for prefix in ("", "zh-CN/") for p in ("index.html", "privacy.html", "license.html")]
    verify(set(files) == expected | set(pages), "Unexpected or missing site files")
    archive = files[f"download/{name}"]
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    verify(archive.read_bytes() == (ROOT / "发布" / name).read_bytes(), "Release ZIP differs")
    verify(files[f"download/{name}.sha256"].read_bytes() == f"{digest}  {name}\n".encode(), "Bad checksum")
    with ZipFile(archive) as z:
        verify(z.testzip() is None, "ZIP verification failed")
        for path in ["PanePlume.exe", "docs/settings.png", "docs/settings.en.png", "LICENSE", "PRIVACY.md",
                     "PRIVACY.en.md", "README.md", "README.zh-CN.md", "验证记录.md", "docs/Validation.md",
                     "docs/Store.md", "docs/icon.png"]:
            local = ROOT / ("build" if path == "PanePlume.exe" else "") / path
            verify(z.read(f"PanePlume-{version}/{path}") == local.read_bytes(), "ZIP mismatch for " + path)
    for relative in pages:
        check_page(site, relative, version, name, digest)
    print(f"PASS 6 localized pages, {len(files)} files, ZIP SHA-256 {digest}")
    if online:
        for relative, path in sorted(files.items()):
            url = ORIGIN + relative.removesuffix("index.html")
            with urlopen(url, timeout=20) as response:
                verify(response.status == 200 and response.read() == path.read_bytes(), "Mismatch at " + url)
        print("PASS all public files match the local site")


if __name__ == "__main__":
    main()
