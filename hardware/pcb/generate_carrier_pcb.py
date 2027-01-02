#!/usr/bin/env python3
"""Generate the opendraft-esp32 100x80mm 2-layer KiCad 10 carrier PCB & JLCPCB fab CSVs.

Run using KiCad's bundled Python so the official installed .pretty footprints are loaded:
  /Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 \
      hardware/pcb/generate_carrier_pcb.py
"""

from __future__ import annotations

import csv
import json
import math
import pathlib
import uuid

import pcbnew

OUT_DIR = pathlib.Path(__file__).resolve().parent
FAB_DIR = OUT_DIR / "fab"
FP_BASE = pathlib.Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints")
PROJECT_NAME = "opendraft-carrier"

# Deterministic UUIDs for reproducible git diffs
_UUID_NS = uuid.UUID("c3a1f7e2-6d4b-4b88-9a51-0d1e2f3a4b5c")


def det_uuid(key: str) -> str:
    return str(uuid.uuid5(_UUID_NS, key))


def mm(val: float) -> int:
    return pcbnew.FromMM(val)


def v2i(x: float, y: float) -> pcbnew.VECTOR2I:
    return pcbnew.VECTOR2I(mm(x), mm(y))


def add_track(
    board: pcbnew.BOARD,
    net: pcbnew.NETINFO_ITEM,
    layer: int,
    width_mm: float,
    pts: list[tuple[float, float]],
) -> None:
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        if math.isclose(x1, x2, abs_tol=1e-4) and math.isclose(y1, y2, abs_tol=1e-4):
            continue
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(v2i(x1, y1))
        t.SetEnd(v2i(x2, y2))
        t.SetWidth(mm(width_mm))
        t.SetLayer(layer)
        t.SetNet(net)
        board.Add(t)


def add_via(
    board: pcbnew.BOARD,
    net: pcbnew.NETINFO_ITEM,
    x: float,
    y: float,
    dia_mm: float = 0.8,
    drill_mm: float = 0.4,
) -> None:
    via = pcbnew.PCB_VIA(board)
    via.SetPosition(v2i(x, y))
    via.SetWidth(mm(dia_mm))
    via.SetDrill(mm(drill_mm))
    via.SetNet(net)
    via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    board.Add(via)


def add_edge_line(board: pcbnew.BOARD, x1: float, y1: float, x2: float, y2: float) -> None:
    seg = pcbnew.PCB_SHAPE(board)
    seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
    seg.SetLayer(pcbnew.Edge_Cuts)
    seg.SetStart(v2i(x1, y1))
    seg.SetEnd(v2i(x2, y2))
    seg.SetWidth(mm(0.15))
    board.Add(seg)


def add_edge_arc(
    board: pcbnew.BOARD,
    x1: float,
    y1: float,
    xm: float,
    ym: float,
    x2: float,
    y2: float,
) -> None:
    arc = pcbnew.PCB_SHAPE(board)
    arc.SetShape(pcbnew.SHAPE_T_ARC)
    arc.SetLayer(pcbnew.Edge_Cuts)
    arc.SetArcGeometry(v2i(x1, y1), v2i(xm, ym), v2i(x2, y2))
    arc.SetWidth(mm(0.15))
    board.Add(arc)


def add_silk_line(
    board: pcbnew.BOARD,
    x1: float,
    y1: float,
    x2: float,
    y2: float,
    width_mm: float = 0.15,
    layer: int = pcbnew.F_SilkS,
) -> None:
    seg = pcbnew.PCB_SHAPE(board)
    seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
    seg.SetLayer(layer)
    seg.SetStart(v2i(x1, y1))
    seg.SetEnd(v2i(x2, y2))
    seg.SetWidth(mm(width_mm))
    board.Add(seg)


def add_silk_rect(
    board: pcbnew.BOARD,
    x1: float,
    y1: float,
    x2: float,
    y2: float,
    width_mm: float = 0.2,
    layer: int = pcbnew.F_SilkS,
) -> None:
    add_silk_line(board, x1, y1, x2, y1, width_mm, layer)
    add_silk_line(board, x2, y1, x2, y2, width_mm, layer)
    add_silk_line(board, x2, y2, x1, y2, width_mm, layer)
    add_silk_line(board, x1, y2, x1, y1, width_mm, layer)


def add_silk_text(
    board: pcbnew.BOARD,
    text: str,
    x: float,
    y: float,
    size_mm: float = 1.0,
    thick_mm: float = 0.16,
    layer: int = pcbnew.F_SilkS,
    angle_deg: float = 0.0,
    h_justify: int = pcbnew.GR_TEXT_H_ALIGN_CENTER,
) -> None:
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(v2i(x, y))
    t.SetLayer(layer)
    t.SetTextSize(v2i(size_mm, size_mm))
    t.SetTextThickness(mm(thick_mm))
    t.SetTextAngleDegrees(angle_deg)
    t.SetHorizJustify(h_justify)
    if layer == pcbnew.B_SilkS:
        t.SetMirrored(True)
    board.Add(t)


def add_keepout_zone(
    board: pcbnew.BOARD,
    pts: list[tuple[float, float]],
    layers: list[int],
    name: str,
) -> None:
    zone = pcbnew.ZONE(board)
    lset = pcbnew.LSET()
    for lyr in layers:
        lset.AddLayer(lyr)
    zone.SetLayerSet(lset)
    zone.SetIsRuleArea(True)
    zone.SetZoneName(name)
    zone.SetDoNotAllowTracks(False)
    zone.SetDoNotAllowVias(False)
    zone.SetDoNotAllowPads(False)
    zone.SetDoNotAllowZoneFills(True)
    zone.SetDoNotAllowFootprints(False)
    outline = zone.Outline()
    outline.NewOutline()
    for x, y in pts:
        outline.Append(mm(x), mm(y))
    board.Add(zone)


def add_milled_l_slot(board: pcbnew.BOARD) -> None:
    """2.0 mm wide L-shaped milled isolation slot separating 230V AC corner from DC zone.

    Horizontal arm: x = 6.0 .. 34.0, y = 44.0 .. 46.0 (under IRM-05-5 belly)
    Vertical arm:   x = 32.0 .. 34.0, y = 46.0 .. 73.0 (leaves 7 mm FR-4 tab at bottom)
    """
    pts = [
        (6.0, 44.0),
        (34.0, 44.0),
        (34.0, 73.0),
        (32.0, 73.0),
        (32.0, 46.0),
        (6.0, 46.0),
        (6.0, 44.0),
    ]
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        add_edge_line(board, x1, y1, x2, y2)


def add_rounded_board_outline(
    board: pcbnew.BOARD, width: float = 100.0, height: float = 80.0, r: float = 2.0
) -> None:
    d = r * (1.0 - 1.0 / math.sqrt(2.0))
    # Top, Right, Bottom, Left edges
    add_edge_line(board, r, 0.0, width - r, 0.0)
    add_edge_arc(board, width - r, 0.0, width - d, d, width, r)
    add_edge_line(board, width, r, width, height - r)
    add_edge_arc(board, width, height - r, width - d, height - d, width - r, height)
    add_edge_line(board, width - r, height, r, height)
    add_edge_arc(board, r, height, d, height - d, 0.0, height - r)
    add_edge_line(board, 0.0, height - r, 0.0, r)
    add_edge_arc(board, 0.0, r, d, d, r, 0.0)


