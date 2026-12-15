"""Generate the FreeCAD enclosure and print-ready STL files in millimetres."""

import argparse
import math
import os
import tempfile
from pathlib import Path

import FreeCAD as App
import Mesh
import MeshPart
import Part


ROOT = Path(__file__).resolve().parent
LENGTH, WIDTH = 80.0, 28.0
WALL, FLOOR, ROOF = 2.2, 2.0, 2.0
SEAM = 15.8
BOARD_Z = 6.8
C3_PCB_THICKNESS = 1.01
WIRE_HEADROOM = 14.0
ROOF_UNDERSIDE = BOARD_Z + C3_PCB_THICKNESS + WIRE_HEADROOM
HEIGHT = ROOF_UNDERSIDE + ROOF
C3_LENGTH, C3_WIDTH = 22.8, 18.0
C3_X, C3_Y = 3.65, (WIDTH - C3_WIDTH) / 2
C3_FIT_LENGTH, C3_FIT_WIDTH = 22.7, 17.8
C3_FIT_X = C3_X + (C3_LENGTH - C3_FIT_LENGTH) / 2
C3_FIT_Y = (WIDTH - C3_FIT_WIDTH) / 2
RADIO_LENGTH, RADIO_WIDTH, RADIO_PCB_THICKNESS = 19.6, 17.0, 0.6
BOARD_GAP = 5.0
RADIO_X = C3_FIT_X + C3_FIT_LENGTH + BOARD_GAP
RADIO_Y = (WIDTH - RADIO_WIDTH) / 2
POST_PROFILE_GAP = 0.1
POST_SETBACK, POST_DROP = 0.20, 0.30
COIL_LENGTH, COIL_DIAMETER = 20.0, 8.0
USB_Y = C3_Y + 8.75
USB_Z = BOARD_Z + 2.13
USB_WIDTH, USB_HEIGHT = 11.6, 6.0
CORNER_RADIUS = 3.4
PERIMETER_CHAMFER, USB_CHAMFER = 0.8, 1.0
WALL_FLOOR_FILLET, PLATFORM_FILLET = 2.0, 1.2
POST_ROOT_FILLET, LID_ROOT_FILLET = 1.45, 1.10
LID_WALL_FILLET = 2.0
CATCH_SETBACK = POST_SETBACK + 0.10
CATCH_STEM, CATCH_ROOT = 1.20, 1.75
CATCH_LIP_OVERLAP, CATCH_LIP_ANGLE = 0.70, 45.0
CATCH_EDGE_GAP, CATCH_NOSE_HEIGHT = 0.03, 0.19
SEAM_RISE, SEAM_CLEARANCE, SEAM_HEADROOM = 0.65, 0.25, 0.15
SEAM_LOWER_INSET, SEAM_UPPER_INSET = 0.95, 1.55
SNAP_WIDTH, SNAP_OVERLAP, SNAP_RELEASE_ANGLE = 10.4, 0.85, 15
SIDE_SNAPS = (9.0, 57.0)
LABEL_TEXT, LABEL_SIZE, LABEL_DEPTH = "Žaluzije", 8.0, 0.6
SUBTITLE_TEXT, SUBTITLE_SIZE, SUBTITLE_DEPTH = "ESP32-C3 + CC1101 - USB, WiFi", 3.6, 0.4
LABEL_LINE_GAP = 1.8
REFERENCES = ROOT / "external_models"
SUPERMINI_STEP = REFERENCES / "esp32 c3 supermini.step"
CC1101_STEP = REFERENCES / "module-cc1101-1.snapshot.3" / "module_CC1101_t.step"
V = App.Vector


def box(x, y, z, dx, dy, dz):
    return Part.makeBox(dx, dy, dz, V(x, y, z))


def rounded_box(x, y, z, dx, dy, height, radius):
    solid = box(x, y, z, dx, dy, height)
    vertical_edges = [edge for edge in solid.Edges if edge.BoundBox.ZLength > 0]
    return solid.makeFillet(radius, vertical_edges)


def edges_at_z(shape, z):
    return [edge for edge in shape.Edges
            if abs(edge.BoundBox.ZMin - z) < 1e-6 and abs(edge.BoundBox.ZMax - z) < 1e-6]


