// Wall case for the watering timer, made from the thermostat's enclosure: same size, relay
// standoffs, ESP32 cradle and sensor pocket, with a small 0.96" screen and no knob.
// Open in OpenSCAD (free, openscad.org), press F6, then File > Export > STL.
//
// PRINT "screentest" FIRST (a few minutes) and try your screen in it: sellers' boards differ.
// Flat side down, 0.2 mm layers, 3 walls, 20 % infill, no supports. PETG or ASA for damp
// places. The case is vented, NOT waterproof: keep it away from spray and drips.
// Low voltage only: no 110 V wiring in here.
//
// Inside, seen from the front:
//   top left      ESP32-S3 in a cradle, USB-C out of the left side
//   bottom left   4-channel relay board, screw terminals facing down, wires in through
//                 a slot in the bottom or a hole in the back
//   bottom right  BME680 in its own vented pocket, walled off from the ESP32's heat
//   on the lid    the 0.96" blue and yellow screen, held by its edges and a strap
//
// All sizes are in millimetres. Positions are from the inside lower left corner,
// looking at the front.

part = "both";   // "base", "lid", "strap", "screentest", "both" (all laid out),
                 // "assembled" (to look at) or "clash" (parts that touch: must be empty)

// ---- Case ----
W = 132;         // outside width
H = 118;         // outside height
D = 38;          // outside depth, wall to front of the lid
wall = 2.4;
lidT = 3;        // lid thickness
r = 10;          // corner radius
backT = 3;       // back plate thickness
fit = 0.3;       // gap where the lid drops into the base
lightBack = true;  // open windows in the base's back plate, to save plastic
$fn = 48;

// ---- Parts: measure yours ----
// 4-channel relay board
relayW = 75;  relayH = 55;
relayHoleDX = 69.5;  relayHoleDY = 49.5;  // its 4 mounting holes, centre to centre
relayX = 4;  relayY = 10;
// ESP32-S3 board, held in a cradle
espW = 34.5;  espH = 25.6;
espX = 4;  espY = 68;
usbZ = 6.2;                               // USB-C centre, height above the back plate
// 0.96" 128 x 64 I2C screen, yellow on top, 4 pins along its top edge
oledW = 27.5;  oledH = 28;                // its circuit board
oledT = 2.9;                              // glass front to the back of the board
oledGap = 0.4;                            // room around the board
oledX = W / 2 - wall - oledW / 2;  oledY = 70;   // lower left corner: centred, above the relays
winW = 24;  winH = 15;                    // the window: the picture is 21.7 x 10.9
winUp = 1;                                // picture centre above the board's centre
// BME680 pocket, bottom right
podW = 34;  podH = 34;
// ---- Derived ----
iW = W - 2 * wall;  iH = H - 2 * wall;
baseD = D - lidT;   // the base's height off the wall
// Lid screw posts, one in each corner (front-view positions)
posts = [[wall + 5, wall + 5], [W - wall - 5, wall + 5], [wall + 5, H - wall - 5], [W - wall - 5, H - wall - 5]];
podWallX = W - wall - podW - 2;   // the pocket's upright wall (left side of the pocket)
ribH = 4.5;                       // the lid's ribs reach this far in and meet the pocket walls

module rbox(w, h, d, rr) {
  linear_extrude(d) offset(r = rr) offset(delta = -rr) square([w, h]);
}

// A grid of rounded openings covering a w x h back, `edge` in from its sides (2D).
// Subtract the places that must stay solid from it.
cell = 12;  rib = 3;      // opening size and the ribs between them
module hollow_grid(w, h, edge) {
  intersection() {
    translate([edge, edge]) square([w - 2 * edge, h - 2 * edge]);
    for (x = [edge : cell + rib : w], y = [edge : cell + rib : h])
      translate([x, y]) offset(r = 2) offset(delta = -2) square([cell, cell]);
  }
}

// ---- Labels: engraved text, cut into the parts ----
labels = true;          // false = no labels
labelDepth = 0.6;
labelFont = "Liberation Sans:style=Bold";   // comes with OpenSCAD

// Text read from above (inside floors). Cut with difference().
module label(x, y, z, t, s = 3.5) {
  if (labels) translate([x, y, z - labelDepth]) linear_extrude(labelDepth + 1)
    text(t, size = s, font = labelFont, halign = "center", valign = "center");
}
// Text read from below (the outside of a back, or a face that prints face down):
// mirrored so it reads the right way round from that side.
module label_under(x, y, t, s = 3.5) {
  if (labels) translate([x, y, -1]) linear_extrude(labelDepth + 1) mirror([1, 0, 0])
    text(t, size = s, font = labelFont, halign = "center", valign = "center");
}