def load_fp(
    board: pcbnew.BOARD,
    lib_dir: str,
    fp_name: str,
    ref: str,
    value: str,
    x: float,
    y: float,
    rot_deg: float = 0.0,
    ref_offset: tuple[float, float] = (0.0, -2.5),
    ref_size: float = 0.9,
    dnp: bool = False,
    hide_ref: bool = False,
) -> pcbnew.FOOTPRINT:
    fp = pcbnew.FootprintLoad(str(FP_BASE / lib_dir), fp_name)
    fp.SetFPID(pcbnew.LIB_ID(lib_dir.removesuffix(".pretty"), fp_name))
    fp.SetReference(ref)
    fp.SetValue(value)
    fp.SetPosition(v2i(x, y))
    fp.SetOrientationDegrees(rot_deg)
    if dnp:
        fp.SetDNP(True)
    ref_field = fp.Reference()
    ref_field.SetTextSize(v2i(ref_size, ref_size))
    ref_field.SetTextThickness(mm(0.14))
    ref_field.SetPosition(v2i(x + ref_offset[0], y + ref_offset[1]))
    ref_field.SetTextAngleDegrees(0.0)
    if hide_ref:
        ref_field.SetVisible(False)
    val_field = fp.Value()
    val_field.SetVisible(False)
    board.Add(fp)
    return fp


def pad_pos(fp: pcbnew.FOOTPRINT, num: str) -> tuple[float, float]:
    for p in fp.Pads():
        if p.GetNumber() == num:
            pos = p.GetPosition()
            return (pcbnew.ToMM(pos.x), pcbnew.ToMM(pos.y))
    raise KeyError(f"Pad {num} not found on {fp.GetReference()}")


def assign_pad_nets(
    fp: pcbnew.FOOTPRINT, nets: dict[str, pcbnew.NETINFO_ITEM], mapping: dict[str, str]
) -> None:
    for p in fp.Pads():
        net_name = mapping.get(p.GetNumber())
        if net_name:
            p.SetNet(nets[net_name])


def write_project_file() -> None:
    pro = {
        "board": {
            "3dviewports": [],
            "design_settings": {
                "defaults": {
                    "board_outline_line_width": 0.15,
                    "copper_line_width": 0.25,
                    "copper_text_size_h": 1.0,
                    "copper_text_size_v": 1.0,
                    "copper_text_thickness": 0.15,
                    "courtyard_line_width": 0.05,
                    "fab_line_width": 0.1,
                    "fab_text_size_h": 1.0,
                    "fab_text_size_v": 1.0,
                    "fab_text_thickness": 0.15,
                    "silk_line_width": 0.15,
                    "silk_text_size_h": 1.0,
                    "silk_text_size_v": 1.0,
                    "silk_text_thickness": 0.15,
                },
                "rules": {
                    "max_error": 0.005,
                    "min_clearance": 0.2,
                    "min_connection": 0.0,
                    "min_copper_edge_clearance": 0.5,
                    "min_hole_clearance": 0.25,
                    "min_hole_to_hole": 0.25,
                    "min_microvia_diameter": 0.2,
                    "min_microvia_drill": 0.1,
                    "min_resolved_spokes": 1,
                    "min_silk_clearance": 0.0,
                    "min_text_height": 0.8,
                    "min_text_thickness": 0.08,
                    "min_through_hole_diameter": 0.3,
                    "min_track_width": 0.2,
                    "min_via_annular_width": 0.1,
                    "min_via_diameter": 0.45,
                    "solder_mask_to_copper_clearance": 0.0,
                    "use_height_for_length_calcs": True,
                },
                "track_widths": [0.0, 0.3, 0.6, 0.8, 2.0],
                "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.8, "drill": 0.4}],
            },
        },
        "meta": {"filename": f"{PROJECT_NAME}.kicad_pro", "version": 1},
        "net_settings": {
            "classes": [
                {
                    "bus_width": 12,
                    "clearance": 0.2,
                    "diff_pair_gap": 0.25,
                    "diff_pair_via_gap": 0.25,
                    "diff_pair_width": 0.2,
                    "line_style": 0,
                    "microvia_diameter": 0.3,
                    "microvia_drill": 0.1,
                    "name": "Default",
                    "pcb_color": "rgba(0, 0, 0, 0.000)",
                    "priority": 2147483647,
                    "schematic_color": "rgba(0, 0, 0, 0.000)",
                    "track_width": 0.3,
                    "tuning_profile": "",
                    "via_diameter": 0.8,
                    "via_drill": 0.4,
                    "wire_width": 6,
                },
                {
                    "bus_width": 12,
                    "clearance": 0.25,
                    "diff_pair_gap": 0.25,
                    "diff_pair_via_gap": 0.25,
                    "diff_pair_width": 0.25,
                    "line_style": 0,
                    "microvia_diameter": 0.3,
                    "microvia_drill": 0.1,
                    "name": "Power",
                    "pcb_color": "rgba(0, 0, 0, 0.000)",
                    "priority": 1,
                    "schematic_color": "rgba(0, 0, 0, 0.000)",
                    "track_width": 0.8,
                    "tuning_profile": "",
                    "via_diameter": 0.8,
                    "via_drill": 0.4,
                    "wire_width": 6,
                },
                {
                    "bus_width": 12,
                    "clearance": 2.0,
                    "diff_pair_gap": 0.25,
                    "diff_pair_via_gap": 0.25,
                    "diff_pair_width": 0.25,
                    "line_style": 0,
                    "microvia_diameter": 0.3,
                    "microvia_drill": 0.1,
                    "name": "Mains230V",
                    "pcb_color": "rgba(0, 0, 0, 0.000)",
                    "priority": 0,
                    "schematic_color": "rgba(0, 0, 0, 0.000)",
                    "track_width": 2.0,
                    "tuning_profile": "",
                    "via_diameter": 1.0,
                    "via_drill": 0.5,
                    "wire_width": 6,
                },
            ],
            "meta": {"version": 5},
            "net_colors": {},
            "netclass_assignments": {
                "AC_L": ["Mains230V"],
                "AC_N": ["Mains230V"],
                "+5V": ["Power"],
                "+3V3": ["Power"],
                "TFT_VCC": ["Power"],
                "GND": ["Power"],
            },
            "netclass_patterns": [],
        },
        "pcbnew": {"last_paths": {}, "page_layout_descr_file": ""},
        "schematic": {"drawing": {}, "legacy_lib_dir": "", "legacy_lib_list": []},
        "sheets": [[det_uuid("root-sheet"), "Root"]],
        "text_variables": {},
    }
    (OUT_DIR / f"{PROJECT_NAME}.kicad_pro").write_text(json.dumps(pro, indent=2) + "\n")


def _sym_pin(
    x: float, y: float, angle: float, length: float, name: str, num: str, ptype: str = "passive"
) -> str:
    return (
        f'\t\t\t\t(pin {ptype} line (at {x:.2f} {y:.2f} {angle:.0f}) (length {length:.2f})'
        f' (name "{name}" (effects (font (size 1.0 1.0))))'
        f' (number "{num}" (effects (font (size 1.0 1.0)))))'
    )


