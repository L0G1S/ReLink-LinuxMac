"""The files a Linux build needs that this repository does not carry, taken from a ReLink release. No game data is in
any of them.

    python3 -I scripts/linux/fetch_parts.py --state <dir> --work <dir> [--repo <owner/name>] [--tag <tag>]

A release's relink-setup.txt lists its parts with their size and SHA-256 (scripts/release_parts.py). Two of them are
used here, the rest are the Windows tools:

    ReLink-app-<sha>.zip   tools/work: the play profile, the pipeline and compute lists made on the developers' PC
                           (addresses, counts and hashes), into <work>: the checkout's work/, where nx2/make_game.py reads them
    ReLink-cpm-<sha>.zip   tools/cpm: the pinned Vulkan, SPIR-V and VulkanMemoryAllocator headers, into <state>/cpm (RX_CPM).
                           Its FFmpeg is the Windows build's and is left out: a Linux build uses the system's

The zips are kept in <state>/downloads and checked by size and SHA-256 on every run, so nothing is fetched twice. When
<tag> has no relink-setup.txt (a version not released yet), the latest release's is used. Prints <state>/cpm last.
"""
import argparse
import hashlib
import os
import re
import shutil
import sys
import time
import urllib.error
import urllib.request
import zipfile

AGENT = "relink-linuxmac-setup"
CPM_KEEP = ("vulkanheaders", "spirv-headers", "vulkanmemoryallocator")


def say(text):
    print(text, file=sys.stderr, flush=True)


def opener(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": AGENT}), timeout=120)


def get(url, tries=4):
    for i in range(tries):
        try:
            with opener(url) as r:
                return r.read()
        except urllib.error.HTTPError as e:
            if e.code < 500 or i == tries - 1:
                raise
        except (urllib.error.URLError, TimeoutError, ConnectionError):
            if i == tries - 1:
                raise
        say("  %s: retrying in 5 s" % url)
        time.sleep(5)


def setup_list(repo, tag):
    """(the tag it came from, its text)"""
    if tag:
        try:
            return tag, get("https://github.com/%s/releases/download/%s/relink-setup.txt" % (repo, tag)).decode()
        except urllib.error.HTTPError as e:
            if e.code != 404:
                raise
            say("%s has no %s release with a relink-setup.txt: the latest release's is used" % (repo, tag))
    text = get("https://github.com/%s/releases/latest/download/relink-setup.txt" % repo).decode()
    found = next((l.split()[1] for l in text.splitlines() if l.startswith("tag ")), "latest")
    return found, text


def parts(text):
    """{"app": (sha256, size, url), "cpm": ...} from the list's part lines: part <sha256> <size> <dest> <strip> <name> <url>"""
    out = {}
    for line in text.splitlines():
        f = line.split()
        if len(f) >= 7 and f[0] == "part":
            m = re.match(r"ReLink-(app|cpm)-[0-9a-f]+\.zip$", f[6].rsplit("/", 1)[-1])
            if m:
                out[m.group(1)] = (f[1].lower(), int(f[2]), f[6])
    missing = [k for k in ("app", "cpm") if k not in out]
    if missing:
        sys.exit("the release's relink-setup.txt lists no %s part" % " and no ".join(missing))
    return out


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def fetch(url, sha, size, downloads):
    dst = os.path.join(downloads, url.rsplit("/", 1)[-1])
    if os.path.isfile(dst) and os.path.getsize(dst) == size and sha256(dst) == sha:
        say("  %s: already here" % os.path.basename(dst))
        return dst
    os.makedirs(downloads, exist_ok=True)
    tmp = dst + ".part"
    for i in range(4):
        try:
            h, got, shown = hashlib.sha256(), 0, -1
            with opener(url) as r, open(tmp, "wb") as f:
                for block in iter(lambda: r.read(1 << 20), b""):
                    f.write(block)
                    h.update(block)
                    got += len(block)
                    step = got * 4 // max(size, 1)
                    if size > 64 << 20 and step != shown and got < size:   # (a quarter at a time, for the big ones)
                        shown = step
                        say("  %s: %d of %d MB" % (os.path.basename(dst), got >> 20, size >> 20))
            say("  %s: %d MB downloaded" % (os.path.basename(dst), got >> 20))
            break
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            if i == 3:
                sys.exit("%s could not be downloaded: %s" % (url, e))
            say("  %s: %s, retrying in 5 s" % (url, e))
            time.sleep(5)
    if got != size or h.hexdigest() != sha:
        os.remove(tmp)
        sys.exit("%s is not the file the release lists (%d bytes, SHA-256 %s; the list says %d bytes, %s). Run setup.sh "
                 "again; if it says this again, the release changed: report it." % (url, got, h.hexdigest(), size, sha))
    os.replace(tmp, dst)
    return dst


def safe_name(name):
    pieces = name.split("/")
    return not (name.startswith("/") or "\\" in name or ".." in pieces or "" in pieces)


def extract(zip_path, prefix, dest, keep=None):
    """The zip's files under <prefix> into <dest>, the prefix taken off; keep: only these first folders under it"""
    n = 0
    with zipfile.ZipFile(zip_path) as z:
        for info in z.infolist():
            name = info.filename
            if not name.startswith(prefix) or name.endswith("/"):
                continue
            rel = name[len(prefix):]
            if keep and rel.split("/", 1)[0] not in keep:
                continue
            if not safe_name(rel):
                sys.exit("%s holds a path that leaves its folder (%s): not extracted" % (zip_path, name))
            out = os.path.join(dest, *rel.split("/"))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            with z.open(info) as src, open(out + ".new", "wb") as f:
                shutil.copyfileobj(src, f)
            os.replace(out + ".new", out)
            n += 1
    if not n:
        sys.exit("%s has nothing under %s" % (zip_path, prefix))
    return n


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--state", required=True, help="setup.sh's folder (.relink): downloads/ and cpm/ go in it")
    p.add_argument("--work", required=True, help="the checkout's work/ folder: the play profile goes in it")
    p.add_argument("--repo", default="pixl27/ProjectReLink")
    p.add_argument("--tag", default="", help="the release to take the parts from (default: the latest)")
    a = p.parse_args()
    state, work = os.path.abspath(a.state), os.path.abspath(a.work)
    cpm = os.path.join(state, "cpm")
    tag, text = setup_list(a.repo, a.tag)
    found = parts(text)
    stamp_path = os.path.join(state, "parts.txt")
    stamp = "%s %s\napp %s\ncpm %s\n" % (a.repo, tag, found["app"][0], found["cpm"][0])
    say("release files of %s %s:" % (a.repo, tag))
    zips = {k: fetch(url, sha, size, os.path.join(state, "downloads")) for k, (sha, size, url) in found.items()}
    have = open(stamp_path).read() if os.path.isfile(stamp_path) else ""
    if have == stamp and all(os.path.isdir(os.path.join(cpm, k)) for k in CPM_KEEP) and \
            os.path.isfile(os.path.join(work, "hot_funcs.txt")):
        say("  already unpacked")
    else:
        for k in CPM_KEEP:   # (one version of each: the folder's newest is the one nx2/build.py takes)
            shutil.rmtree(os.path.join(cpm, k), ignore_errors=True)
        say("  the play profile: %d files into %s" % (extract(zips["app"], "ReLink/tools/work/", work), work))
        say("  the Vulkan, SPIR-V and VMA headers: %d files into %s" % (
            extract(zips["cpm"], "ReLink/tools/cpm/", cpm, keep=CPM_KEEP), cpm))
        with open(stamp_path, "w") as f:
            f.write(stamp)
    print(cpm)


if __name__ == "__main__":
    main()