// ===== Base =====
module base() {
  difference() {
    union() {
      difference() {
        rbox(W, H, baseD, r);
        translate([wall, wall, backT]) rbox(iW, iH, baseD, r - wall);
      }
      base_inside();
    }
    // Wires from a wall box: a slot in the back between the relays and the pocket
    translate([wall + relayX + relayW + 1.5, 40, -1]) rbox(9, 22, backT + 2, 3);
    // Wires along the wall: a slot in the bottom, under the relay terminals
    translate([wall + 12, -1, backT + 4]) cube([44, wall + 2, 9]);
    // USB-C in the left side, lined up with the ESP32 (big enough for the plug's body)
    translate([-1, wall + espY + espH / 2 - 6.5, backT + usbZ - 4]) cube([wall + 2, 13, 8]);
    // Air in: slots under the pocket and in the right side next to it
    for (i = [0 : 5]) translate([W - wall - podW + 5 + i * 4, -1, backT + 6]) cube([2, wall + 2, baseD - backT - 16]);
    for (i = [0 : 4]) translate([W - wall - 1, wall + 6 + i * 5, backT + 6]) cube([wall + 2, 2, baseD - backT - 16]);
    // Air out: slots in the top, over the ESP32 and relays
    for (i = [0 : 13]) translate([wall + 16 + i * 6, H - wall - 1, backT + 6]) cube([2.5, wall + 2, baseD - backT - 16]);
    // Wall mounting: two keyholes for pan-head screws, about 4 mm. Hang the case on the
    // screw heads through the big holes, then slide it down.
    for (x = [W / 2 - 35, W / 2 + 35]) translate([x, H - 15, -1]) {
      cylinder(d = 8.5, h = backT + 2);
      hull() { cylinder(d = 4.4, h = backT + 2); translate([0, 8, 0]) cylinder(d = 4.4, h = backT + 2); }
    }
    // Lid screws: 4 x M3 x 35 from the back, heads sunk flush
    for (p = posts) translate([p[0], p[1], -1]) {
      cylinder(d = 3.4, h = backT + 2);
      cylinder(d = 6.4, h = 2.8);
    }
    // Gap in the pocket wall for the BME680's 4 wires (seal it with a bit of foam or tape)
    translate([podWallX - 1, wall + podH - 9, baseD - 16]) cube([4, 6, 12]);
    // Labels inside, on the floor: where each part goes
    label(wall + espX + espW + 14, wall + espY + espH / 2 + 3, backT, "ESP32", 3.5);
    label(wall + espX + espW + 14, wall + espY + espH / 2 - 3, backT, "< USB", 3);
    label(wall + relayX + relayW / 2, wall + relayY + relayH / 2 + 4, backT, "RELAY BOARD", 4.5);
    label(wall + relayX + relayW / 2, wall + relayY + relayH / 2 - 4, backT, "TERMINALS DOWN", 3);
    label(wall + relayX + relayW + 6, 36, backT, "WIRES", 2.5);
    label(W - wall - podW / 2, wall + podH - 5, backT, "BME680", 3);
    // Less plastic: the back plate is a grid of openings (it is against the wall), solid
    // only where something mounts, screws in or has a label. The BME680's pocket stays closed.
    if (lightBack) translate([0, 0, -1]) linear_extrude(backT + 2) difference() {
      hollow_grid(W, H, wall + 4);
      // Keyholes for the wall, and the lid screws
      for (x = [W / 2 - 35, W / 2 + 35]) hull() { translate([x, H - 15]) circle(r = 8); translate([x, H - 7]) circle(r = 8); }
      for (p = posts) translate(p) circle(r = 6.5);
      // Relay board standoffs
      for (dx = [0, relayHoleDX], dy = [0, relayHoleDY])
        translate([wall + relayX + (relayW - relayHoleDX) / 2 + dx, wall + relayY + (relayH - relayHoleDY) / 2 + dy]) circle(r = 5.5);
      // ESP32 cradle, the BME680 pocket, and the wire slot's edges
      translate([wall + espX - 4, wall + espY - 4]) square([espW + 8, espH + 8]);
      translate([podWallX - 2, 0]) square([W - podWallX + 2, wall + podH + 4]);
      translate([wall + relayX + relayW - 1, 36]) square([14, 30]);
      // Labels: inside (ESP32, relay board, wires) and outside (TOP, WATERING)
      translate([wall + espX + espW + 2, wall + espY + espH / 2 - 8]) square([25, 16]);
      translate([wall + relayX + relayW / 2 - 19, wall + relayY + relayH / 2 - 9]) square([38, 18]);
      translate([26, 84]) square([36, 16]);
      translate([22, 60]) square([44, 12]);
    }
    // Labels outside, on the back
    label_under(44, 92, "TOP", 6);
    label_under(44, 66, "WATERING", 4);
  }
}