def _rect_lib_symbol(
    lib_id: str,
    prefix: str,
    value: str,
    footprint: str,
    pins_left: list[tuple[str, str, str]],
    pins_right: list[tuple[str, str, str]] | None = None,
    width: float = 10.16,
    pitch: float = 2.54,
) -> str:
    pins_right = pins_right or []
    nrows = max(len(pins_left), len(pins_right), 1)
    half_h = ((nrows - 1) * pitch) / 2.0 + 2.54
    half_w = width / 2.0
    lines = [
        f'\t\t(symbol "{lib_id}"',
        '\t\t\t(pin_names (offset 0.6))',
        '\t\t\t(exclude_from_sim no) (in_bom yes) (on_board yes) (in_pos_files yes)',
        f'\t\t\t(property "Reference" "{prefix}" (at 0 {half_h + 1.8:.2f} 0) (effects (font (size 1.27 1.27))))',
        f'\t\t\t(property "Value" "{value}" (at 0 {-half_h - 1.8:.2f} 0) (effects (font (size 1.27 1.27))))',
        f'\t\t\t(property "Footprint" "{footprint}" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))',
        f'\t\t\t(property "Datasheet" "" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))',
        f'\t\t\t(symbol "{lib_id.split(":")[-1]}_0_1"',
        f'\t\t\t\t(rectangle (start {-half_w:.2f} {half_h:.2f}) (end {half_w:.2f} {-half_h:.2f})'
        ' (stroke (width 0.254) (type default)) (fill (type background)))',
        '\t\t\t)',
        f'\t\t\t(symbol "{lib_id.split(":")[-1]}_1_1"',
    ]
    top_y = ((nrows - 1) * pitch) / 2.0
    for i, (num, name, ptype) in enumerate(pins_left):
        py = top_y - i * pitch
        lines.append(_sym_pin(-half_w - 2.54, py, 0, 2.54, name, num, ptype))
    for i, (num, name, ptype) in enumerate(pins_right):
        py = top_y - i * pitch
        lines.append(_sym_pin(half_w + 2.54, py, 180, 2.54, name, num, ptype))
    lines.append("\t\t\t)")
    lines.append("\t\t)")
    return "\n".join(lines)


def _sch_instance(
    ref: str,
    lib_id: str,
    value: str,
    footprint: str,
    x: float,
    y: float,
    pins: list[tuple[str, float, float, str | None]],
    dnp: bool = False,
    in_bom: bool = True,
    root_uuid: str = "",
) -> tuple[str, list[str]]:
    """Build symbol instance + global/net labels & no-connects."""
    u = det_uuid(f"sch-sym-{ref}")
    dnp_str = "yes" if dnp else "no"
    bom_str = "yes" if in_bom else "no"
    sym_lines = [
        f'\t(symbol (lib_id "{lib_id}") (at {x:.2f} {y:.2f} 0) (unit 1)',
        f'\t\t(exclude_from_sim no) (in_bom {bom_str}) (on_board yes) (dnp {dnp_str})',
        f'\t\t(uuid "{u}")',
        f'\t\t(property "Reference" "{ref}" (at {x:.2f} {y - 2.54:.2f} 0) (effects (font (size 1.27 1.27))))',
        f'\t\t(property "Value" "{value}" (at {x:.2f} {y + 2.54:.2f} 0) (effects (font (size 1.0 1.0))))',
        f'\t\t(property "Footprint" "{footprint}" (at {x:.2f} {y:.2f} 0) (hide yes) (effects (font (size 1.27 1.27))))',
        f'\t\t(property "Datasheet" "" (at {x:.2f} {y:.2f} 0) (hide yes) (effects (font (size 1.27 1.27))))',
    ]
    for pnum, _, _, _ in pins:
        sym_lines.append(f'\t\t(pin "{pnum}" (uuid "{det_uuid(f"pin-{ref}-{pnum}")}"))')
    sym_lines.extend(
        [
            "\t\t(instances",
            f'\t\t\t(project "{PROJECT_NAME}"',
            f'\t\t\t\t(path "/{root_uuid}" (reference "{ref}") (unit 1))',
            "\t\t\t)",
            "\t\t)",
            "\t)",
        ]
    )

    extras: list[str] = []
    for pnum, px, py, net in pins:
        if net is None:
            extras.append(
                f'\t(no_connect (at {px:.2f} {py:.2f}) (uuid "{det_uuid(f"nc-{ref}-{pnum}")}"))'
            )
        else:
            side_angle = 180 if px < x else 0
            justify = "right" if px < x else "left"
            # Place local net label right on the pin tip (with a 2.54 mm wire stub for visual clarity)
            wx = px - 2.54 if px < x else px + 2.54
            extras.append(
                f'\t(wire (pts (xy {px:.2f} {py:.2f}) (xy {wx:.2f} {py:.2f}))'
                f' (stroke (width 0) (type default)) (uuid "{det_uuid(f"w-{ref}-{pnum}")}"))'
            )
            extras.append(
                f'\t(global_label "{net}" (shape bidirectional) (at {wx:.2f} {py:.2f} {side_angle})'
                f' (effects (font (size 1.0 1.0)) (justify {justify}))'
                f' (uuid "{det_uuid(f"lbl-{ref}-{pnum}")}"))'
            )
    return "\n".join(sym_lines), extras