def perimeter_loft(profiles):
    wires = []
    for z, inset in profiles:
        profile = rounded_box(inset, inset, z, LENGTH - 2 * inset,
                              WIDTH - 2 * inset, 1, max(0.25, CORNER_RADIUS - inset))
        floor = next(face for face in profile.Faces if abs(face.BoundBox.ZMax - z) < 1e-6)
        wires.append(floor.OuterWire)
    return Part.makeLoft(wires, True, True)


def stepped_seam(clearance=0, headroom=0):
    lower = SEAM_LOWER_INSET - clearance
    upper = SEAM_UPPER_INSET - clearance
    profiles = [(SEAM - 0.2, lower), (SEAM, lower), (SEAM + SEAM_RISE, upper)]
    if headroom:
        profiles.append((SEAM + SEAM_RISE + headroom, upper))
    # Break the matching rim and recess around the four side latch stations.
    bottom, top = profiles[0][0] - 0.1, profiles[-1][0] + 0.1
    reliefs = side_latch_features([
        (-0.1, bottom), (WALL + 0.2, bottom), (WALL + 0.2, top), (-0.1, top),
    ], side_margin=1.0)
    return perimeter_loft(profiles).cut(reliefs)


def yz_prism(x, length, points):
    vertices = [V(x, y, z) for y, z in points]
    return Part.Face(Part.makePolygon(vertices + vertices[:1])).extrude(V(length, 0, 0))


def opposite_wall(solid):
    return solid.mirror(V(0, WIDTH / 2, 0), V(0, 1, 0))


def turned_prism(x, y, width, points, angle):
    solid = yz_prism(0, width, points)
    solid.rotate(V(0, 0, 0), V(0, 0, 1), angle)
    solid.translate(V(x, y, 0))
    return solid


def side_latch_features(profile, side_margin=0):
    width = SNAP_WIDTH + 2 * side_margin
    features = []
    for x in SIDE_SNAPS:
        feature = yz_prism(x - side_margin, width, profile)
        features.extend((feature, opposite_wall(feature)))
    return features


def snap_shoulders():
    inner = 2.65
    tip = WALL - SNAP_OVERLAP
    nose_z = 11.1
    slope = math.tan(math.radians(SNAP_RELEASE_ANGLE))
    return inner, tip, nose_z, slope


def latch_pockets():
    _, tip, nose_z, slope = snap_shoulders()
    back = 1.07
    clearance_z = 0.15
    return side_latch_features([
        (back, 10.36),
        (back, nose_z + (back - tip) * slope + clearance_z),
        (WALL + 0.18, nose_z + (WALL + 0.18 - tip) * slope + clearance_z),
        (WALL + 0.18, 9.50),
    ], side_margin=0.35)


def usb_opening():
    # Clipped upper corners shorten the one bridge across the opening.
    left, right = USB_Y - USB_WIDTH / 2, USB_Y + USB_WIDTH / 2
    bottom, top = USB_Z - USB_HEIGHT / 2, USB_Z + USB_HEIGHT / 2
    chamfer = 0.8
    return yz_prism(-1, WALL + 2, [
        (left, bottom + chamfer), (left + chamfer, bottom),
        (right - chamfer, bottom), (right, bottom + chamfer),
        (right, top - chamfer), (right - chamfer, top),
        (left + chamfer, top), (left, top - chamfer),
    ])


def tape_platform(x, length):
    return rounded_box(x + 2.4, WIDTH / 2 - 4.5, FLOOR - 0.1,
                       length - 4.8, 9.0, BOARD_Z - FLOOR + 0.1, 0.8)


