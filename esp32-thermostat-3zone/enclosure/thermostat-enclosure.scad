// Wall-mounted enclosure for the ESP32 thermostat. Open in OpenSCAD (free, openscad.org),
// press F6, then File > Export > STL. Set `part` to "base", then "lid", and export each.
//
// Prints in two parts, each with its flat side down: the base (screws to the wall) and
// the front lid (prints face down, so the front comes out smooth). PETG is best near a
// stove: PLA softens above about 50 C. 0.2 mm layers, 3 walls, 20 % infill, no supports.
//
// Inside, seen from the front:
//   top left      ESP32-S3 in a cradle, USB-C out of the left side
//   bottom left   4-channel relay board, screw terminals facing down, wires in through
//                 a slot in the bottom or a hole in the back (over a wall box)
//   bottom right  BME680 in its own pocket, walled off from the ESP32's heat, with air
//                 slots in the bottom, the right side and the front
//   on the lid    the 1.54" colour screen behind a bevelled window, and the knob's
//                 potentiometer
//
// MEASURE YOUR PARTS and change the numbers under "Parts" before printing.
// All sizes are in millimetres. Positions are from the inside lower left corner,
// looking at the front.

part = "both";   // "base", "lid", "dock", "docklid", "both" (all laid out), or
                 // "assembled" (all in place on the wall, to look at)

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
// 1.54" ST7789 IPS colour screen module, 240 x 240 (typical size: measure yours)
oledW = 31.5;  oledH = 41.5;
oledHoleDX = 26.5;  oledHoleDY = 36.5;    // its 4 mounting holes, centre to centre
oledX = 50;  oledY = 68;                  // board's lower left corner: above the relays
winW = 28;  winH = 28;                    // the window: the 27.7 mm picture shows
winUp = 2.2;                              // picture centre above the board's centre
                                          // (pins at the bottom)
// Potentiometer
potHole = 7.4;                            // its threaded bushing is usually 7 mm
potTab = true;                            // notch for the pot's small anti-turn tab
knobX = 108;  knobY = 76;                 // centre of the knob
// BME680 pocket, bottom right
podW = 34;  podH = 34;
// Light slot on the thermostat's own lid. Off: the power bank lives in the dock below.
lightSlot = false;
lightX = 66;  lightY = 52;                // centre of the light
lightW = 4;  lightH = 4;                  // the bank's light: 4 x 4
lightRound = true;                        // rounded ends
lightSkin = 0;                            // 0 = open slot. 0.4 = a thin layer left in
                                          // front, so the light glows through (white or
                                          // clear filament only)

// ---- Battery dock: a sleeve in a hole in the wall, under the thermostat ----
// The bank stands up in it, USB end on top. Its 77 mm wide face (with the light and
// battery meter, 10 mm down from the top) faces the room. The dock's front is flush
// with the thermostat's front; the rest of it sits back inside the wall.
bankW = 77;  bankD = 66;  bankL = 149;    // width, thickness, height (mm)
bankGap = 1;                              // room around it
plugRoom = 35;                            // space above the bank for the USB plug to bend
bankWinW = 73;  bankWinH = 66;            // window in the dock lid over the top of the
bankWinDown = 2;                          // bank's face; its top edge this far below the
                                          // bank's top. Narrower than the bank, so the lid
                                          // holds it in. The light at 10 mm down shows.
wallHoleW = 30;  wallHoleH = 24;          // hole in the dock's back, above the bank: the
                                          // cable goes up inside the wall, into the hole
                                          // in the thermostat's back
flange = 20;                              // the rim that screws to the wall, round the hole
flangeT = 3;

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
      // Labels: inside (ESP32, relay board, wires) and outside (TOP, THERMOSTAT)
      translate([wall + espX + espW + 2, wall + espY + espH / 2 - 8]) square([25, 16]);
      translate([wall + relayX + relayW / 2 - 19, wall + relayY + relayH / 2 - 9]) square([38, 18]);
      translate([26, 84]) square([36, 16]);
      translate([22, 60]) square([44, 12]);
    }
    // Labels outside, on the back
    label_under(44, 92, "TOP", 6);
    label_under(44, 66, "THERMOSTAT", 4);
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