def write_schematic() -> None:
    root_uuid = det_uuid("root-sheet")
    lib_syms = [
        _rect_lib_symbol(
            "opendraft:IRM-05-5",
            "PS",
            "IRM-05-5",
            "Converter_ACDC:Converter_ACDC_MeanWell_IRM-05-xx_THT",
            pins_left=[("1", "AC/N", "power_in"), ("2", "AC/L", "power_in")],
            pins_right=[("4", "+Vo", "power_out"), ("3", "-Vo", "power_out")],
            width=12.7,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_2P_AC",
            "J",
            "AC_IN",
            "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
            pins_left=[("1", "L", "passive"), ("2", "N", "passive")],
            width=7.62,
        ),
        _rect_lib_symbol(
            "opendraft:Cap_Pol",
            "C",
            "100uF",
            "Capacitor_SMD:CP_Elec_6.3x5.4",
            pins_left=[("1", "+", "passive"), ("2", "-", "passive")],
            width=5.08,
        ),
        _rect_lib_symbol(
            "opendraft:Cap",
            "C",
            "100nF",
            "Capacitor_SMD:C_0805_2012Metric",
            pins_left=[("1", "1", "passive"), ("2", "2", "passive")],
            width=5.08,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_1x15",
            "J",
            "Conn_1x15",
            "Connector_PinSocket_2.54mm:PinSocket_1x15_P2.54mm_Vertical",
            pins_left=[(str(i), str(i), "passive") for i in range(1, 16)],
            width=7.62,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_1x07",
            "J",
            "Conn_1x07",
            "Connector_PinSocket_2.54mm:PinSocket_1x07_P2.54mm_Vertical",
            pins_left=[(str(i), str(i), "passive") for i in range(1, 8)],
            width=7.62,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_1x04_Dimmer",
            "J",
            "DIMMER",
            "Connector_JST:JST_XH_B4B-XH-A_1x04_P2.50mm_Vertical",
            pins_left=[("1", "3V3", "passive"), ("2", "GND", "passive"), ("3", "Z-C", "passive"), ("4", "PSM", "passive")],
            width=10.16,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_1x07_TFT",
            "J",
            "GC9A01_TFT",
            "Connector_JST:JST_XH_B7B-XH-A_1x07_P2.50mm_Vertical",
            pins_left=[
                ("1", "VCC", "passive"),
                ("2", "GND", "passive"),
                ("3", "SCL", "passive"),
                ("4", "SDA", "passive"),
                ("5", "DC", "passive"),
                ("6", "CS", "passive"),
                ("7", "RST", "passive"),
            ],
            width=10.16,
        ),
        _rect_lib_symbol(
            "opendraft:Conn_1x04_Spare",
            "J",
            "SPARE",
            "Connector_PinSocket_2.54mm:PinSocket_1x04_P2.54mm_Vertical",
            pins_left=[("1", "IO23", "passive"), ("2", "IO14", "passive"), ("3", "3V3", "passive"), ("4", "GND", "passive")],
            width=10.16,
        ),
        _rect_lib_symbol(
            "opendraft:SolderJumper3",
            "JP",
            "TFT_VCC",
            "Jumper:SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm",
            pins_left=[("1", "3V3", "passive"), ("2", "OUT", "passive"), ("3", "5V", "passive")],
            width=7.62,
        ),
        _rect_lib_symbol(
            "opendraft:MountingHole",
            "H",
            "M3",
            "MountingHole:MountingHole_3.2mm_M3",
            pins_left=[],
            width=5.08,
        ),
        _rect_lib_symbol(
            "opendraft:PWR_FLAG",
            "#FLG",
            "PWR_FLAG",
            "",
            pins_left=[("1", "PWR", "power_out")],
            width=5.08,
        ),
    ]

    def left_pins(cx: float, cy: float, width: float, names: list[str | None], pitch: float = 2.54):
        n = len(names)
        top_y = cy - ((n - 1) * pitch) / 2.0
        px = cx - width / 2.0 - 2.54
        return [(str(i + 1), px, top_y + i * pitch, net) for i, net in enumerate(names)]

    def right_pins(cx: float, cy: float, width: float, nums: list[str], names: list[str | None], pitch: float = 2.54):
        n = len(names)
        top_y = cy - ((n - 1) * pitch) / 2.0
        px = cx + width / 2.0 + 2.54
        return [(num, px, top_y + i * pitch, net) for i, (num, net) in enumerate(zip(nums, names))]

    symbols_out: list[str] = []
    extras_out: list[str] = []

    def place(ref, lib_id, val, fp, x, y, pins, dnp=False, in_bom=True):
        s, ex = _sch_instance(ref, lib_id, val, fp, x, y, pins, dnp=dnp, in_bom=in_bom, root_uuid=root_uuid)
        symbols_out.append(s)
        extras_out.extend(ex)

    # Power & AC zone (left)
    place(
        "J_AC", "opendraft:Conn_2P_AC", "AC_IN_230V",
        "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
        38.1, 45.72, left_pins(38.1, 45.72, 7.62, ["AC_L", "AC_N"]),
    )
    ps1_pins = [
        ("1", 73.66 - 6.35 - 2.54, 45.72 - 1.27, "AC_N"),
        ("2", 73.66 - 6.35 - 2.54, 45.72 + 1.27, "AC_L"),
        ("4", 73.66 + 6.35 + 2.54, 45.72 - 1.27, "+5V"),
        ("3", 73.66 + 6.35 + 2.54, 45.72 + 1.27, "GND"),
    ]
    place(
        "PS1", "opendraft:IRM-05-5", "IRM-05-5",
        "Converter_ACDC:Converter_ACDC_MeanWell_IRM-05-xx_THT",
        73.66, 45.72, ps1_pins, dnp=True,
    )
    # PWR_FLAG markers so ERC recognizes externally-fed mains & derived 3V3 rail
    place("#FLG01", "opendraft:PWR_FLAG", "PWR_FLAG", "", 38.1, 63.5, left_pins(38.1, 63.5, 5.08, ["AC_L"]), in_bom=False)
    place("#FLG02", "opendraft:PWR_FLAG", "PWR_FLAG", "", 38.1, 71.12, left_pins(38.1, 71.12, 5.08, ["AC_N"]), in_bom=False)
    place("#FLG03", "opendraft:PWR_FLAG", "PWR_FLAG", "", 38.1, 78.74, left_pins(38.1, 78.74, 5.08, ["+3V3"]), in_bom=False)

    place("C1", "opendraft:Cap_Pol", "100uF 16V", "Capacitor_SMD:CP_Elec_6.3x5.4", 109.22, 40.64, left_pins(109.22, 40.64, 5.08, ["+5V", "GND"]))
    place("C2", "opendraft:Cap", "100nF 50V", "Capacitor_SMD:C_0805_2012Metric", 109.22, 55.88, left_pins(109.22, 55.88, 5.08, ["+5V", "GND"]))

    # XIAO nRF52840 sockets
    place(
        "J_XIAO_L", "opendraft:Conn_1x07", "XIAO_LEFT",
        "Connector_PinSocket_2.54mm:PinSocket_1x07_P2.54mm_Vertical",
        38.1, 114.3, left_pins(38.1, 114.3, 7.62, [None, None, None, None, None, None, "UART1_RX"]),
    )
    place(
        "J_XIAO_R", "opendraft:Conn_1x07", "XIAO_RIGHT",
        "Connector_PinSocket_2.54mm:PinSocket_1x07_P2.54mm_Vertical",
        78.74, 114.3, left_pins(78.74, 114.3, 7.62, ["+5V", "GND", None, None, None, None, "UART1_TX"]),
    )

    # ESP32-C6-DevKitM-1 sockets
    esp_j1_nets = [
        "+3V3", None, "UART1_RX", "UART1_TX", None, None, None, None, None,
        "DIM_ZC", "DIM_PSM", "SPARE_IO14", "GND", "+5V", "GND",
    ]
    esp_j3_nets = [
        "GND", None, None, "SPARE_IO23", "TFT_RST", "TFT_CS", "TFT_DC", "TFT_SDA", "TFT_SCL",
        None, None, "GND", None, None, None,
    ]
    place(
        "J_ESP_L", "opendraft:Conn_1x15", "ESP32_C6_J1",
        "Connector_PinSocket_2.54mm:PinSocket_1x15_P2.54mm_Vertical",
        162.56, 76.2, left_pins(162.56, 76.2, 7.62, esp_j1_nets),
    )
    place(
        "J_ESP_R", "opendraft:Conn_1x15", "ESP32_C6_J3",
        "Connector_PinSocket_2.54mm:PinSocket_1x15_P2.54mm_Vertical",
        213.36, 76.2, left_pins(213.36, 76.2, 7.62, esp_j3_nets),
    )

    # Harness connectors & jumper & spare pads
    place(
        "J_DIMMER", "opendraft:Conn_1x04_Dimmer", "DIMMER_LOGIC",
        "Connector_JST:JST_XH_B4B-XH-A_1x04_P2.50mm_Vertical",
        127.0, 119.38, left_pins(127.0, 119.38, 10.16, ["+3V3", "GND", "DIM_ZC", "DIM_PSM"]),
    )
    place(
        "J_TFT", "opendraft:Conn_1x07_TFT", "GC9A01_TFT",
        "Connector_JST:JST_XH_B7B-XH-A_1x07_P2.50mm_Vertical",
        177.8, 134.62, left_pins(177.8, 134.62, 10.16, ["TFT_VCC", "GND", "TFT_SCL", "TFT_SDA", "TFT_DC", "TFT_CS", "TFT_RST"]),
    )
    place(
        "JP_TFT_VCC", "opendraft:SolderJumper3", "3V3_DEF_5V_OPT",
        "Jumper:SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm",
        228.6, 129.54, left_pins(228.6, 129.54, 7.62, ["+3V3", "TFT_VCC", "+5V"]), in_bom=False,
    )
    place(
        "J_SPARE", "opendraft:Conn_1x04_Spare", "SPARE_GPIO",
        "Connector_PinSocket_2.54mm:PinSocket_1x04_P2.54mm_Vertical",
        228.6, 152.4, left_pins(228.6, 152.4, 10.16, ["SPARE_IO23", "SPARE_IO14", "+3V3", "GND"]), dnp=True,
    )
    for i, hx in enumerate([25.4, 40.64, 55.88, 71.12], start=1):
        place(f"H{i}", "opendraft:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", hx, 165.1, [], in_bom=False)

    sch = "\n".join(
        [
            "(kicad_sch",
            "\t(version 20260101)",
            '\t(generator "eeschema")',
            '\t(generator_version "10.0")',
            f'\t(uuid "{root_uuid}")',
            '\t(paper "A4")',
            "\t(title_block",
            '\t\t(title "opendraft-esp32 Carrier PCB (100x80mm)")',
            '\t\t(date "2027-01-02")',
            '\t\t(rev "1.0")',
            '\t\t(company "opendraft-esp32")',
            '\t\t(comment 1 "230V AC zone (AC_L/AC_N) isolated from DC by >=8mm + 2mm milled slots")',
            '\t\t(comment 2 "JP_TFT_VCC pre-bridged to 3V3 (default). XIAO 3V3 (Pin 12) intentionally NC.")',
            "\t)",
            "\t(lib_symbols",
            *lib_syms,
            "\t)",
            '\t(text "230V AC HAZARDOUS INPUT ZONE (PS1 AC pins + J_AC) - Keep >= 8 mm from DC + milled slots" (at 25.4 27.94 0) (effects (font (size 1.6 1.6) bold) (justify left)))',
            '\t(text "LOW-VOLTAGE ISOLATED DC ZONE (5V / 3.3V Logic Only)" (at 101.6 27.94 0) (effects (font (size 1.6 1.6) bold) (justify left)))',
            '\t(text "NOTE: XIAO Pin 12 (3V3) MUST remain NC (never tie XIAO 3V3 to ESP32-C6 3V3)." (at 25.4 147.32 0) (effects (font (size 1.2 1.2)) (justify left)))',
            *symbols_out,
            *extras_out,
            "\t(sheet_instances",
            '\t\t(path "/" (page "1"))',
            "\t)",
            "\t(embedded_fonts no)",
            ")",
        ]
    )
    (OUT_DIR / f"{PROJECT_NAME}.kicad_sch").write_text(sch + "\n")