def pcb_catch_profile(thickness, travel=0):
    seat = BOARD_Z + thickness - POST_DROP
    gap = POST_PROFILE_GAP
    slope = math.tan(math.radians(CATCH_LIP_ANGLE))
    edge_z = seat + CATCH_EDGE_GAP
    bearing_z = edge_z - gap * slope
    lip_z = edge_z + CATCH_LIP_OVERLAP * slope
    nose_top = lip_z + CATCH_NOSE_HEIGHT
    head_top = nose_top + (gap + CATCH_LIP_OVERLAP) * slope
    flex_root = FLOOR + 2.65
    profile = [
        (gap, FLOOR - 0.1), (gap, bearing_z), (-CATCH_LIP_OVERLAP, lip_z),
        (-CATCH_LIP_OVERLAP, nose_top), (gap, head_top), (gap + CATCH_STEM, head_top),
        (gap + CATCH_STEM, bearing_z), (gap + CATCH_STEM, flex_root),
        (gap + CATCH_ROOT, FLOOR + 1.50), (gap + CATCH_ROOT, FLOOR - 0.1),
    ]
    # For clearance checks only, keep the root fixed and move the catch head
    # outward. The linear stem displacement is a geometric check of travel.
    flex_span = bearing_z - flex_root
    return [(distance + CATCH_SETBACK + travel * min(1.0, max(0.0, (z - flex_root) / flex_span)), z)
            for distance, z in profile]


def pcb_catches(travel=0):
    esp = pcb_catch_profile(C3_PCB_THICKNESS, travel)
    radio = pcb_catch_profile(RADIO_PCB_THICKNESS, travel)
    esp_rear = C3_FIT_X + C3_FIT_LENGTH
    esp_left = WIDTH - C3_FIT_Y
    # STEP pin spans in case coordinates. The second front pad starts at
    # X=7.13; the second-to-last rear pad starts at X=19.83.
    rear_left = turned_prism(19.83, esp_left, esp_rear - 19.83, esp, 0)
    catches = [
        turned_prism(C3_FIT_X, esp_left, 5.79 - C3_FIT_X, esp, 0),
        rear_left, opposite_wall(rear_left),
        turned_prism(esp_rear, 10.1, 4.0, esp, -90),
        turned_prism(esp_rear, 21.9, 4.0, esp, -90),
    ]
    for offset in (2.35, 13.80):
        side = turned_prism(RADIO_X + offset, WIDTH - RADIO_Y, 3.6, radio, 0)
        catches.extend((side, opposite_wall(side)))
    radio_rear = RADIO_X + RADIO_LENGTH
    for y in (RADIO_Y + 3.5, WIDTH - RADIO_Y - 0.1):
        catches.append(turned_prism(radio_rear, y, 3.4, radio, -90))
    return catches


def filleted_post(post, radius, mount_z=FLOOR):
    # Form the fillet on a temporary mounting plane so nearby walls and posts
    # cannot truncate its perimeter. The patch itself stays out of the result.
    b = post.BoundBox
    margin = radius + 0.5
    x, y = b.XMin - margin, b.YMin - margin
    dx, dy = b.XLength + 2 * margin, b.YLength + 2 * margin
    patch = box(x, y, mount_z - 0.6, dx, dy, 0.6)
    supported = patch.fuse(post).removeSplitter()
    roots = [edge for edge in edges_at_z(supported, mount_z)
             if edge.BoundBox.XMin >= b.XMin - 1e-6 and edge.BoundBox.XMax <= b.XMax + 1e-6
             and edge.BoundBox.YMin >= b.YMin - 1e-6 and edge.BoundBox.YMax <= b.YMax + 1e-6]
    reinforced = supported.makeFillet(radius, roots)
    above_mount = reinforced.common(box(x, y, mount_z, dx, dy, b.ZLength + 0.5))
    return post.fuse(above_mount).removeSplitter()


