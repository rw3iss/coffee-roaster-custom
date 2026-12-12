"""Load KiCad symbols from the system libraries, flatten 'extends', list pins."""
import copy
import os
from sexpr import parse, find, find_all, Sym

SYM_DIR = os.environ.get("KICAD_SYMBOL_DIR", "/usr/share/kicad/symbols")
FP_DIR = os.environ.get("KICAD_FOOTPRINT_DIR", "/usr/share/kicad/footprints")
_libs = {}


def _lib(name):
    if name not in _libs:
        with open(os.path.join(SYM_DIR, name + ".kicad_sym")) as f:
            tree = parse(f.read())
        _libs[name] = {c[1]: c for c in find_all(tree, "symbol")}
    return _libs[name]


def load_symbol(lib_id):
    """Return a flattened symbol s-expr named 'Lib:Name' for embedding in lib_symbols."""
    lib, name = lib_id.split(":", 1)
    syms = _lib(lib)
    if name not in syms:
        raise KeyError(lib_id)
    sym = copy.deepcopy(syms[name])
    ext = find(sym, "extends")
    if ext:
        parent = copy.deepcopy(_flatten(lib, ext[1]))
        # keep child properties, take parent's graphics/pins/flags
        child_props = {p[1]: p for p in find_all(sym, "property")}
        new = [Sym("symbol"), name]
        for c in parent[2:]:
            if isinstance(c, list) and c[0] == "property" and c[1] in child_props:
                new.append(child_props.pop(c[1]))
            elif isinstance(c, list) and c[0] == "symbol":
                c = copy.deepcopy(c)
                c[1] = c[1].replace(ext[1] + "_", name + "_", 1)
                new.append(c)
            else:
                new.append(c)
        for p in child_props.values():
            new.append(p)
        sym = new
    sym[1] = lib_id
    return sym


def _flatten(lib, name):
    sym = _lib(lib)[name]
    if find(sym, "extends"):
        return load_symbol(lib + ":" + name)[0:1] + [name] + load_symbol(lib + ":" + name)[2:]
    return sym


def pins(sym, unit=1, convert=1):
    """Return list of dicts: number, name, x, y, angle, length, type for a unit."""
    out = []
    base = sym[1].split(":", 1)[1]
    for sub in find_all(sym, "symbol"):
        parts = sub[1].rsplit("_", 2)
        u, c = int(parts[-2]), int(parts[-1])
        if u not in (0, unit) or c not in (0, convert):
            continue
        for p in find_all(sub, "pin"):
            at = find(p, "at")
            ln = find(p, "length")
            nm = find(p, "name")
            num = find(p, "number")
            hide = any(isinstance(x, Sym) and x == "hide" for x in p) or (
                find(p, "hide") is not None and find(p, "hide")[1] == "yes")
            out.append(dict(number=str(num[1]), name=str(nm[1]), x=float(at[1]),
                            y=float(at[2]), angle=int(float(at[3])) if len(at) > 3 else 0,
                            length=float(ln[1]) if ln else 0, type=str(p[1]), hidden=hide))
    return out


def unit_count(sym):
    units = set()
    for sub in find_all(sym, "symbol"):
        u = int(sub[1].rsplit("_", 2)[-2])
        if u:
            units.add(u)
    return max(units) if units else 1


def bbox(sym, unit=1):
    """Approximate body bbox (lib coords, y up) from graphics + pin ends."""
    xs, ys = [], []
    for sub in find_all(sym, "symbol"):
        parts = sub[1].rsplit("_", 2)
        u = int(parts[-2])
        if u not in (0, unit):
            continue
        for g in sub[2:]:
            if not isinstance(g, list):
                continue
            if g[0] == "rectangle":
                for k in ("start", "end"):
                    e = find(g, k)
                    xs.append(float(e[1])); ys.append(float(e[2]))
            elif g[0] in ("polyline", "bezier"):
                pts = find(g, "pts")
                for xy in find_all(pts, "xy"):
                    xs.append(float(xy[1])); ys.append(float(xy[2]))
            elif g[0] == "circle":
                c = find(g, "center"); r = float(find(g, "radius")[1])
                xs += [float(c[1]) - r, float(c[1]) + r]; ys += [float(c[2]) - r, float(c[2]) + r]
            elif g[0] == "arc":
                for k in ("start", "mid", "end"):
                    e = find(g, k)
                    if e:
                        xs.append(float(e[1])); ys.append(float(e[2]))
    for p in pins(sym, unit):
        xs.append(p["x"]); ys.append(p["y"])
    if not xs:
        return (-2.54, -2.54, 2.54, 2.54)
    return (min(xs), min(ys), max(xs), max(ys))


def footprint_exists(fp):
    lib, name = fp.split(":", 1)
    return os.path.exists(os.path.join(FP_DIR, lib + ".pretty", name + ".kicad_mod"))