def build_pcb() -> dict[str, tuple[str, str, str, float, float, float]]:
    """Build PCB and return footprint info dict for CPL export."""
    board = pcbnew.BOARD()
    board.SetFileName(str(OUT_DIR / f"{PROJECT_NAME}.kicad_pcb"))

    # Board title block
    tb = board.GetTitleBlock()
    tb.SetTitle("opendraft-esp32 Carrier PCB (100x80mm)")
    tb.SetRevision("1.0")
    tb.SetDate("2027-01-02")
    tb.SetCompany("opendraft-esp32")

    # Configure copper stackup & basic rules
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    ds.SetBoardThickness(mm(1.6))
    ds.m_MinClearance = mm(0.2)
    ds.m_TrackMinWidth = mm(0.2)
    ds.m_ViasMinSize = mm(0.45)
    ds.m_MinThroughDrill = mm(0.3)
    ds.m_CopperEdgeClearance = mm(0.5)

    # Create nets
    net_names = [
        "AC_L", "AC_N",
        "+5V", "+3V3", "TFT_VCC", "GND",
        "UART1_RX", "UART1_TX",
        "DIM_ZC", "DIM_PSM",
        "TFT_SCL", "TFT_SDA", "TFT_DC", "TFT_CS", "TFT_RST",
        "SPARE_IO14", "SPARE_IO23",
    ]
    nets: dict[str, pcbnew.NETINFO_ITEM] = {}
    for name in net_names:
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        nets[name] = ni

    # Netclasses
    ncs = ds.m_NetSettings
    nc_pwr = pcbnew.NETCLASS("Power")
    nc_pwr.SetTrackWidth(mm(0.8))
    nc_pwr.SetClearance(mm(0.25))
    nc_pwr.SetViaDiameter(mm(0.8))
    nc_pwr.SetViaDrill(mm(0.4))
    ncs.SetNetclass("Power", nc_pwr)

    nc_ac = pcbnew.NETCLASS("Mains230V")
    nc_ac.SetTrackWidth(mm(2.0))
    nc_ac.SetClearance(mm(2.0))
    nc_ac.SetViaDiameter(mm(1.0))
    nc_ac.SetViaDrill(mm(0.5))
    ncs.SetNetclass("Mains230V", nc_ac)

    for nm in ("AC_L", "AC_N"):
        ncs.SetNetclassPatternAssignment(nm, "Mains230V")
    for nm in ("+5V", "+3V3", "TFT_VCC", "GND"):
        ncs.SetNetclassPatternAssignment(nm, "Power")

    # Board outline + milled isolation slots
    add_rounded_board_outline(board, 100.0, 80.0, 2.0)
    add_milled_l_slot(board)

    # Copper-free keepout zones:
    # 1) Entire 230V AC corner (no copper pour on either layer!)
    add_keepout_zone(
        board,
        [(0.0, 40.0), (38.0, 40.0), (38.0, 80.0), (0.0, 80.0)],
        [pcbnew.F_Cu, pcbnew.B_Cu],
        "AC_Isolation_Keepout",
    )
    # 2) XIAO nRF52840 2.4 GHz RF antenna keepout (top center)
    add_keepout_zone(
        board,
        [(41.0, 0.0), (62.2, 0.0), (62.2, 16.5), (41.0, 16.5)],
        [pcbnew.F_Cu, pcbnew.B_Cu],
        "XIAO_RF_Keepout",
    )
    # 3) ESP32-C6 PCB antenna keepout (top right)
    add_keepout_zone(
        board,
        [(68.5, 0.0), (97.5, 0.0), (97.5, 16.5), (68.5, 16.5)],
        [pcbnew.F_Cu, pcbnew.B_Cu],
        "ESP32C6_RF_Keepout",
    )

    # Mounting holes (4x M3 nylon standoffs)
    for i, (hx, hy) in enumerate([(5.0, 5.0), (95.0, 5.0), (5.0, 75.0), (95.0, 75.0)], start=1):
        load_fp(
            board, "MountingHole.pretty", "MountingHole_3.2mm_M3",
            f"H{i}", "M3", hx, hy, hide_ref=True,
        )

    # Load components using official KiCad 10 footprints
    ps1 = load_fp(
        board, "Converter_ACDC.pretty", "Converter_ACDC_MeanWell_IRM-05-xx_THT",
        "PS1", "IRM-05-5", 15.0, 60.5, rot_deg=90.0,
        ref_offset=(1.5, -18.0), ref_size=1.1, dnp=True,
    )
    assign_pad_nets(ps1, nets, {"1": "AC_N", "2": "AC_L", "3": "GND", "4": "+5V"})

    # 2-pin 5.08mm screw terminal for 230V AC input (wire entry facing bottom edge)
    j_ac = load_fp(
        board, "TerminalBlock_Phoenix.pretty", "TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
        "J_AC", "AC_IN_230V", 22.8, 72.5, rot_deg=180.0,
        ref_offset=(-2.5, -6.4), ref_size=0.9,
    )
    assign_pad_nets(j_ac, nets, {"1": "AC_L", "2": "AC_N"})

    # Decoupling caps on +5V rail near IRM-05-5 DC output
    c1 = load_fp(
        board, "Capacitor_SMD.pretty", "CP_Elec_6.3x5.4",
        "C1", "100uF_16V", 22.5, 11.5, rot_deg=0.0,
        ref_offset=(0.0, -4.4), ref_size=0.9,
    )
    assign_pad_nets(c1, nets, {"1": "+5V", "2": "GND"})

    c2 = load_fp(
        board, "Capacitor_SMD.pretty", "C_0805_2012Metric",
        "C2", "100nF_50V", 32.5, 11.5, rot_deg=0.0,
        ref_offset=(0.0, -2.0), ref_size=0.9,
    )
    assign_pad_nets(c2, nets, {"1": "+5V", "2": "GND"})

    # XIAO nRF52840 sockets (15.24 mm row spacing, USB-C/antenna UP)
    j_xiao_l = load_fp(
        board, "Connector_PinSocket_2.54mm.pretty", "PinSocket_1x07_P2.54mm_Vertical",
        "J_XIAO_L", "XIAO_L", 44.0, 18.0, rot_deg=0.0,
        ref_offset=(0.0, 18.2), ref_size=0.8,
    )
    assign_pad_nets(j_xiao_l, nets, {"7": "UART1_RX"})

    j_xiao_r = load_fp(
        board, "Connector_PinSocket_2.54mm.pretty", "PinSocket_1x07_P2.54mm_Vertical",
        "J_XIAO_R", "XIAO_R", 59.24, 18.0, rot_deg=0.0,
        ref_offset=(0.0, 18.2), ref_size=0.8,
    )
    # Pin 3 is XIAO 3V3 -> intentionally UNCONNECTED (never fight ESP32-C6 3V3 LDO!)
    assign_pad_nets(j_xiao_r, nets, {"1": "+5V", "2": "GND", "7": "UART1_TX"})

    # ESP32-C6-DevKitM-1 sockets (22.86 mm row spacing, antenna UP)
    j_esp_l = load_fp(
        board, "Connector_PinSocket_2.54mm.pretty", "PinSocket_1x15_P2.54mm_Vertical",
        "J_ESP_L", "ESP32_J1", 71.5, 18.0, rot_deg=0.0,
        ref_offset=(0.0, 38.0), ref_size=0.8,
    )
    assign_pad_nets(
        j_esp_l, nets,
        {
            "1": "+3V3",
            "3": "UART1_RX",
            "4": "UART1_TX",
            "10": "DIM_ZC",
            "11": "DIM_PSM",
            "12": "SPARE_IO14",
            "13": "GND",
            "14": "+5V",
            "15": "GND",
        },
    )

    j_esp_r = load_fp(
        board, "Connector_PinSocket_2.54mm.pretty", "PinSocket_1x15_P2.54mm_Vertical",
        "J_ESP_R", "ESP32_J3", 94.36, 18.0, rot_deg=0.0,
        ref_offset=(0.0, 38.0), ref_size=0.8,
    )
    assign_pad_nets(
        j_esp_r, nets,
        {
            "1": "GND",
            "4": "SPARE_IO23",
            "5": "TFT_RST",
            "6": "TFT_CS",
            "7": "TFT_DC",
            "8": "TFT_SDA",
            "9": "TFT_SCL",
            "12": "GND",
        },
    )

    # Unpopulated spare breakout pads (GPIO23, GPIO14, 3V3, GND)
    j_spare = load_fp(
        board, "Connector_PinSocket_2.54mm.pretty", "PinSocket_1x04_P2.54mm_Vertical",
        "J_SPARE", "SPARE_GPIO", 46.0, 46.0, rot_deg=90.0,
        ref_offset=(3.8, -2.5), ref_size=0.8, dnp=True,
    )
    assign_pad_nets(j_spare, nets, {"1": "SPARE_IO23", "2": "SPARE_IO14", "3": "+3V3", "4": "GND"})

    # Keyed JST-XH 4-pin Dimmer logic header
    j_dim = load_fp(
        board, "Connector_JST.pretty", "JST_XH_B4B-XH-A_1x04_P2.50mm_Vertical",
        "J_DIMMER", "DIMMER", 46.0, 71.0, rot_deg=0.0,
        ref_offset=(3.75, -4.4), ref_size=0.9,
    )
    assign_pad_nets(j_dim, nets, {"1": "+3V3", "2": "GND", "3": "DIM_ZC", "4": "DIM_PSM"})

    # Keyed JST-XH 7-pin GC9A01 TFT lid cable header
    j_tft = load_fp(
        board, "Connector_JST.pretty", "JST_XH_B7B-XH-A_1x07_P2.50mm_Vertical",
        "J_TFT", "GC9A01_TFT", 70.0, 71.0, rot_deg=0.0,
        ref_offset=(7.5, -4.4), ref_size=0.9,
    )
    assign_pad_nets(
        j_tft, nets,
        {
            "1": "TFT_VCC",
            "2": "GND",
            "3": "TFT_SCL",
            "4": "TFT_SDA",
            "5": "TFT_DC",
            "6": "TFT_CS",
            "7": "TFT_RST",
        },
    )

    # 3-pad solder jumper for TFT VCC (1=3V3 pre-bridged to 2=TFT_VCC, 3=+5V optional)
    jp_tft = load_fp(
        board, "Jumper.pretty", "SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm",
        "JP_TFT_VCC", "3V3_5V", 64.0, 62.0, rot_deg=0.0,
        ref_offset=(0.0, -3.2), ref_size=0.8,
    )
    assign_pad_nets(jp_tft, nets, {"1": "+3V3", "2": "TFT_VCC", "3": "+5V"})

    # ==================== ROUTING ====================
    F = pcbnew.F_Cu
    B = pcbnew.B_Cu

    # AC Mains 230V (2.0 mm wide, F.Cu, strictly inside AC zone!)
    add_track(board, nets["AC_N"], F, 2.0, [pad_pos(j_ac, "2"), (17.72, 66.0), (15.0, 63.28), pad_pos(ps1, "1")])
    add_track(board, nets["AC_L"], F, 2.0, [pad_pos(j_ac, "1"), (22.8, 66.0), (25.75, 63.05), pad_pos(ps1, "2")])

    # +5V DC rail (0.8 mm wide, F.Cu — routed ABOVE C1/C2 at y=7.5 to avoid GND pads!)
    p_ps5v = pad_pos(ps1, "4")
    p_c1p = pad_pos(c1, "1")
    p_c2p = pad_pos(c2, "1")
    p_xr1 = pad_pos(j_xiao_r, "1")
    p_el14 = pad_pos(j_esp_l, "14")
    p_jp3 = pad_pos(jp_tft, "3")
    add_track(board, nets["+5V"], F, 0.8, [p_ps5v, (17.75, 11.5), p_c1p, (19.7, 7.5), (31.55, 7.5), p_c2p])
    add_track(board, nets["+5V"], F, 0.8, [(31.55, 7.5), (36.5, 7.5), (36.5, 38.0), (65.0, 38.0), (65.0, 18.0), p_xr1])
    # Branch +5V to ESP32-C6 J1-14 and JP_TFT_VCC pad 3
    add_track(board, nets["+5V"], F, 0.8, [(65.0, 38.0), (65.0, 51.02), p_el14])
    add_track(board, nets["+5V"], F, 0.6, [(65.0, 51.02), (65.3, 51.32), (65.3, 62.0), p_jp3])

    # +3V3 rail (0.6 mm wide): B.Cu vertical trunk x=68.4, F.Cu distribution below y=56.5
    p_el1 = pad_pos(j_esp_l, "1")
    p_dim1 = pad_pos(j_dim, "1")
    p_sp3 = pad_pos(j_spare, "3")
    p_jp1 = pad_pos(jp_tft, "1")
    add_track(board, nets["+3V3"], B, 0.6, [p_el1, (68.4, 18.0), (68.4, 56.5), (62.7, 56.5)])
    add_via(board, nets["+3V3"], 62.7, 56.5)
    add_track(board, nets["+3V3"], F, 0.6, [(62.7, 56.5), p_jp1])
    add_track(board, nets["+3V3"], F, 0.6, [(62.7, 56.5), (46.0, 56.5), p_dim1])
    add_track(board, nets["+3V3"], F, 0.6, [(51.08, 56.5), p_sp3])

    # TFT_VCC (0.6 mm wide, F.Cu)
    p_jp2 = pad_pos(jp_tft, "2")
    p_tft1 = pad_pos(j_tft, "1")
    add_track(board, nets["TFT_VCC"], F, 0.6, [p_jp2, (64.0, 65.0), (70.0, 65.0), p_tft1])

    # UART1_RX: XIAO D6 (L-7) -> ESP32-C6 J1-3 (clean highway spacing!)
    p_xl7 = pad_pos(j_xiao_l, "7")
    p_el3 = pad_pos(j_esp_l, "3")
    add_track(board, nets["UART1_RX"], F, 0.3, [p_xl7, (44.0, 36.2), (63.2, 36.2), (63.2, 23.08)])
    add_via(board, nets["UART1_RX"], 63.2, 23.08)
    add_track(board, nets["UART1_RX"], B, 0.3, [(63.2, 23.08), (66.8, 23.08)])
    add_via(board, nets["UART1_RX"], 66.8, 23.08)
    add_track(board, nets["UART1_RX"], F, 0.3, [(66.8, 23.08), p_el3])

    # UART1_TX: XIAO D7 (R-7) -> ESP32-C6 J1-4 (well separated from UART1_RX & XIAO_R pads)
    p_xr7 = pad_pos(j_xiao_r, "7")
    p_el4 = pad_pos(j_esp_l, "4")
    add_track(board, nets["UART1_TX"], F, 0.3, [p_xr7, (61.8, 33.24), (61.8, 25.62)])
    add_via(board, nets["UART1_TX"], 61.8, 25.62)
    add_track(board, nets["UART1_TX"], B, 0.3, [(61.8, 25.62), (66.8, 25.62)])
    add_via(board, nets["UART1_TX"], 66.8, 25.62)
    add_track(board, nets["UART1_TX"], F, 0.3, [(66.8, 25.62), p_el4])

    # DIM_ZC: ESP32-C6 J1-10 (GPIO6) -> J_DIMMER-3 (separate B.Cu X lane = 59.5!)
    p_el10 = pad_pos(j_esp_l, "10")
    p_dim3 = pad_pos(j_dim, "3")
    add_track(board, nets["DIM_ZC"], F, 0.3, [p_el10, (66.8, 40.86)])
    add_via(board, nets["DIM_ZC"], 66.8, 40.86)
    add_track(board, nets["DIM_ZC"], B, 0.3, [(66.8, 40.86), (59.5, 40.86), (59.5, 59.5), (51.0, 59.5), p_dim3])

    # DIM_PSM: ESP32-C6 J1-11 (GPIO7) -> J_DIMMER-4 (separate B.Cu X lane = 61.2!)
    p_el11 = pad_pos(j_esp_l, "11")
    p_dim4 = pad_pos(j_dim, "4")
    add_track(board, nets["DIM_PSM"], F, 0.3, [p_el11, (66.8, 43.40)])
    add_via(board, nets["DIM_PSM"], 66.8, 43.40)
    add_track(board, nets["DIM_PSM"], B, 0.3, [(66.8, 43.40), (61.2, 43.40), (61.2, 61.5), (53.5, 61.5), p_dim4])

    # TFT SPI2 bundle: horizontal legs on B.Cu, vertical drops on F.Cu (ZERO crossings!)
    tft_pairs = [
        ("TFT_SCL", "9", "3", 75.0),
        ("TFT_SDA", "8", "4", 77.5),
        ("TFT_DC", "7", "5", 80.0),
        ("TFT_CS", "6", "6", 82.5),
        ("TFT_RST", "5", "7", 85.0),
    ]
    for net_name, esp_pin, tft_pin, tx in tft_pairs:
        pe = pad_pos(j_esp_r, esp_pin)
        pt = pad_pos(j_tft, tft_pin)
        add_track(board, nets[net_name], B, 0.3, [pe, (tx, pe[1])])
        add_via(board, nets[net_name], tx, pe[1])
        add_track(board, nets[net_name], F, 0.3, [(tx, pe[1]), pt])

    # SPARE_IO14: ESP32-C6 J1-12 -> J_SPARE-2 (hops over DIM_ZC/DIM_PSM on F.Cu between x=63.2 and x=57.0!)
    p_el12 = pad_pos(j_esp_l, "12")
    p_sp2 = pad_pos(j_spare, "2")
    add_track(board, nets["SPARE_IO14"], F, 0.3, [p_el12, (66.8, 45.94)])
    add_via(board, nets["SPARE_IO14"], 66.8, 45.94)
    add_track(board, nets["SPARE_IO14"], B, 0.3, [(66.8, 45.94), (63.2, 45.94)])
    add_via(board, nets["SPARE_IO14"], 63.2, 45.94)
    add_track(board, nets["SPARE_IO14"], F, 0.3, [(63.2, 45.94), (56.5, 45.94)])
    add_via(board, nets["SPARE_IO14"], 56.5, 45.94)
    add_track(board, nets["SPARE_IO14"], B, 0.3, [(56.5, 45.94), (56.5, 50.8), (48.54, 50.8), p_sp2])

    # SPARE_IO23: ESP32-C6 J3-4 -> J_SPARE-1 (crosses ESP_L on F.Cu at y=39.59 between pin 9 & 10)
    p_er4 = pad_pos(j_esp_r, "4")
    p_sp1 = pad_pos(j_spare, "1")
    add_track(board, nets["SPARE_IO23"], F, 0.3, [p_er4, (73.8, 25.62), (73.8, 39.59), (66.8, 39.59)])
    add_via(board, nets["SPARE_IO23"], 66.8, 39.59)
    add_track(board, nets["SPARE_IO23"], B, 0.3, [(66.8, 39.59), (43.2, 39.59), (43.2, 46.0), p_sp1])

    # Explicit GND stitching vias for SMD decoupling caps (C1, C2) & J_ESP_L-13 -> B.Cu GND plane
    for fp_cap, pnum in [(c1, "2"), (c2, "2")]:
        cx, cy = pad_pos(fp_cap, pnum)
        vy = cy + 2.5
        add_track(board, nets["GND"], F, 0.8, [(cx, cy), (cx, vy)])
        add_via(board, nets["GND"], cx, vy, dia_mm=0.9, drill_mm=0.45)
    p_el13 = pad_pos(j_esp_l, "13")
    add_track(board, nets["GND"], F, 0.6, [p_el13, (p_el13[0] + 2.5, p_el13[1])])
    add_via(board, nets["GND"], p_el13[0] + 2.5, p_el13[1], dia_mm=0.9, drill_mm=0.45)
    # Connect J_SPARE-4 GND pad straight into B.Cu GND plane past SPARE_IO14 trace
    p_sp4 = pad_pos(j_spare, "4")
    add_track(board, nets["GND"], F, 0.6, [p_sp4, (p_sp4[0], p_sp4[1] - 3.2)])
    add_via(board, nets["GND"], p_sp4[0], p_sp4[1] - 3.2, dia_mm=0.9, drill_mm=0.45)

    # GND copper plane on B.Cu across DC zone (keepout zones carve AC corner + both RF antennas)
    gnd_zone = pcbnew.ZONE(board)
    gnd_zone.SetLayer(B)
    gnd_zone.SetNet(nets["GND"])
    gnd_zone.SetZoneName("DC_GND_B")
    gnd_zone.SetMinThickness(mm(0.25))
    gnd_zone.SetLocalClearance(mm(0.35))
    gnd_zone.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    gnd_zone.SetThermalReliefGap(mm(0.4))
    gnd_zone.SetThermalReliefSpokeWidth(mm(0.4))
    ol = gnd_zone.Outline()
    ol.NewOutline()
    for x, y in [(0.6, 0.6), (99.4, 0.6), (99.4, 79.4), (0.6, 79.4)]:
        ol.Append(mm(x), mm(y))
    board.Add(gnd_zone)

    # ==================== SILKSCREEN LABELS & SAFETY WARNINGS ====================
    add_silk_text(board, "230V AC!", 11.2, 50.2, size_mm=1.5, thick_mm=0.25)
    add_silk_text(board, "HAZARD", 11.2, 52.8, size_mm=1.0, thick_mm=0.18)
    add_silk_text(board, "N", 10.5, 60.5, size_mm=1.0, thick_mm=0.18)
    add_silk_text(board, "L", 28.0, 57.5, size_mm=1.0, thick_mm=0.18)
    add_silk_text(board, "L", 28.0, 72.5, size_mm=0.9, thick_mm=0.16)
    add_silk_text(board, "N", 12.2, 72.5, size_mm=0.9, thick_mm=0.16)

    # IRM-05-5 DC labels (verify against module case markings before soldering!)
    add_silk_text(board, "+5V", 17.75, 25.4, size_mm=0.9, thick_mm=0.16)
    add_silk_text(board, "GND", 25.75, 25.4, size_mm=0.9, thick_mm=0.16)

    # RF keepout reminders
    add_silk_text(board, "XIAO ANT UP", 51.6, 4.0, size_mm=0.9, thick_mm=0.15)
    add_silk_text(board, "C6 ANT UP", 83.0, 4.0, size_mm=0.9, thick_mm=0.15)
    add_silk_text(board, "USB-C", 51.6, 13.0, size_mm=0.85, thick_mm=0.14)
    add_silk_text(board, "NO CU", 51.6, 8.5, size_mm=0.85, thick_mm=0.14)
    add_silk_text(board, "NO CU", 83.0, 8.5, size_mm=0.85, thick_mm=0.14)

    # Module labels & pin hints (all >= 0.8 mm for clean JLCPCB silkscreen!)
    add_silk_text(board, "XIAO nRF52840", 51.6, 26.8, size_mm=0.85, thick_mm=0.14)
    add_silk_text(board, "3V3 NC!", 54.5, 23.08, size_mm=0.8, thick_mm=0.14)
    add_silk_text(board, "ESP32-C6-DevKitM-1", 83.0, 21.0, size_mm=0.85, thick_mm=0.14)
    add_silk_text(board, "USB-C DOWN", 83.0, 50.0, size_mm=0.85, thick_mm=0.14)

    # Connector pinout legends
    add_silk_text(board, "3V G Z P", 49.75, 76.4, size_mm=0.85, thick_mm=0.14)
    add_silk_text(board, "V G CK DA D C R", 77.5, 76.4, size_mm=0.8, thick_mm=0.13)
    add_silk_text(board, "23 14 3V G", 49.8, 49.4, size_mm=0.8, thick_mm=0.14)
    add_silk_text(board, "3V 5V*", 64.0, 64.6, size_mm=0.8, thick_mm=0.14)

    # Board title & rev (clear of J_DIMMER ref label)
    add_silk_text(board, "opendraft-esp32 Rev 1.0", 51.0, 61.8, size_mm=0.85, thick_mm=0.15)
    add_silk_text(board, "B.Cu: 3.3V LOGIC ONLY! UNPLUG MAINS BEFORE USB-C/SWD", 66.0, 6.0, size_mm=0.95, thick_mm=0.16, layer=pcbnew.B_SilkS)

    # Refill GND zone cleanly using KiCad's native ZONE_FILLER
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())

    pcb_path = OUT_DIR / f"{PROJECT_NAME}.kicad_pcb"
    board.Save(str(pcb_path))

    # Collect placements for CPL
    placements: dict[str, tuple[str, str, str, float, float, float]] = {}
    for fp in board.GetFootprints():
        ref = fp.GetReference()
        pos = fp.GetPosition()
        placements[ref] = (
            fp.GetValue(),
            fp.GetFPID().GetLibItemName(),
            "Top",
            pcbnew.ToMM(pos.x),
            pcbnew.ToMM(pos.y),
            fp.GetOrientationDegrees() % 360.0,
        )
    return placements