def make_base(catch_travel=0):
    outside = rounded_box(0, 0, 0, LENGTH, WIDTH, SEAM, CORNER_RADIUS)
    outside = outside.makeChamfer(PERIMETER_CHAMFER, edges_at_z(outside, 0))
    cavity = rounded_box(WALL, WALL, FLOOR, LENGTH - 2 * WALL, WIDTH - 2 * WALL,
                         SEAM - FLOOR + 1, CORNER_RADIUS - WALL)
    pry_recess = rounded_box(LENGTH - 1.45, WIDTH / 2 - 4.5, SEAM - 1.2,
                             2.45, 9.0, 2.2, 0.5)
    tray = outside.fuse(stepped_seam()).cut(cavity).removeSplitter()
    tray = tray.makeFillet(WALL_FLOOR_FILLET, edges_at_z(tray, FLOOR))
    tray = tray.cut([usb_opening(), pry_recess] + latch_pockets())
    port_rim = [edge for edge in tray.Edges if abs(edge.BoundBox.XMin) < 1e-6
                and abs(edge.BoundBox.XMax) < 1e-6
                and edge.BoundBox.ZMin >= USB_Z - USB_HEIGHT / 2 - 1e-6
                and edge.BoundBox.ZMax <= USB_Z + USB_HEIGHT / 2 + 1e-6]
    tray = tray.makeChamfer(USB_CHAMFER, port_rim)
    front_stop_depth = C3_FIT_X - POST_PROFILE_GAP - (WALL - 0.1) + 0.20
    front_stop_top = max(z for _, z in pcb_catch_profile(C3_PCB_THICKNESS))
    front_stop = box(WALL - 0.1 - POST_SETBACK, C3_Y - 0.05, FLOOR - 0.1, front_stop_depth, 2.2,
                     front_stop_top - (FLOOR - 0.1))
    side_guide_width = 1.20
    side_guide = box(C3_FIT_X, C3_FIT_Y - POST_PROFILE_GAP - CATCH_SETBACK - side_guide_width,
                     FLOOR - 0.1, 5.79 - C3_FIT_X, side_guide_width,
                     front_stop_top - (FLOOR - 0.1))
    stops = [front_stop, opposite_wall(front_stop), side_guide]
    signal_stop_x = RADIO_X - POST_PROFILE_GAP - POST_SETBACK - 1.55
    signal_stop_top = max(z for _, z in pcb_catch_profile(RADIO_PCB_THICKNESS))
    # Keep the blocks solid and clear the STEP pads, which project 0.05 mm.
    signal_stop_face = RADIO_X - 0.06
    signal_stop = box(signal_stop_x, RADIO_Y - 1.10, FLOOR - 0.1,
                      signal_stop_face - signal_stop_x, 3.65,
                      signal_stop_top - (FLOOR - 0.1))
    lead_in = [edge for edge in edges_at_z(signal_stop, signal_stop_top)
               if abs(edge.BoundBox.XMin - signal_stop_face) < 1e-6]
    signal_stop = signal_stop.makeChamfer(0.20, lead_in)
    stops.extend((signal_stop, opposite_wall(signal_stop)))
    platforms = [tape_platform(C3_FIT_X, C3_FIT_LENGTH), tape_platform(RADIO_X, RADIO_LENGTH)]
    features = [filleted_post(platform, PLATFORM_FILLET) for platform in platforms]
    features += [filleted_post(post, POST_ROOT_FILLET) for post in stops + pcb_catches(catch_travel)]
    return tray.fuse(features).removeSplitter()


def label_line(text, font, size):
    letters = Part.makeWireString(text, str(font), size, 0)
    if text == LABEL_TEXT and (len(letters) != len(text) or len(letters[0]) != 2):
        raise ValueError(f"{font} must provide the full label, including the caron")
    outlines = [wire for letter in letters for wire in letter]
    face = Part.makeFace(outlines, "Part::FaceMakerBullseye")
    bounds = face.BoundBox
    face.translate(V((LENGTH - bounds.XMin - bounds.XMax) / 2, 0, 0))
    return face


def lid_label(font):
    title = label_line(LABEL_TEXT, font, LABEL_SIZE)
    subtitle = label_line(SUBTITLE_TEXT, font, SUBTITLE_SIZE)
    title.translate(V(0, subtitle.BoundBox.YMax - title.BoundBox.YMin + LABEL_LINE_GAP, 0))

    # Balance the visible letter area so the two lines read as one centred label.
    faces = title.Faces + subtitle.Faces
    total_area = sum(face.Area for face in faces)
    center_y = sum(face.Area * face.CenterOfMass.y for face in faces) / total_area
    cutters = []
    for line, depth in ((title, LABEL_DEPTH), (subtitle, SUBTITLE_DEPTH)):
        line.translate(V(0, WIDTH / 2 - center_y, HEIGHT - depth))
        cutters.append(line.extrude(V(0, 0, depth + 0.1)))
    return Part.makeCompound(cutters)