module base_inside() {
  // Relay board standoffs: M3 self-tapping screws
  for (dx = [0, relayHoleDX], dy = [0, relayHoleDY])
    translate([wall + relayX + (relayW - relayHoleDX) / 2 + dx, wall + relayY + (relayH - relayHoleDY) / 2 + dy, backT - 0.1])
      difference() { cylinder(d = 6, h = 5); cylinder(d = 2.6, h = 6); }
  // ESP32 cradle: the board drops onto a ledge; open underneath and at the USB end
  translate([wall + espX, wall + espY, backT - 0.1]) difference() {
    translate([-1.6, -1.6, 0]) cube([espW + 3.2, espH + 3.2, 6]);
    translate([-0.1, -0.1, 3]) cube([espW + 0.2, espH + 0.2, 4]);
    translate([2, 2, -1]) cube([espW - 4, espH - 4, 8]);
    translate([-3, espH / 2 - 6.5, 2]) cube([5, 13, 6]);
  }
  // The pocket's two walls. They stop short of the lid, where the lid's ribs meet them.
  pocketTop = baseD - backT - ribH - fit;
  translate([podWallX, wall - 0.1, backT - 0.1]) cube([2, podH + 2.1, pocketTop]);
  translate([podWallX, wall + podH, backT - 0.1]) cube([podW + 2.1, 2, pocketTop]);
  // A ledge that holds the BME680 up in the moving air (stick it on with foam tape)
  translate([W - wall - podW / 2 - 9, wall + podH / 2 - 7, backT - 0.1]) difference() {
    cube([18, 14, 12]);
    translate([2, 2, 10]) cube([14, 10, 3]);
  }
}

// ===== Lid =====
// The lid prints face down, so its left and right are swapped: lidX() turns a
// front-view position into the lid's own.
function lidX(x) = W - x;

// Middle of the screen's board, on the lid
oledCx = lidX(wall + oledX + oledW / 2);
oledCy = wall + oledY + oledH / 2;
strapX = oledW / 2 + oledGap + 3.4;       // strap screws, left and right of the board
strapPost = oledT - 0.3;                  // a little lower than the board, so the strap grips

// What holds the screen, added to the lid around the board's middle
module screen_holder() {
  translate([0, 0, lidT - 0.1]) {
    difference() {   // four corners
      cube([oledW + 2 * oledGap + 3.2, oledH + 2 * oledGap + 3.2, 9], center = true);
      cube([oledW + 2 * oledGap, oledH + 2 * oledGap, 20], center = true);
      cube([oledW - 10, 60, 20], center = true);
      cube([60, oledH - 10, 20], center = true);
      translate([0, 0, -10]) cube([60, 60, 20], center = true);
    }
    for (sx = [-1, 1]) translate([sx * strapX, 0, 0]) cylinder(d = 6.4, h = strapPost + 0.1);
  }
}
// What is cut out of the lid for it
module screen_cut() {
  translate([0, winUp, 0]) {   // window, bevelled on the front
    translate([-winW / 2, -winH / 2, -1]) cube([winW, winH, lidT + 2]);
    hull() {
      translate([-winW / 2, -winH / 2, 1.2]) cube([winW, winH, 0.01]);
      translate([-winW / 2 - 1.8, -winH / 2 - 1.8, -0.01]) cube([winW + 3.6, winH + 3.6, 0.01]);
    }
  }
  // Room for the solder joints of its 4 pins
  translate([-7, oledH / 2 - 4, lidT - 1.6]) cube([14, 4.2, 5]);
  // Strap screws: M3 x 6 self-tapping
  for (sx = [-1, 1]) translate([sx * strapX, 0, 1.2]) cylinder(d = 2.6, h = 20);
}
// Goes across the back of the screen. Only its ends touch the board, clear of small parts.
module strap() {
  difference() {
    translate([-strapX - 4, -4, 0]) cube([2 * strapX + 8, 8, 3]);
    translate([-oledW / 2 + 2.5, -5, 1.4]) cube([oledW - 5, 10, 5]);
    for (sx = [-1, 1]) translate([sx * strapX, 0, -1]) cylinder(d = 3.4, h = 6);
  }
}
// A small piece of the lid, to try the screen in before printing the real one
module screentest() {
  difference() {
    union() {
      translate([-strapX - 5, -oledH / 2 - 4, 0]) cube([2 * strapX + 10, oledH + 8, lidT]);
      screen_holder();
    }
    screen_cut();
  }
}