def write_jlcpcb_fab_csvs(placements: dict[str, tuple[str, str, str, float, float, float]]) -> None:
    FAB_DIR.mkdir(parents=True, exist_ok=True)
    # Verified LCSC numbers for SMD caps, JST-XH headers & 5.08mm terminal.
    # Female 2.54mm socket headers (1x15, 1x07) vary in JLCPCB real-time stock, so we provide exact
    # specs & leave placeholders marked clearly for verification in JLCPCB's upload UI (see README).
    bom_rows = [
        ("100uF 16V SMD Elec", "C1", "CP_Elec_6.3x5.4", "C393789"),
        ("100nF 50V 0805 X7R", "C2", "C_0805_2012Metric", "C49678"),
        ("KF128-5.08-2P (300V AC)", "J_AC", "TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal", "C474952"),
        ("B4B-XH-A 4P 2.5mm Vert", "J_DIMMER", "JST_XH_B4B-XH-A_1x04_P2.50mm_Vertical", "C144395"),
        ("B7B-XH-A 7P 2.5mm Vert", "J_TFT", "JST_XH_B7B-XH-A_1x07_P2.50mm_Vertical", "C157916"),
        ("2.54mm 1x15 Female Socket (verify stock)", "J_ESP_L,J_ESP_R", "PinSocket_1x15_P2.54mm_Vertical", ""),
        ("2.54mm 1x07 Female Socket (verify stock)", "J_XIAO_L,J_XIAO_R", "PinSocket_1x07_P2.54mm_Vertical", ""),
        ("Mean Well IRM-05-5 (DNP - hand solder)", "PS1", "Converter_ACDC_MeanWell_IRM-05-xx_THT", ""),
    ]
    with (FAB_DIR / "bom_jlcpcb.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        w.writerows(bom_rows)

    # JLCPCB CPL (Mid Y is bottom-up, wait: JLCPCB accepts top-left flipped Y = 80 - y; document offset!)
    pcba_refs = ["C1", "C2", "J_AC", "J_DIMMER", "J_TFT", "J_ESP_L", "J_ESP_R", "J_XIAO_L", "J_XIAO_R"]
    with (FAB_DIR / "cpl_jlcpcb.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for ref in pcba_refs:
            _, _, layer, x, y, rot = placements[ref]
            w.writerow([ref, f"{x:.2f}mm", f"{80.0 - y:.2f}mm", layer, f"{rot:.0f}"])


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    write_project_file()
    write_schematic()
    placements = build_pcb()
    write_jlcpcb_fab_csvs(placements)
    print(f"Generated KiCad project and JLCPCB fab CSVs in {OUT_DIR}")


if __name__ == "__main__":
    main()
