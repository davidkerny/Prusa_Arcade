"""The linked program as a graph of its input sections (used by pack_flash.py and rodata.py).

With -ffunction-sections -fdata-sections every function, static variable and constant is an input
section of its own, and the compiler's relocations in the object files say exactly which section
refers to which: what the linker's own --gc-sections goes by. (Words of the final image do not:
GCC may keep a table's address less one element.)

Graph(MAP) reads the linker's map (what went where) and the object files and archives it names:

  graph.all     [Unit] in link order: output section, input section name, address, size, object
  graph.units   those with bytes of their own, sorted by address
  graph.refs(u) the units a unit's relocations name
  graph.at(a)   the unit at an address, or None

Strings: the linker merges the string sections (.rodata.NAME.str1.4) of an output section; the map
gives the lot to the first of them and lists the others, of their old sizes, at its end: these are
in graph.all, not in graph.units.
"""
import bisect
import os
import re
import struct


class Unit:
    __slots__ = ("out", "name", "addr", "size", "obj", "index")

    def __init__(self, out, name, addr, size, obj):
        self.out, self.name, self.addr, self.size, self.obj = out, name, addr, size, obj
        self.index = -1

    def __repr__(self):
        return "%s(%s)@0x%x+%d" % (self.name, os.path.basename(self.obj), self.addr, self.size)


def read_map(path):
    """The map's input sections in link order."""
    units = []
    out = None
    lines = open(path, errors="replace").read().split("\n")
    i = next(k for k, l in enumerate(lines) if l.startswith("Linker script and memory map"))
    place = re.compile(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^([._a-zA-Z][\w.]*)(\s|$)", line)
        if m:
            out = m.group(1)
            if out.startswith((".debug", ".comment", ".ARM.attributes", ".note")):
                out = None  # not in the program's memory
        m = re.match(r"^ ([._a-zA-Z][^\s*(]*)(\s.*)?$", line)
        if m and out is not None:
            rest = m.group(2) or ""
            if not rest.strip() and i + 1 < len(lines):
                i += 1
                rest = lines[i]
            p = place.match(rest)
            if p and not p.group(3).startswith("0x"):
                units.append(Unit(out, m.group(1), int(p.group(1), 16), int(p.group(2), 16), p.group(3).strip()))
        i += 1
    return units


class Object:
    """An ELF32 object file's sections, symbols and relocations."""

    def __init__(self, data):
        self.data = data
        shoff, = struct.unpack_from("<I", data, 32)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 46)
        self.sections = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
        names = self.sections[shstrndx]
        self.names = [self.text(names[4] + s[0]) for s in self.sections]
        self.symbols = []  # (name, section index, binding, value)
        self.by_section = {}  # section index -> its relocations
        for s in self.sections:
            if s[1] == 2:  # SHT_SYMTAB
                strtab = self.sections[s[6]][4]
                for at in range(s[4], s[4] + s[5], 16):
                    name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", data, at)
                    self.symbols.append((self.text(strtab + name), shndx, info >> 4, value))
        for s in self.sections:
            if s[1] == 9:  # SHT_REL
                rels = self.by_section.setdefault(s[7], [])
                for at in range(s[4], s[4] + s[5], 8):
                    offset, info = struct.unpack_from("<II", data, at)
                    rels.append((offset, info >> 8, info & 255))

    def text(self, at):
        return self.data[at:self.data.index(b"\0", at)].decode("latin-1")


def archive_members(path, wanted):
    """{member name: data} of an ar archive."""
    out = {}
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"!<arch>\n", path
    at, long_names = 8, b""
    while at + 60 <= len(data):
        name = data[at:at + 16].decode("latin-1").rstrip()
        size = int(data[at + 48:at + 58])
        body = data[at + 60:at + 60 + size]
        if name == "//":
            long_names = body
        elif name.startswith("/") and name[1:].isdigit():
            k = int(name[1:])
            name = long_names[k:long_names.index(b"/\n", k)].decode("latin-1")
        else:
            name = name.rstrip("/")
        if name in wanted:
            out.setdefault(name, body)
        at += 60 + size + (size & 1)
    return out


class Graph:
    def __init__(self, map_path):
        listed = read_map(map_path)
        # (object, section name) -> unit; the same name twice in an object: a list
        self.by_name = {}
        for u in listed:
            self.by_name.setdefault((u.obj, u.name), []).append(u)
        own = []
        for u, after in zip(listed, listed[1:] + [None]):
            merged = after is not None and u.addr <= after.addr < u.addr + u.size
            if u.size and not merged:
                own.append(u)
        self.units = sorted(own, key=lambda u: u.addr)
        self.starts = [u.addr for u in self.units]
        self.all = listed
        for i, u in enumerate(listed):
            u.index = i
        # the object files
        self.objects = {}
        archives = {}
        for u in listed:
            m = re.match(r"^(.*\.a)\(([^)]+)\)$", u.obj)
            if m:
                archives.setdefault(m.group(1), {})[m.group(2)] = u.obj
            elif u.obj not in self.objects and os.path.exists(u.obj):
                with open(u.obj, "rb") as f:
                    data = f.read()
                self.objects[u.obj] = Object(data) if data[:4] == b"\x7fELF" else None
        for path, members in archives.items():
            for name, body in archive_members(path, members).items():
                self.objects[members[name]] = Object(body)
        # global symbols
        self.globals = {}
        for obj, o in self.objects.items():
            if o is None:
                continue
            for name, shndx, binding, value in o.symbols:
                if binding in (1, 2) and name and 0 < shndx < 0xFF00:
                    u = self.unit_of_section(obj, shndx)
                    if u is not None and (name not in self.globals or binding == 1):
                        self.globals[name] = u
        self.cache = {}

    def unit_of_section(self, obj, shndx):
        o = self.objects[obj]
        us = self.by_name.get((obj, o.names[shndx]))
        if not us:
            return None  # discarded
        if len(us) == 1:
            return us[0]
        same = [i for i, n in enumerate(o.names) if n == o.names[shndx]]
        k = same.index(shndx)
        return us[k] if k < len(us) else None

    def refs(self, u):
        """The units u's relocations refer to."""
        got = self.cache.get(u.index)
        if got is None:
            got = set()
            o = self.objects.get(u.obj)
            if o is not None:
                for shndx, name in enumerate(o.names):
                    if name == u.name and self.unit_of_section(u.obj, shndx) is u:
                        for offset, sym, kind in o.by_section.get(shndx, ()):
                            name_, target, binding, value = o.symbols[sym]
                            t = self.unit_of_section(u.obj, target) if 0 < target < 0xFF00 else self.globals.get(name_)
                            if t is not None and t is not u:
                                got.add(t)
            self.cache[u.index] = got
        return got

    def at(self, a):
        k = bisect.bisect_right(self.starts, a) - 1
        if k >= 0 and a < self.units[k].addr + self.units[k].size:
            return self.units[k]
        return None