def make_lid(font):
    outside = rounded_box(0, 0, SEAM, LENGTH, WIDTH, HEIGHT - SEAM, CORNER_RADIUS)
    outside = outside.makeChamfer(PERIMETER_CHAMFER, edges_at_z(outside, HEIGHT))
    cavity = rounded_box(WALL, WALL, SEAM - 1, LENGTH - 2 * WALL, WIDTH - 2 * WALL,
                         ROOF_UNDERSIDE - SEAM + 1, CORNER_RADIUS - WALL)
    cap = outside.cut(cavity)
    cap = cap.makeFillet(LID_WALL_FILLET, edges_at_z(cap, ROOF_UNDERSIDE))
    cap = cap.cut(lid_label(font))
    inner, tip, nose_z, slope = snap_shoulders()
    # The upper release face is shallower than the lead-in on its underside.
    # The leaf stays straight from the hook to its filleted roof junction.
    snaps = side_latch_features([
        (inner, ROOF_UNDERSIDE + 0.2),
        (inner, nose_z + (inner - tip) * slope), (tip, nose_z),
        (tip, 10.65), (2.90, 9.40), (4.15, 9.40), (4.15, ROOF_UNDERSIDE + 0.2),
    ])
    roof, normal = V(0, 0, ROOF_UNDERSIDE), V(0, 0, 1)
    # Form the latch fillets independently, then blend them into the wall fillet.
    reinforced = [filleted_post(snap.mirror(roof, normal), LID_ROOT_FILLET,
                                ROOF_UNDERSIDE).mirror(roof, normal) for snap in snaps]
    cap = cap.cut(stepped_seam(SEAM_CLEARANCE, SEAM_HEADROOM))
    return cap.fuse(reinforced).removeSplitter()


def check_solid(label, shape):
    if not shape.isValid() or len(shape.Solids) != 1 or not shape.isClosed():
        raise ValueError(f"{label} must be a single valid closed solid")


def check_clearance(label, feature, case):
    overlap = case.common(feature).Volume
    if overlap > 0.01:
        raise ValueError(f"{label} intersects the case by {overlap:.3f} mm³")


def corrected_radio_model(source, output=None):
    solids = Part.read(str(source)).Solids
    substrate = next(solid for solid in solids
                     if abs(solid.BoundBox.YLength - RADIO_WIDTH) < 1e-6
                     and abs(solid.BoundBox.ZMin) < 1e-6
                     and abs(solid.BoundBox.ZMax - RADIO_PCB_THICKNESS) < 1e-6)
    bounds = substrate.BoundBox
    extension = box(bounds.XMax, bounds.YMin, bounds.ZMin,
                    RADIO_LENGTH - bounds.XLength, RADIO_WIDTH, RADIO_PCB_THICKNESS)
    longer_board = substrate.fuse(extension).removeSplitter()
    check_solid("Corrected CC1101 substrate", longer_board)
    solids[solids.index(substrate)] = longer_board
    model = Part.makeCompound(solids)
    if output is not None:
        model.exportStep(str(output))
        model = Part.read(str(output))
    if (abs(model.BoundBox.XMax - (bounds.XMin + RADIO_LENGTH)) > 1e-5
            or abs(model.BoundBox.YLength - RADIO_WIDTH) > 1e-5):
        raise ValueError("Corrected CC1101 STEP has unexpected dimensions")
    return model


def imported_boards(export_radio=False):
    c3 = Part.read(str(SUPERMINI_STEP))
    c3.translate(V(C3_X, C3_Y, BOARD_Z))
    yield "SuperMini", c3
    output = REFERENCES / "cc1101-19.6mm.step" if export_radio else None
    radio = corrected_radio_model(CC1101_STEP, output)
    radio.translate(V(RADIO_X, RADIO_Y + RADIO_WIDTH, BOARD_Z))
    yield "CC1101", radio


