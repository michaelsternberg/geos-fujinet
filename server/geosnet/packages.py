"""GEOS programs to install (the GEOS Store app): .cvt files in a folder, an index from their GEOS headers.

    INDEX|1
    PKG|<file>|<name>|<class>|<blocks>|<category>|<description>
    ...

<class> is the GEOS class string ("Headlines V1.2"): the app compares it with an installed file's to offer updates.
packages.toml next to the files can add a category and description (otherwise the header's info text is used).
"""

import os
import tomllib

from .text import ascii_text, record

# in the 254 header bytes a .cvt stores (the block less its link)
H_CLASS = 0x4D - 2
H_INFO = 0xA0 - 2


def cvt_info(data):
    """(name, class, blocks, info) from a GEOS convert file."""
    if len(data) < 508 or data[33:53] != b" formatted GEOS file":
        raise ValueError("not a GEOS convert file")
    entry, header, rest = data[0:254], data[254:508], data[508:]
    name = entry[3:19].split(b"\xa0")[0].decode("latin-1")
    klass = header[H_CLASS:H_CLASS + 19].split(b"\0")[0].decode("latin-1")
    info = header[H_INFO:H_INFO + 96].split(b"\0")[0].decode("latin-1")
    if entry[21] == 1:      # VLIR: header, index block, the records' blocks
        recs = rest[0:254]
        blocks = 2 + sum(recs[2 * r] for r in range(127))
    else:
        blocks = 1 + max(1, (len(rest) + 253) // 254)
    return name, klass, blocks, info


class Packages:
    def __init__(self, folder):
        self.folder = folder
        self._stamp = None
        self._index = None
        self._files = {}

    def _scan(self):
        if not os.path.isdir(self.folder):
            return [], {}
        names = sorted(f for f in os.listdir(self.folder) if f.lower().endswith(".cvt"))
        stamp = tuple((f, os.path.getmtime(os.path.join(self.folder, f))) for f in names)
        meta_path = os.path.join(self.folder, "packages.toml")
        if os.path.exists(meta_path):
            stamp += (("packages.toml", os.path.getmtime(meta_path)),)
        if stamp == self._stamp:
            return self._index, self._files
        meta = {}
        if os.path.exists(meta_path):
            with open(meta_path, "rb") as f:
                meta = tomllib.load(f).get("package", {})
        index, files = [], {}
        for fn in names:
            with open(os.path.join(self.folder, fn), "rb") as f:
                data = f.read()
            try:
                name, klass, blocks, info = cvt_info(data)
            except ValueError:
                continue
            m = meta.get(os.path.splitext(fn)[0], {})
            if m.get("hidden"):
                continue
            index.append((fn, name, klass, blocks, m.get("category", "Other"),
                          ascii_text(m.get("description") or info)))
            files[fn.lower()] = os.path.join(self.folder, fn)
        index.sort(key=lambda p: (p[4], p[1].lower()))
        self._stamp, self._index, self._files = stamp, index, files
        return index, files

    def index_response(self):
        index, _ = self._scan()
        lines = [record("INDEX", 1)]
        for fn, name, klass, blocks, category, desc in index:
            lines.append(record("PKG", fn, name, klass, blocks, category, desc[:200]))
        return "\n".join(lines) + "\n"

    def file(self, fn):
        """The path of a package by its file name, or None."""
        _, files = self._scan()
        return files.get(fn.lower())
