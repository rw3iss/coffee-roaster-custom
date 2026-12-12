"""
Tiny KiCad 10 schematic generator.

Parts are described as data (ref, symbol, value, footprint, pin -> net). Every
pin gets a short wire stub and a net label (local, global, or power symbol), so
connectivity is defined by net names. Parts are packed into titled blocks.
"""
import uuid as _uuid
import kicadlib as K
from sexpr import Sym, dump, q, fmt_num

GRID = 1.27
STUB = 2.54
POWER_NETS = {"GND": "power:GND", "+3V3": "power:+3V3", "+5V": "power:+5V",
              "+12V": "power:+12V", "VBUS": "power:VBUS"}
PROJECT = "roaster-controller"
TWO_PIN_VERTICAL = {"Device:R", "Device:C", "Device:Fuse", "Device:Polyfuse", "Device:L",
                    "Device:FerriteBead", "Device:Varistor"}
_ns = _uuid.UUID("6f1c2d3e-0000-4000-8000-726f61737472")


def uid(*key):
    return str(_uuid.uuid5(_ns, "/".join(str(k) for k in key)))


def snap(v):
    return round(round(v / GRID) * GRID, 4)


# ---------------------------------------------------------------- part model
class Part:
    def __init__(self, ref, lib, value, fp="", pins=None, mpn="", mfr="", dnp=False,
                 desc="", unit=1, rot=0, **fields):
        self.ref, self.lib, self.value, self.fp = ref, lib, value, fp
        self.pins = pins or {}
        self.mpn, self.mfr, self.dnp, self.desc = mpn, mfr, dnp, desc
        self.unit, self.rot, self.fields = unit, rot, fields
        self.sym = K.load_symbol(lib)
        if rot == 0 and lib in TWO_PIN_VERTICAL and not any(n in POWER_NETS for n in self.pins.values()):
            self.rot = 90
        if fp and not K.footprint_exists(fp):
            raise ValueError(f"{ref}: footprint not found: {fp}")
        if not fp:
            d = [p for p in K.find_all(self.sym, "property") if p[1] == "Footprint"]
            self.fp = d[0][2] if d else ""

    def resolved_pins(self):
        """List of (pin dict, net or None). Hidden pins stacked on a visible pin are skipped."""
        lib_pins = K.pins(self.sym, self.unit)
        visible_pos = {(p["x"], p["y"]) for p in lib_pins if not p["hidden"]}
        by_num = {p["number"]: p for p in lib_pins}
        out = {}
        for key, net in self.pins.items():
            key = str(key)
            if key in by_num:
                out[key] = net
                continue
            hits = [p["number"] for p in lib_pins if p["name"] == key]
            if not hits:
                raise KeyError(f"{self.ref}: no pin {key!r} in {self.lib}")
            for h in hits:
                out[h] = net
        res = []
        for p in lib_pins:
            if p["type"] == "no_connect":
                continue
            if p["hidden"] and (p["x"], p["y"]) in visible_pos:
                continue
            res.append((p, out.get(p["number"])))
        return res


# --------------------------------------------------------------- geometry
def xform(rot, x, y):
    """Lib coords (y up) -> schematic offset (y down) for a symbol rotation."""
    x, y = x, -y
    if rot == 0:
        return x, y
    if rot == 90:
        return y, -x
    if rot == 180:
        return -x, -y
    if rot == 270:
        return -y, x
    raise ValueError(rot)


_DIRS = {0: (1, 0), 90: (0, -1), 180: (-1, 0), 270: (0, 1)}  # lib angle -> screen dir (y down)


