#!/usr/bin/env python3
"""Export one revision of SDCC trunk from the SourceForge Subversion server.

    fetch-sdcc.py <revision> <destination-dir>

Uses the server's HTTP (WebDAV) interface, so no svn client is needed. The
result is what `svn export -r <revision> .../trunk/sdcc` gives, without keyword
expansion. A complete export is marked by <destination-dir>/.svn-revision,
which holds the revision and a SHA-256 over the names and contents of all files.
"""
import hashlib
import os
import sys
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor

ROOT = "https://svn.code.sf.net"
REPO = "/p/sdcc/code"
PROPFIND = b'<?xml version="1.0"?><propfind xmlns="DAV:"><allprop/></propfind>'
SVN_NS = "{http://subversion.tigris.org/xmlns/svn/}"


def request(url, method="GET", data=None, headers=None):
    last = None
    for _ in range(5):
        try:
            req = urllib.request.Request(url, data=data, method=method, headers=headers or {})
            with urllib.request.urlopen(req, timeout=120) as r:
                return r.read()
        except Exception as e:  # transient network errors are retried
            last = e
    raise last


def listdir(base, rel):
    """Return (subdirs, [(file, executable, special)]) of one directory."""
    url = ROOT + urllib.parse.quote(base + rel)
    body = request(url, "PROPFIND", PROPFIND, {"Depth": "1", "Content-Type": "text/xml"})
    dirs, files = [], []
    for resp in ET.fromstring(body).iter("{DAV:}response"):
        href = urllib.parse.unquote(resp.find("{DAV:}href").text)
        name = href[len(base):].rstrip("/")
        if name == rel.rstrip("/"):
            continue
        if resp.find(".//{DAV:}collection") is not None:
            dirs.append(name + "/")
        else:
            files.append((name,
                          resp.find(".//" + SVN_NS + "executable") is not None,
                          resp.find(".//" + SVN_NS + "special") is not None))
    return dirs, files


def fetch(base, dest, entry):
    name, executable, special = entry
    data = request(ROOT + urllib.parse.quote(base + name))
    path = os.path.join(dest, name)
    if special and data.startswith(b"link "):
        os.symlink(data[5:].decode(), path)
        return name, hashlib.sha256(data).hexdigest()
    with open(path, "wb") as f:
        f.write(data)
    if executable:
        os.chmod(path, 0o755)
    return name, hashlib.sha256(data).hexdigest()


def main():
    rev, dest = sys.argv[1], sys.argv[2]
    base = "%s/!svn/bc/%s/trunk/sdcc/" % (REPO, rev)
    os.makedirs(dest, exist_ok=True)
    files, pending = [], [""]
    with ThreadPoolExecutor(16) as pool:
        while pending:
            nxt = []
            for dirs, fs in pool.map(lambda r: listdir(base, r), pending):
                for d in dirs:
                    os.makedirs(os.path.join(dest, d), exist_ok=True)
                files += fs
                nxt += dirs
            pending = nxt
        print("fetching %d files of r%s" % (len(files), rev), flush=True)
        sums = sorted(pool.map(lambda e: fetch(base, dest, e), files))
    digest = hashlib.sha256("".join("%s  %s\n" % (h, n) for n, h in sums).encode()).hexdigest()
    with open(os.path.join(dest, ".svn-revision"), "w") as f:
        f.write("%s %s\n" % (rev, digest))
    print(digest)


if __name__ == "__main__":
    main()
