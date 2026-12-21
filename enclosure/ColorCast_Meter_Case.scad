// ============================================================
// ColorCast Smart Meter — 3D printed case + tablet stand
//  part = "body"  : main shell (print upside-down, top face on bed)
//  part = "rest"  : tilted tablet rest (print flange on bed)
//  part = "base"  : bottom plate with PCB standoffs
//  part = "all"   : assembly preview (not for printing)
// Bambu Lab A1 mini bed 180x180x180 — every part fits.
// ============================================================
part = "all";

// ---------- main parameters ----------
W = 170;        // case width  (X)
D = 120;        // case depth  (Y, y=0 is the front face)
H = 60;         // case height (Z)
wall = 2.4;
top_t = 3.0;
r_corner = 5;

// tablet
tab_t      = 9;     // tablet thickness (+cover) — मोजून बदला
tab_angle  = 65;    // degrees from horizontal (90 = upright)
rest_w     = 150;   // rest width (tablet may overhang the sides)
rest_len   = 115;   // back-plate length along the slope
lip_h      = 12;    // front lip height

// panel parts
jack_d   = 8.2;     // 4 mm banana jack panel hole
lcd_win  = [72, 26];
lcd_pitch= [75, 31];   // 16x2 LCD module mounting holes
zif_cut  = [43, 17];   // 14-pin ZIF
rocker   = [19.2, 13.2];
btn_d    = 12.2;    // 12 mm momentary push button (EN / wake)
usbc     = [12, 7]; // TP4056 USB-C
usb_esp  = [16, 11];// ESP32 micro-USB access (programming)

// PCB (88.9 x 66.04) at the rear, solder side down
pcb_off  = [14, 114];  // body x of board x=0 ; body y of board y=0 (board y grows toward the front)
standoff_h = 6;

font = "DejaVu Sans:style=Bold";
eng = 0.6;          // engraving depth
$fn = 48;
eps = 0.01;

// ---------- derived ----------
y_strip = 28;            // y of top-strip controls
y_lip   = 44;            // rest front lip
chan_w  = tab_t + 2;
plate_y0 = y_lip + 3 + chan_w;
rest_holes = [[25,52],[145,52],[25,108],[145,108]];
boss_pos = [[8,8],[W-8,8],[8,D-8],[W-8,D-8]];
pcb_holes = [[2.54,2.54],[86.36,2.54]];
pcb_posts = [[2.54,63.5],[86.36,63.5]];
function pcb_xy(p) = [pcb_off[0] + p[0], pcb_off[1] - p[1]];

module rbox(size, r) {
  linear_extrude(size.z) offset(r=r) offset(delta=-r) square([size.x, size.y]);
}

// =================== BODY ===================
module body() {
  difference() {
    union() {
      difference() {
        rbox([W, D, H], r_corner);
        translate([wall, wall, -eps]) rbox([W-2*wall, D-2*wall, H-top_t+eps], r_corner-wall);
      }
      // corner bosses for the base screws
      for (p = boss_pos) translate([p[0], p[1], 0]) cylinder(d=8, h=H-top_t+eps);
      // LCD pegs (inside the front wall)
      for (sx=[-1,1], sz=[-1,1])
        translate([50 + sx*lcd_pitch[0]/2, wall-eps, 30 + sz*lcd_pitch[1]/2])
          rotate([-90,0,0]) cylinder(d=2.7, h=5);
    }
    // base screw pilot holes
    for (p = boss_pos) translate([p[0], p[1], -eps]) cylinder(d=2.6, h=16);

    // ---- FRONT face ----
    translate([50 - lcd_win[0]/2, -eps, 30 - lcd_win[1]/2]) cube([lcd_win[0], wall+2*eps, lcd_win[1]]);
    for (x=[108,130,152]) translate([x, -eps, 34]) rotate([-90,0,0]) cylinder(d=jack_d, h=wall+1);
    front_text("10A", 108, 20); front_text("COM", 130, 20); front_text("VΩ", 152, 20);
    front_text("COLORCAST SMART METER", 50, 51, 4.2);

    // ---- TOP strip controls ----
    translate([22 - rocker[0]/2, y_strip - rocker[1]/2, H-top_t-eps]) cube([rocker[0], rocker[1], top_t+1]);
    translate([50, y_strip, H-top_t-eps]) cylinder(d=btn_d, h=top_t+1);
    translate([128 - zif_cut[0]/2, y_strip - zif_cut[1]/2, H-top_t-eps]) cube([zif_cut[0], zif_cut[1], top_t+1]);
    top_text("POWER", 22, 12); top_text("WAKE", 50, 12); top_text("TESTER  1-2-3", 128, 12);

    // rest screw holes
    for (p = rest_holes) translate([p[0], p[1], H-top_t-eps]) cylinder(d=3.4, h=top_t+1);

    // ---- side / back openings ----
    translate([W-wall-eps, 30 - usbc[0]/2, 1.5]) cube([wall+1, usbc[0], usbc[1]]);             // USB-C charge (right)
    translate([-eps, pcb_xy([0,38.1])[1] - usb_esp[0]/2, 12]) cube([wall+1, usb_esp[0], usb_esp[1]]); // ESP32 USB (left)
    for (i=[0:6]) translate([35 + i*15, D-wall-eps, 14]) cube([4, wall+1, 30]);               // back vents
  }
}
module front_text(t, x, z, s=5) {
  translate([x, eng-eps, z]) rotate([90,0,0])
    linear_extrude(eng+eps) text(t, size=s, font=font, halign="center", valign="center");
}
module top_text(t, x, y, s=4) {
  translate([x, y, H-eng]) linear_extrude(eng+eps) text(t, size=s, font=font, halign="center", valign="center");
}