def outward(pin, rot):
    """Unit vector pointing away from the body at the pin's connection point."""
    dx, dy = _DIRS[pin["angle"] % 360]          # direction toward body (screen coords)
    # rotate direction by symbol rotation (screen coords, CCW visual)
    for _ in range((rot // 90) % 4):
        dx, dy = dy, -dx
    return -dx, -dy


def text_w(s, size=1.27):
    return len(s) * size * 0.72 + 1.5


# --------------------------------------------------------------- sheet
class Sheet:
    def __init__(self, name, filename, title, paper="A3", page=1):
        self.name, self.filename, self.title, self.paper, self.page = name, filename, title, paper, page
        self.uuid = uid("sheet", filename)
        self.blocks = []
        self.notes = []          # (x, y, text, size)

    def block(self, title, parts, cols=None, note=None):
        self.blocks.append(dict(title=title, parts=parts, cols=cols, note=note))
        return parts

    def all_parts(self):
        return [p for b in self.blocks for p in b["parts"]]


class Design:
    def __init__(self, title, rev, date, company="", project=PROJECT):
        self.title, self.rev, self.date, self.company = title, rev, date, company
        self.project = project
        self.sheets = []
        self.root_uuid = uid("root")
        self.root_notes = []

    def sheet(self, *a, **k):
        s = Sheet(*a, page=len(self.sheets) + 2, **k)
        self.sheets.append(s)
        return s

    # ---------------------------------------------------------- net scope
    def net_scope(self):
        where = {}
        for s in self.sheets:
            for p in s.all_parts():
                for _, net in p.resolved_pins():
                    if net and net != "NC":
                        where.setdefault(net, set()).add(s.filename)
        return where

    # ---------------------------------------------------------- writers
    def write(self, outdir):
        import os, json
        os.makedirs(outdir, exist_ok=True)
        scope = self.net_scope()
        self._pwr = 0
        for s in self.sheets:
            with open(os.path.join(outdir, s.filename), "w") as f:
                f.write(self._sheet_file(s, scope))
        with open(os.path.join(outdir, self.project + ".kicad_sch"), "w") as f:
            f.write(self._root_file())
        pro = {
            "meta": {"filename": self.project + ".kicad_pro", "version": 3},
            "sheets": [[self.root_uuid, "Root"]] + [[s.uuid, s.name] for s in self.sheets],
            "text_variables": {},
            "boards": [], "libraries": {"pinned_footprint_libs": [], "pinned_symbol_libs": []},
        }
        pro_path = os.path.join(outdir, self.project + ".kicad_pro")
        if not os.path.exists(pro_path):
            with open(pro_path, "w") as f:
                json.dump(pro, f, indent=2)

    # ---------------------------------------------------------- helpers
    def _title_block(self, sheet_title):
        return (f'\t(title_block\n\t\t(title {q(self.title)})\n\t\t(date {q(self.date)})\n'
                f'\t\t(rev {q(self.rev)})\n\t\t(company {q(self.company)})\n'
                f'\t\t(comment 1 {q(sheet_title)})\n\t)\n')

    def _lib_symbols(self, lib_ids):
        out = "\t(lib_symbols\n"
        for lid in sorted(lib_ids):
            out += dump(K.load_symbol(lid), 2) + "\n"
        return out + "\t)\n"

    def _prop(self, name, value, x, y, hide=False, size=1.27, justify=None, angle=0):
        j = f"\n\t\t\t\t(justify {justify})" if justify else ""
        h = "\n\t\t\t(hide yes)" if hide else ""
        return (f'\t\t(property {q(name)} {q(value)}\n\t\t\t(at {fmt_num(x)} {fmt_num(y)} {angle}){h}\n'
                f'\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size {size} {size})\n\t\t\t\t){j}\n\t\t\t)\n\t\t)\n')

    def _symbol_inst(self, sheet, lib, ref, value, x, y, rot=0, fp="", fields=None, dnp=False,
                     in_bom=True, pin_numbers=(), ref_pos=None, val_pos=None, unit=1, hide_ref=False, on_board=None):
        on_board = in_bom if on_board is None else on_board
        fa = 90 if rot in (90, 270) and not lib.startswith("power:") else 0
        u = uid(sheet.filename, ref, x, y)
        rp = ref_pos or (x, y - 2)
        vp = val_pos or (x, y + 2)
        s = (f'\t(symbol\n\t\t(lib_id {q(lib)})\n\t\t(at {fmt_num(x)} {fmt_num(y)} {rot})\n\t\t(unit {unit})\n'
             f'\t\t(body_style 1)\n\t\t(exclude_from_sim no)\n\t\t(in_bom {"yes" if in_bom else "no"})\n'
             f'\t\t(on_board {"yes" if on_board else "no"})\n\t\t(in_pos_files {"yes" if in_bom else "no"})\n'
             f'\t\t(dnp {"yes" if dnp else "no"})\n\t\t(uuid {q(u)})\n')
        s += self._prop("Reference", ref, rp[0], rp[1], hide=hide_ref, justify=rp[2] if len(rp) > 2 else None, angle=fa)
        s += self._prop("Value", value, vp[0], vp[1], justify=vp[2] if len(vp) > 2 else None, angle=fa)
        s += self._prop("Footprint", fp, x, y, hide=True)
        s += self._prop("Datasheet", "", x, y, hide=True)
        s += self._prop("Description", (fields or {}).pop("Description", ""), x, y, hide=True)
        for k, v in (fields or {}).items():
            s += self._prop(k, v, x, y, hide=True)
        for n in pin_numbers:
            s += f'\t\t(pin {q(n)}\n\t\t\t(uuid {q(uid(u, "pin", n))})\n\t\t)\n'
        s += (f'\t\t(instances\n\t\t\t(project {q(self.project)}\n\t\t\t\t(path {q("/" + self.root_uuid + "/" + sheet.uuid)}\n'
              f'\t\t\t\t\t(reference {q(ref)})\n\t\t\t\t\t(unit {unit})\n\t\t\t\t)\n\t\t\t)\n\t\t)\n\t)\n')
        return s

    def _wire(self, x1, y1, x2, y2):
        return (f'\t(wire\n\t\t(pts\n\t\t\t(xy {fmt_num(x1)} {fmt_num(y1)}) (xy {fmt_num(x2)} {fmt_num(y2)})\n\t\t)\n'
                f'\t\t(stroke\n\t\t\t(width 0)\n\t\t\t(type default)\n\t\t)\n\t\t(uuid {q(uid("w", x1, y1, x2, y2))})\n\t)\n')

    def _label(self, net, x, y, d, glob):
        ang, just = {(-1, 0): (180, "right"), (1, 0): (0, "left"),
                     (0, -1): (90, "left"), (0, 1): (270, "right")}[d]
        u = uid("lbl", net, x, y)
        if glob:
            return (f'\t(global_label {q(net)}\n\t\t(shape bidirectional)\n\t\t(at {fmt_num(x)} {fmt_num(y)} {ang})\n'
                    f'\t\t(fields_autoplaced yes)\n\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n'
                    f'\t\t\t(justify {just})\n\t\t)\n\t\t(uuid {q(u)})\n'
                    f'\t\t(property "Intersheetrefs" "${{INTERSHEET_REFS}}"\n\t\t\t(at {fmt_num(x)} {fmt_num(y)} 0)\n'
                    f'\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t\t(hide yes)\n\t\t\t)\n\t\t)\n\t)\n')
        vj = "bottom" if d[1] == 0 or True else ""
        return (f'\t(label {q(net)}\n\t\t(at {fmt_num(x)} {fmt_num(y)} {ang})\n\t\t(effects\n\t\t\t(font\n'
                f'\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n\t\t\t(justify {just} {vj})\n\t\t)\n\t\t(uuid {q(u)})\n\t)\n')

    def _power(self, sheet, net, x, y, d):
        self._pwr += 1
        lib = POWER_NETS[net]
        is_gnd = net == "GND"
        # body direction of the unrotated symbol: GND points down, rails point up
        body = (0, 1) if is_gnd else (0, -1)
        rot = 0
        b = body
        for r in (0, 90, 180, 270):
            if b == d:
                rot = r
                break
            b = (b[1], -b[0])  # rotate CCW visually (y down)
        lx, ly = x + d[0] * 3.2, y + d[1] * 3.2
        just = None
        if d[0] != 0:
            just = "left" if d[0] > 0 else "right"
            lx, ly = x + d[0] * 3.0, y
        return self._symbol_inst(sheet, lib, f"#PWR{self._pwr:03d}", net, x, y, rot=rot, in_bom=False,
                                 pin_numbers=["1"], ref_pos=(x, y, None), val_pos=(lx, ly, just) if just else (lx, ly + (1.5 if d[1] > 0 else -0.5)),
                                 hide_ref=True)

    def _text(self, txt, x, y, size=1.27, bold=False):
        b = "\n\t\t\t\t(bold yes)" if bold else ""
        return (f'\t(text {q(txt)}\n\t\t(exclude_from_sim no)\n\t\t(at {fmt_num(x)} {fmt_num(y)} 0)\n'
                f'\t\t(effects\n\t\t\t(font\n\t\t\t\t(size {size} {size}){b}\n\t\t\t)\n\t\t\t(justify left top)\n\t\t)\n'
                f'\t\t(uuid {q(uid("txt", txt[:40], x, y))})\n\t)\n')

    def _rect(self, x1, y1, x2, y2):
        return (f'\t(rectangle\n\t\t(start {fmt_num(x1)} {fmt_num(y1)})\n\t\t(end {fmt_num(x2)} {fmt_num(y2)})\n'
                f'\t\t(stroke\n\t\t\t(width 0)\n\t\t\t(type dash)\n\t\t)\n\t\t(fill\n\t\t\t(type none)\n\t\t)\n'
                f'\t\t(uuid {q(uid("rect", x1, y1, x2, y2))})\n\t)\n')

    def _noconn(self, x, y):
        return f'\t(no_connect\n\t\t(at {fmt_num(x)} {fmt_num(y)})\n\t\t(uuid {q(uid("nc", x, y))})\n\t)\n'

    # ---------------------------------------------------------- part extents
    def _extent(self, part, scope):
        x0, y0, x1, y1 = K.bbox(part.sym, part.unit)
        # convert to screen offsets under rotation
        corners = [xform(part.rot, x, y) for x, y in ((x0, y0), (x1, y1), (x0, y1), (x1, y0))]
        l = -min(c[0] for c in corners); r = max(c[0] for c in corners)
        t = -min(c[1] for c in corners); b = max(c[1] for c in corners)
        t += 3; b += 3  # reference/value text
        tw = max(text_w(part.ref), text_w(part.value))
        vert = [outward(p, part.rot) for p, n in part.resolved_pins() if n and n != "NC"]
        if any(dd[1] != 0 for dd in vert):
            r = max(r, r + 1.5 + tw)
        else:
            l = max(l, tw / 2); r = max(r, tw / 2)
        for p, net in part.resolved_pins():
            d = outward(p, part.rot)
            px, py = xform(part.rot, p["x"], p["y"])
            if net is None or net == "NC":
                ln = 1.5
            elif net in POWER_NETS:
                if d[0]:
                    ln = STUB + text_w(net) / 2 + 1
                    if net == "GND": b = max(b, py + 9)
                    else: t = max(t, -py + 9)
                else:
                    ln = STUB + 6.5
            else:
                ln = STUB + text_w(net) + (3 if len(scope.get(net, ())) > 1 else 0)
            if d == (-1, 0): l = max(l, -px + ln)
            if d == (1, 0): r = max(r, px + ln)
            if d == (0, -1): t = max(t, -py + ln)
            if d == (0, 1): b = max(b, py + ln)
        return l, r, t, b

    # ---------------------------------------------------------- sheet file
    def _sheet_file(self, sheet, scope):
        paper_w = {"A4": 297, "A3": 420, "A2": 594, "A1": 841}[sheet.paper]
        paper_h = {"A4": 210, "A3": 297, "A2": 420, "A1": 594}[sheet.paper]
        body = ""
        libs = set()
        margin_x, y_cursor = 12.7, 15.24
        x_cursor, row_h = margin_x, 0
        max_x = paper_w - 12.7
        for blk in sheet.blocks:
            parts = blk["parts"]
            exts = [self._extent(p, scope) for p in parts]
            # lay parts left to right in rows inside the block
            bw = min(max_x - margin_x, sum(e[0] + e[1] + 5.08 for e in exts) + 10)
            placements, cx, cy, rh, used_w = [], 5.08, 10.16, 0, 0
            for p, e in zip(parts, exts):
                w = e[0] + e[1]
                if cx + w > bw - 2.54 and cx > 5.08:
                    cx, cy, rh = 5.08, cy + rh + 3.81, 0
                placements.append((p, cx + e[0], cy + e[2]))
                cx += w + 5.08
                used_w = max(used_w, cx)
                rh = max(rh, e[2] + e[3])
            bh = cy + rh + 3.81
            if blk["note"]:
                nlines = blk["note"].count("\n") + 1
                note_y = bh
                bh += nlines * 2.2 + 3
            bw = used_w + 2.54
            if x_cursor + bw > max_x and x_cursor > margin_x:
                x_cursor, y_cursor, row_h = margin_x, y_cursor + row_h + 5.08, 0
            ox, oy = snap(x_cursor), snap(y_cursor)
            if ox + bw > paper_w - 122 and oy + bh > paper_h - 47:
                print(f"WARNING: {sheet.filename} block '{blk['title']}' overlaps the title block")
            body += self._rect(ox, oy, ox + snap(bw), oy + snap(bh))
            body += self._text(blk["title"], ox + 1.27, oy + 1.27, size=2.0, bold=True)
            if blk["note"]:
                body += self._text(blk["note"], ox + 2.54, oy + note_y, size=1.27)
            for p, px, py in placements:
                X, Y = snap(ox + px), snap(oy + py)
                body += self._place(sheet, p, X, Y, scope, libs)
            x_cursor += bw + 7.62
            row_h = max(row_h, bh)
        bottom = y_cursor + row_h
        for (x, y, txt, size) in sheet.notes:
            body += self._text(txt, x, y if y else bottom + 7.62, size=size)
        sheet.used_h = bottom
        if bottom > paper_h - 30:
            print(f"WARNING: {sheet.filename} content height {bottom:.0f}mm exceeds {sheet.paper}")
        head = (f'(kicad_sch\n\t(version 20260306)\n\t(generator "eeschema")\n\t(generator_version "10.0")\n'
                f'\t(uuid {q(sheet.uuid)})\n\t(paper {q(sheet.paper)})\n')
        head += self._title_block(sheet.title)
        head += self._lib_symbols(libs)
        return head + body + "\t(embedded_fonts no)\n)\n"

    def _place(self, sheet, part, X, Y, scope, libs):
        out = ""
        libs.add(part.lib)
        fields = dict(part.fields)
        if part.mpn:
            fields["MPN"] = part.mpn
        if part.mfr:
            fields["Manufacturer"] = part.mfr
        if part.desc:
            fields["Description"] = part.desc
        pins = part.resolved_pins()
        x0, y0, x1, y1 = K.bbox(part.sym, part.unit)
        corners = [xform(part.rot, x, y) for x, y in ((x0, y0), (x1, y1))]
        top = min(c[1] for c in corners); bot = max(c[1] for c in corners)
        left = min(c[0] for c in corners)
        # put ref/value above/below body; for wide parts align left
        has_top_pins = any(outward(p, part.rot) == (0, -1) and n for p, n in pins)
        has_bot_pins = any(outward(p, part.rot) == (0, 1) and n for p, n in pins)
        if has_top_pins or has_bot_pins:
            rp = (X + left - 1.27, Y + top - 1.27, "right bottom") if (x1 - x0) < 8 else (X + left, Y + top - 1.27, "left bottom")
            vp = (X + left - 1.27, Y + top + 1.27, "right top") if (x1 - x0) < 8 else (X + left, Y + bot + 1.27, "left top")
            if (x1 - x0) < 8:
                rp = (X + abs(left) + 1.27 + 1.0, Y - 1.27, "left bottom")
                vp = (X + abs(left) + 1.27 + 1.0, Y + 1.27, "left top")
        else:
            rp = (X, Y + top - 1.27, None)
            vp = (X, Y + bot + 1.27 + (0.5 if part.lib.startswith("Device:R") else 0), None)
        out += self._symbol_inst(sheet, part.lib, part.ref, part.value, X, Y, rot=part.rot, fp=part.fp,
                                 fields=fields, dnp=part.dnp, pin_numbers=[p["number"] for p in K.pins(part.sym, part.unit)],
                                 ref_pos=rp, val_pos=vp, unit=part.unit, hide_ref=part.ref.startswith("#"),
                                 in_bom=not part.ref.startswith(("#", "H", "TP")),
                                 on_board=not part.ref.startswith("#"))
        ends = []
        for p, net in pins:
            ddx, ddy = xform(part.rot, p["x"], p["y"])
            dd = outward(p, part.rot)
            ends.append((round(X + ddx + dd[0] * STUB, 4), round(Y + ddy + dd[1] * STUB, 4)))
        for p, net in pins:
            dx, dy = xform(part.rot, p["x"], p["y"])
            px, py = round(X + dx, 4), round(Y + dy, 4)
            d = outward(p, part.rot)
            if net is None or net == "NC":
                out += self._noconn(px, py)
                if net is None and not part.ref.startswith("H"):
                    print(f"  note: {sheet.filename} {part.ref} pin {p['number']} ({p['name']}) unconnected")
                continue
            ex, ey = round(px + d[0] * STUB, 4), round(py + d[1] * STUB, 4)
            out += self._wire(px, py, ex, ey)
            if net in POWER_NETS:
                libs.add(POWER_NETS[net])
                v = (0, 1) if net == "GND" else (0, -1)
                blocked = any(abs(e[0] - ex) < 0.01 and 0.01 < (e[1] - ey) * v[1] < 7.7 for e in ends)
                if d[0] != 0 and not blocked:
                    fx, fy = ex, round(ey + v[1] * STUB, 4)
                    out += self._wire(ex, ey, fx, fy)
                    out += self._power(sheet, net, fx, fy, v)
                else:
                    out += self._power(sheet, net, ex, ey, d)
            else:
                out += self._label(net, ex, ey, d, glob=len(scope.get(net, ())) > 1)
        return out

    # ---------------------------------------------------------- root file
    def _root_file(self):
        body = ""
        x, y = 20.32, 30.48
        for i, s in enumerate(self.sheets):
            sx, sy = x + (i % 3) * 129.54, y + (i // 3) * 30.48
            w, h = 119.38, 17.78
            body += (f'\t(sheet\n\t\t(at {fmt_num(sx)} {fmt_num(sy)})\n\t\t(size {fmt_num(w)} {fmt_num(h)})\n'
                     f'\t\t(exclude_from_sim no)\n\t\t(in_bom yes)\n\t\t(on_board yes)\n\t\t(dnp no)\n'
                     f'\t\t(fields_autoplaced yes)\n\t\t(stroke\n\t\t\t(width 0.1524)\n\t\t\t(type solid)\n\t\t)\n'
                     f'\t\t(fill\n\t\t\t(color 0 0 0 0.0000)\n\t\t)\n\t\t(uuid {q(s.uuid)})\n'
                     f'\t\t(property "Sheetname" {q(s.name)}\n\t\t\t(at {fmt_num(sx)} {fmt_num(sy - 0.7)} 0)\n'
                     f'\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t\t(bold yes)\n\t\t\t\t)\n'
                     f'\t\t\t\t(justify left bottom)\n\t\t\t)\n\t\t)\n'
                     f'\t\t(property "Sheetfile" {q(s.filename)}\n\t\t\t(at {fmt_num(sx)} {fmt_num(sy + h + 0.6)} 0)\n'
                     f'\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t\t(justify left top)\n\t\t\t)\n\t\t)\n'
                     f'\t\t(instances\n\t\t\t(project {q(self.project)}\n\t\t\t\t(path {q("/" + self.root_uuid)}\n'
                     f'\t\t\t\t\t(page {q(str(s.page))})\n\t\t\t\t)\n\t\t\t)\n\t\t)\n\t)\n')
            body += self._text(s.title, sx + 1.5, sy + 2.5, size=1.27)
        for (tx, ty, txt, size) in self.root_notes:
            body += self._text(txt, tx, ty, size=size)
        head = (f'(kicad_sch\n\t(version 20260306)\n\t(generator "eeschema")\n\t(generator_version "10.0")\n'
                f'\t(uuid {q(self.root_uuid)})\n\t(paper "A3")\n')
        head += self._title_block("Top level / overview")
        head += "\t(lib_symbols\n\t)\n"
        return (head + body + '\t(sheet_instances\n\t\t(path "/"\n\t\t\t(page "1")\n\t\t)\n\t)\n'
                + "\t(embedded_fonts no)\n)\n")