module lid() {
  difference() {
    union() {
      rbox(W, H, lidT, r);
      // Lip that drops into the base
      translate([wall + fit, wall + fit, lidT - 0.1]) difference() {
        rbox(iW - 2 * fit, iH - 2 * fit, 4, r - wall);
        translate([1.6, 1.6, -1]) rbox(iW - 2 * fit - 3.2, iH - 2 * fit - 3.2, 6, r - wall - 1.6);
      }
      // Screw posts, reaching back to the base's back plate
      for (p = posts) translate([lidX(p[0]), p[1], lidT - 0.1]) cylinder(d = 7, h = baseD - backT - fit);
      translate([oledCx, oledCy, 0]) screen_holder();
      // Ribs that meet the pocket walls, closing the BME680 pocket off from the front
      translate([lidX(podWallX + 2), wall, lidT - 0.1]) cube([2, podH + 2, ribH]);
      translate([wall, wall + podH, lidT - 0.1]) cube([podW + 4, 2, ribH]);
    }
    translate([oledCx, oledCy, 0]) screen_cut();
    // Air slots in the front of the pocket
    for (i = [0 : 4]) translate([wall + 12 + i * 4, wall + 6, -1]) cube([2, podH - 12, lidT + 2]);
    // Screw holes in the posts: M3 self-tapping
    for (p = posts) translate([lidX(p[0]), p[1], 1.5]) cylinder(d = 2.6, h = baseD);
    // Labels on the front
    label_under(lidX(W / 2), oledCy - oledH / 2 - 8, "WATERING", 5);
    label_under(lidX(W - wall - podW / 2 - 4), wall + podH - 1, "AIR", 2.5);
  }
}

// ===== Output =====
module front() { translate([W, 0, D]) rotate([0, 180, 0]) children(); }   // lid's place to the case's

// Rough blocks the size of the real parts
module mock_screen() translate([oledCx, oledCy, lidT + 0.01]) {
  translate([-oledW / 2, -oledH / 2, 1.5]) cube([oledW, oledH, oledT - 1.52]);     // board
  translate([-6, oledH / 2 - 3.4, -1.2]) cube([12, 3, 3]);                         // solder joints
  translate([-6, oledH / 2 - 3.4, oledT]) cube([12, 3, 22]);                       // pins and plugs
  translate([-13.35, winUp - 9.63, 0]) cube([26.7, 19.26, 1.5]);                   // glass
}
module mock_strap() translate([oledCx, oledCy, lidT + oledT + 0.02 + 3]) rotate([180, 0, 0]) strap();
module mock_boards() {
  translate([wall + relayX, wall + relayY, backT + 5]) cube([relayW, relayH, 19]);     // relays
  translate([wall + espX, wall + espY, backT + 3]) cube([espW, espH, 5]);              // ESP32
}

if (part == "base" || part == "both") base();
if (part == "lid" || part == "both") translate([part == "both" ? W + 12 : 0, 0, 0]) lid();
if (part == "strap" || part == "both") translate([part == "both" ? W / 2 : 0, part == "both" ? -30 : 0, 0]) strap();
if (part == "screentest" || part == "both") translate([part == "both" ? W * 1.5 + 12 : 0, part == "both" ? -30 : 0, 0]) screentest();
if (part == "assembled") {
  base();
  front() lid();
  front() color("black") mock_screen();
}
if (part == "clash") {
  intersection() { union() { base(); mock_boards(); } front() { lid(); mock_screen(); mock_strap(); } }
  intersection() { lid(); union() { mock_screen(); mock_strap(); } }
  intersection() { base(); mock_boards(); }
}