// =================== TABLET REST ===================
module rest() {
  fl = 3;
  x0 = (W - rest_w)/2;
  difference() {
    union() {
      // flange
      translate([x0, y_lip, 0]) cube([rest_w, D - 6 - y_lip, fl]);
      // front lip
      translate([x0, y_lip, 0]) cube([rest_w, 3, fl + lip_h]);
      // tilted back plate
      translate([x0, plate_y0, fl]) rotate([-(90 - tab_angle), 0, 0]) translate([0, 0, 0])
        difference() {
          cube([rest_w, 4, rest_len]);
          translate([18, -1, 22]) cube([rest_w - 36, 6, rest_len - 40]);   // save filament
        }
      // gussets
      for (gx = [40, 85, 130]) translate([gx - 2, 0, 0]) gusset();
    }
    for (p = rest_holes) {
      translate([p[0], p[1], -eps]) cylinder(d=3.4, h=fl+1);
      translate([p[0], p[1], fl-1.8]) cylinder(d1=3.4, d2=6.8, h=1.8+eps);   // countersink
    }
  }
}
module gusset() {
  fl = 3; gl = rest_len * 0.6;
  // triangle in the YZ plane, behind the plate
  top_y = plate_y0 + 4 + gl*cos(tab_angle); top_z = fl + gl*sin(tab_angle);
  rotate([90,0,90]) linear_extrude(4)
    polygon([[plate_y0 + 3, fl - eps], [min(top_y + 22, D - 7), fl - eps], [top_y, top_z]]);
}

// =================== BASE PLATE ===================
module base() {
  bt = 2.5;
  difference() {
    union() {
      translate([0,0,-bt]) rbox([W, D, bt], r_corner);
      // PCB standoffs
      for (p = pcb_holes) translate(concat(pcb_xy(p), 0)) cylinder(d=6, h=standoff_h);
      for (p = pcb_posts) translate(concat(pcb_xy(p), 0)) cylinder(d=5, h=standoff_h);
      // battery holder side guides (18650 holder 77 x 21)
      for (dy = [-1, 1]) translate([12, 31 + dy*12 - 1, 0]) cube([78, 2, 4]);
    }
    for (p = boss_pos) {
      translate([p[0], p[1], -bt-eps]) cylinder(d=3.4, h=bt+1);
      translate([p[0], p[1], -bt-eps]) cylinder(d1=6.8, d2=3.4, h=1.8);
    }
    for (p = pcb_holes) translate(concat(pcb_xy(p), -bt-eps)) cylinder(d=2.6, h=standoff_h+bt+1);
    for (p = [[20,20],[W-20,20],[20,D-20],[W-20,D-20]]) translate([p[0], p[1], -bt-eps]) cylinder(d=10.4, h=1);  // rubber feet
    for (x=[30,72]) translate([x, 31-14, -bt-eps]) cube([3, 28, bt+1]);  // zip-tie slots for battery
  }
}

// =================== OUTPUT ===================
if (part == "body") translate([0,0,H]) rotate([180,0,0]) body();
else if (part == "rest") rest();
else if (part == "base") translate([0,0,2.5]) base();
else {
  color("#2b313b") body();
  color("#38BDF8") translate([0,0,H]) rest();
  color("#555") base();
  // tablet ghost
  %translate([(W-210)/2, plate_y0 - 1, H + 3]) rotate([-(90 - tab_angle),0,0]) translate([0,-tab_t,0]) cube([210, tab_t, 125]);
}
echo(str("Body ", W, " x ", D, " x ", H, " | rest height ", 3 + rest_len*sin(tab_angle)));
