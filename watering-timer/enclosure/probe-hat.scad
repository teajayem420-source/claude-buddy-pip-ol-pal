// Rain hat for a capacitive moisture probe: square, with a 45 degree roof. The probe slides up
// into two slots under the roof. The wire leaves through a duct that turns 90 degrees and
// points straight down, so rain cannot run in along it.
// Open in OpenSCAD, press F6, then File > Export > STL. Print one per probe, open side down as
// it stands: no supports, 0.2 mm layers, 4 walls. TPU (set tpu = true), PETG or ASA. PLA goes
//
// It is an umbrella, not a seal: also coat the probe's circuit end and its cut edges (clear nail
// polish or conformal coating, not on the plug), and never bury or flood the hat.
//
// MEASURE YOUR PROBE and change these. All sizes in millimetres.
probeW = 23;       // width of the probe
probeT = 1.6;      // thickness of its board, without parts
above = 35;        // from the probe's line (or where its parts begin) to its top end
ductW = 11;        // inside of the wire duct: the probe's small white plug must pass
ductD = 8;

size = 64;         // outside of the hat, each way
skirt = 30;        // height of its straight sides
t = 2;             // walls
tpu = false;       // true = slots with no spare room, for soft TPU that stretches to grip
grip = tpu ? 0 : 0.25;   // room in the slots. Smaller holds tighter

part = "hat";      // "hat", "four" (a plate of 4), "cutaway" (to look at) or "clash" (must be empty)

roofT = t * sqrt(2);                       // the roof's walls, measured straight up
total = skirt + size / 2;
slotDeep = 2.5;                            // how far the probe's edges go into the slots
railX = probeW / 2 + grip;

// A box with a pyramid on top, shrunk by `in` on every side
module shape(in, up) {
  h = size / 2 - in;
  translate([-h, -h, -up]) cube([2 * h, 2 * h, skirt + up]);
  translate([0, 0, skirt - 0.01]) linear_extrude(h, scale = 0) square(2 * h, center = true);
}
module outer() { shape(0, 0); }
module inner() {
  h = size / 2 - t;
  translate([-h, -h, -1]) cube([2 * h, 2 * h, skirt + 1 - (roofT - t)]);
  translate([0, 0, skirt - (roofT - t) - 0.01]) linear_extrude(h, scale = 0) square(2 * h, center = true);
}

// The duct on the outside of one wall: open at the bottom, a 45 degree top.
wallY = size / 2;
module wedge(w, d, h, z0) {   // d deep, h high at the wall, d less at the front
  translate([-w / 2, 0, 0]) rotate([90, 0, 90]) linear_extrude(w) polygon([[-0.5, z0], [d, z0], [d, h - d], [0, h], [-0.5, h]]);
}
module duct_out() { translate([0, wallY, 0]) wedge(ductW + 2 * t, ductD + t, skirt - 1, 0); }
module duct_in() {
  translate([0, wallY, 0]) wedge(ductW, ductD, skirt - 1 - roofT, -1);
  // Through the wall, high up: the wire climbs over a sill, so water would have to as well
  translate([-ductW / 2, wallY - t - 1, 12]) cube([ductW, t + 2, skirt - 1 - roofT - 12]);
}

// One slot for an edge of the probe, on a web from the wall, with a stop at the top
module rail() {
  difference() {
    translate([railX - slotDeep, -probeT / 2 - grip / 2 - 1.8, 0]) cube([size / 2 - t / 2 - railX + slotDeep, probeT + grip + 3.6, above + 3]);
    // Slim the web down to a wall
    for (s = [-1, 1]) translate([railX + 2, s > 0 ? 1.1 : -21.1, -1]) cube([size, 20, 100]);
    // The slot, a little wider at its mouth
    translate([railX - slotDeep - 1, -(probeT + grip) / 2, -1]) cube([slotDeep + 1, probeT + grip, above + 1]);
    hull() {
      translate([railX - slotDeep - 1, -(probeT + grip) / 2, 3]) cube([slotDeep + 1, probeT + grip, 0.01]);
      translate([railX - slotDeep - 1, -(probeT + grip) / 2 - 0.8, -0.01]) cube([slotDeep + 1, probeT + grip + 1.6, 0.01]);
    }
  }
}

module hat() {
  difference() {
    union() {
      difference() { union() { outer(); duct_out(); } inner(); }
      intersection() { outer(); for (a = [0, 180]) rotate(a) rail(); }
    }
    duct_in();
  }
}

// Rough probe and plug, for checking
module mock_probe() {
  translate([-probeW / 2, -probeT / 2, above - 98]) cube([probeW, probeT, 97.95]);
  translate([-5, probeT / 2, 2]) cube([10, 3, above - 3]);        // parts on its face
  translate([-5, -3, above]) cube([10, 6.5, 9]);                  // plug on its top end
}

if (part == "hat") hat();
if (part == "four") for (x = [0, 1], y = [0, 1]) translate([x * (size + 8), y * (size + ductD + t + 8), 0]) hat();
if (part == "cutaway") { difference() { hat(); translate([0, -100, -1]) cube(200); } %mock_probe(); }
if (part == "clash") intersection() { hat(); mock_probe(); }