def export_mesh(label, shape, destination):
    check_solid(label, shape)
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.035,
                                  AngularDeflection=0.12, Relative=False)
    mesh.write(str(destination))
    exported = Mesh.Mesh(str(destination))
    if not exported.isSolid() or exported.countComponents() != 1:
        raise ValueError(f"{destination.name} must be a single watertight mesh")
    bounds = exported.BoundBox
    if abs(bounds.ZMin) > 0.001 or abs(bounds.XMin) > 0.001 or abs(bounds.YMin) > 0.001:
        raise ValueError(f"{destination.name} must start at the origin")
    print(f"{label}: {bounds.XLength:.2f} × {bounds.YLength:.2f} × "
          f"{bounds.ZLength:.2f} mm; {exported.CountFacets} triangles")


def add_part(document, name, label, shape):
    feature = document.addObject("Part::Feature", name)
    feature.Label = label
    feature.Shape = shape
    return feature


def build(font, verify_step):
    base, lid = make_base(), make_lid(font)
    check_clearance("Closed lid", lid, base)
    case = Part.makeCompound([base, lid])
    coil = Part.makeCylinder(COIL_DIAMETER / 2, COIL_LENGTH,
                             V(RADIO_X + RADIO_LENGTH, 13.03, BOARD_Z + 1), V(1, 0, 0))
    wire_z = 9.8
    wires = box(C3_FIT_X + C3_FIT_LENGTH, 4.9, wire_z, BOARD_GAP, 18.2,
                ROOF_UNDERSIDE - wire_z)
    usb_plug = box(-12, USB_Y - 5.2, USB_Z - 2.45, 16.5, 10.4, 5.2)
    for label, feature in [("Coil envelope", coil), ("Wire space", wires),
                           ("USB-C plug envelope", usb_plug),
                           ("Full opening and USB-side guides", usb_opening())]:
        check_clearance(label, feature, case)
    boards = []
    if verify_step or (SUPERMINI_STEP.is_file() and CC1101_STEP.is_file()):
        boards = list(imported_boards(export_radio=verify_step))
        # Check the larger SuperMini STEP with the catch heads flexed outward
        # since it overhangs the measured board outline by 0.10 mm per side.
        seated_case = Part.makeCompound([make_base(catch_travel=0.12), lid])
        for label, model in boards:
            check_clearance(label, model, seated_case)
        if verify_step:
            taped_case = Part.makeCompound([make_base(catch_travel=0.37), lid])
            for label, model in boards:
                raised = model.copy()
                raised.translate(V(0, 0, 0.25))
                check_clearance(f"{label} with tape", raised, taped_case)
                print(f"{label}: STEP seats with simulated catch travel, with and without 0.25 mm tape")

    lid_print = lid.copy()
    lid_print.rotate(V(0, WIDTH / 2, HEIGHT / 2), V(1, 0, 0), 180)

    with tempfile.TemporaryDirectory(dir=ROOT) as output:
        staging = Path(output)
        export_mesh("Base", base, staging / "base.stl")
        export_mesh("Lid", lid_print, staging / "lid.stl")
        document = App.newDocument("SuperMiniEnclosure")
        document.Label = "SuperMini and CC1101 enclosure"
        add_part(document, "Base", "Base", base)
        lid_view = add_part(document, "Lid", "Lid", lid)
        lid_view.Placement = App.Placement(V(0, WIDTH + 8, -SEAM), App.Rotation())
        if boards:
            references = document.addObject("App::DocumentObjectGroup", "PCBReferences")
            references.Label = "Installed PCB references"
            for label, shape in boards:
                references.addObject(add_part(document, f"{label}Board", f"{label} PCB", shape))
        document.recompute()
        cad_file = staging / "enclosure.FCStd"
        document.saveAs(str(cad_file))
        App.closeDocument(document.Name)
        for name in ("base.stl", "lid.stl", cad_file.name):
            (staging / name).replace(ROOT / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    default_font = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / "arialbd.ttf"
    parser.add_argument("--font", type=Path, default=default_font, help="bold TTF with Ž")
    parser.add_argument("--verify-step", action="store_true",
                        help="export the corrected CC1101 STEP and check both PCB models")
    args = parser.parse_args()
    if not args.font.is_file():
        parser.error("Pass --font with the path to a bold TTF font containing Ž.")
    build(args.font, args.verify_step)