module lid() {
  oledCx = lidX(wall + oledX + oledW / 2);
  oledCy = wall + oledY + oledH / 2;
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
      // Screen posts: the screen's glass faces the window
      for (sx = [-1, 1], sy = [-1, 1])
        translate([oledCx + sx * oledHoleDX / 2, oledCy + sy * oledHoleDY / 2, lidT - 0.1]) cylinder(d = 3.8, h = 3);
      // Ribs that meet the pocket walls, closing the BME680 pocket off from the front
      translate([lidX(podWallX + 2), wall, lidT - 0.1]) cube([2, podH + 2, ribH]);
      translate([wall, wall + podH, lidT - 0.1]) cube([podW + 4, 2, ribH]);
    }
    // Screen window, bevelled on the front
    translate([oledCx, oledCy + winUp, 0]) {
      translate([-winW / 2, -winH / 2, -1]) cube([winW, winH, lidT + 2]);
      hull() {
        translate([-winW / 2, -winH / 2, 1.2]) cube([winW, winH, 0.01]);
        translate([-winW / 2 - 1.8, -winH / 2 - 1.8, -0.01]) cube([winW + 3.6, winH + 3.6, 0.01]);
      }
    }
    // Screen post holes: M2 self-tapping
    for (sx = [-1, 1], sy = [-1, 1])
      translate([oledCx + sx * oledHoleDX / 2, oledCy + sy * oledHoleDY / 2, 1]) cylinder(d = 1.7, h = 10);
    // Knob hole and anti-turn notch
    translate([lidX(wall + knobX), wall + knobY, -1]) {
      cylinder(d = potHole, h = lidT + 2);
      if (potTab) translate([-1.1, potHole / 2 + 3.2, lidT - 0.5]) cube([2.2, 2.4, 2]);  // 1.5 mm deep, from inside
    }
    // Power bank light slot, bevelled on the front like the screen window
    if (lightSlot) translate([lidX(wall + lightX), wall + lightY, 0]) {
      translate([0, 0, lightSkin]) linear_extrude(lidT + 1) light_shape(0);
      hull() {
        translate([0, 0, 1]) linear_extrude(0.01) light_shape(0);
        translate([0, 0, lightSkin]) linear_extrude(0.01) light_shape(0.8);
      }
    }
    // Air slots in the front of the pocket
    for (i = [0 : 4]) translate([wall + 12 + i * 4, wall + 6, -1]) cube([2, podH - 12, lidT + 2]);
    // Screw holes in the posts: M3 self-tapping
    for (p = posts) translate([lidX(p[0]), p[1], 1.5]) cylinder(d = 2.6, h = baseD);
    // Labels on the front: the knob's scale (10 at the start, 20 halfway, 30 at the end)
    kx = wall + knobX;  ky = wall + knobY;
    label_under(lidX(kx - 10), ky - 10, "10", 3);
    label_under(lidX(kx), ky + 14, "20", 3);
    label_under(lidX(kx + 10), ky - 10, "30", 3);
    label_under(lidX(kx), ky - 16, "TEMP", 3);
    label_under(lidX(W - wall - podW / 2 - 4), wall + podH - 1, "AIR", 2.5);
  }
}

// The light slot's outline, centred, grown by `grow` for the bevel
module light_shape(grow) {
  w = lightW + 2 * grow;  h = lightH + 2 * grow;
  cr = lightRound ? min(w, h) / 4 : 0.01;  // soft corners
  hull() for (sx = [-1, 1], sy = [-1, 1]) translate([sx * (w / 2 - cr), sy * (h / 2 - cr)]) circle(r = cr, $fn = 24);
}

// ===== Battery dock =====
// A sleeve that sits in a hole cut in the wall, right under the thermostat. A flat rim
// at the wall's surface screws to the wall (4 screws), the front stands out 35 mm so its
// lid is flush with the thermostat's front, and the rest goes back into the wall.
// The bank stands in it, USB end up. Above the bank there is room for the plug; the cable
// goes out a hole in the back and up inside the wall into the thermostat's back hole.
// The lid has a big window over the top of the bank's face, so the light and battery
// meter show. It drops in and is held by two M2 screws in the sides.
// Prints back down. Use supports under the rim only.
dR = 6;                                   // small corners, so the bank's square corners fit
dLip = 5;                                 // the lid's lip reaches this far in
chamf = 6;                                // a 45 degree brace under the rim, so it is strong
sIW = bankW + 2 * bankGap;  sIH = bankL + bankGap + plugRoom;   // inside of the sleeve
sW = sIW + 2 * wall;  sH = sIH + 2 * wall;                      // outside of the sleeve
bankFront = baseD - dLip - 0.5;           // the bank's face, from the wall's surface
dBack = bankFront - bankD - bankGap - backT;   // the sleeve's back, inside the wall (negative)
dW = sW + 2 * flange;  dH = sH + 2 * flange;   // the rim
bankTop = wall + bankGap + bankL;         // the top of the bank, from the sleeve's bottom
dockHoleW = sW + 2 * chamf;  dockHoleH = sH + 2 * chamf;        // hole to cut in the wall

module dock() {
  difference() {
    union() {
      translate([flange, flange, dBack]) rbox(sW, sH, baseD - dBack, dR);
      rbox(dW, dH, flangeT, dR + flange);
      hull() {
        translate([flange - chamf, flange - chamf, -0.01]) rbox(sW + 2 * chamf, sH + 2 * chamf, 0.02, dR + chamf);
        translate([flange, flange, -chamf]) rbox(sW, sH, 0.02, dR);
      }
    }
    translate([flange + wall, flange + wall, dBack + backT]) rbox(sIW, sIH, baseD - dBack, 2);
    // The cable hole in the back, in the plug room above the bank
    translate([flange + (sW - wallHoleW) / 2, flange + bankTop + (plugRoom - wallHoleH) / 2 + 1, dBack - 1])
      rbox(wallHoleW, wallHoleH, backT + 2, 4);
    // Less plastic: the sleeve's back (inside the wall) is a grid of openings, solid
    // around the labels and the cable hole
    if (lightBack) translate([flange, flange, dBack - 1]) linear_extrude(backT + 2) difference() {
      hollow_grid(sW, sH, wall + 3);
      translate([sW / 2 - 26, wall + bankL / 2 - 18]) square([52, 40]);
      translate([sW / 2 - 17, bankTop - 29]) square([34, 18]);
      translate([(sW - wallHoleW) / 2 - 3, bankTop + (plugRoom - wallHoleH) / 2 - 2]) square([wallHoleW + 6, wallHoleH + 6]);
    }
    // Air slots in the sides, in the part that stands out of the wall
    for (x = [flange - 1, flange + sW - wall - 1], i = [0 : 9])
      translate([x, flange + wall + 12 + i * 14, flangeT + 4]) cube([wall + 2, 3, baseD - flangeT - dLip - 7]);
    // Rim screws: 4 x 4 mm countersunk, into wall anchors or a stud
    for (x = [7, dW - 7], y = [dH * 0.25, dH * 0.75]) translate([x, y, 0]) {
      translate([0, 0, -1]) cylinder(d = 4.4, h = flangeT + 2);
      translate([0, 0, flangeT - 2]) cylinder(d1 = 4.4, d2 = 8.4, h = 2.01);
    }
    // Lid screws: M2 x 8 through each side into the lid's lip
    for (x = [flange - 1, flange + sW - wall - 1]) translate([x, flange + sH / 2, baseD - dLip / 2])
      rotate([0, 90, 0]) cylinder(d = 2.4, h = wall + 2);
    // Labels inside, on the back
    lx = flange + sW / 2;  ly = flange + wall + bankL / 2;  lz = dBack + backT;
    label(lx, ly + 14, lz, "POWER BANK", 5);
    label(lx, ly + 4, lz, "USB UP", 4);
    label(lx, ly - 6, lz, "KEEP AWAY FROM", 3.5);
    label(lx, ly - 12, lz, "STOVE HEAT", 3.5);
    // Labels outside, on the back
    translate([0, 0, dBack]) {
      label_under(lx, flange + bankTop - 20, "TOP", 6);
      label_under(lx, ly, "BATTERY", 6);
      label_under(lx, ly - 9, "DOCK", 6);
    }
  }
}

module docklid() {
  lipW = sIW - 2 * fit;  lipH = sIH - 2 * fit;
  winTop = bankTop - bankWinDown;
  difference() {
    union() {
      rbox(sW, sH, lidT, dR);
      translate([wall + fit, wall + fit, lidT - 0.1]) difference() {
        rbox(lipW, lipH, dLip, 2);
        translate([2.4, 2.4, -1]) cube([lipW - 4.8, lipH - 4.8, dLip + 2]);
      }
    }
    // The window over the top of the bank's face, bevelled on the front
    translate([sW / 2, winTop - bankWinH / 2, 0]) {
      translate([0, 0, -1]) linear_extrude(lidT + 2) offset(r = 3) offset(delta = -3) square([bankWinW, bankWinH], center = true);
      hull() {
        translate([0, 0, 1.2]) linear_extrude(0.01) offset(r = 3) offset(delta = -3) square([bankWinW, bankWinH], center = true);
        translate([0, 0, -0.01]) linear_extrude(0.01) offset(r = 4.8) offset(delta = -3) square([bankWinW, bankWinH], center = true);
      }
    }
    // Holes in the lip for the two M2 screws
    for (x = [wall - 1, sW - wall - 4]) translate([x, sH / 2, lidT + dLip / 2]) rotate([0, 90, 0]) cylinder(d = 1.7, h = 5);
    // Labels on the front, under the window
    label_under(sW / 2, winTop - bankWinH - 7, "POWER", 4);
  }
}

// ===== Output =====
if (part == "base" || part == "both") base();
if (part == "lid" || part == "both") translate([part == "both" ? W + 12 : 0, 0, 0]) lid();
if (part == "dock" || part == "both") translate([0, part == "both" ? -dH - 12 : 0, 0]) dock();
if (part == "docklid" || part == "both") translate([part == "both" ? dW + 12 : 0, part == "both" ? -dH - 12 : 0, 0]) docklid();
// "assembled": everything in place on the wall, to look at (not for printing)
if (part == "assembled") {
  dx = (W - dW) / 2;  dy = -dH - 5;
  base();
  translate([W, 0, D]) rotate([0, 180, 0]) lid();
  translate([dx, dy, 0]) dock();
  translate([dx + flange + sW, dy + flange, D]) rotate([0, 180, 0]) docklid();
}
