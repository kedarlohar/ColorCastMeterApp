// ============================================================
// ColorCast Smart Meter — case v3 (tilted front panel, high-tech styling)
//  part = "body"  : main shell — print upside-down (top on bed), no support
//  part = "cheek" : tablet side support — print 2 pcs, lying flat
//  part = "base"  : bottom plate with PCB standoffs
//  part = "all"   : assembly preview
// Bambu Lab A1 mini (180 x 180 x 180) — all parts fit.
// ============================================================
part = "all";

// ---------- size ----------
W = 170;          // width (X)
D = 172;          // depth (Y), y = 0 front
H = 65;           // height (Z)
wall = 2.4;  top_t = 3;  r_corner = 5;
chamfer = 5;      // front-top chamfer
front_tilt = 22;  // front panel leans back (deg from vertical) — LCD easy to read

// ---------- tablet ----------
tab_t     = 9;    // tablet thickness incl. cover — मोजून बदला
tab_angle = 45;   // from horizontal
Yg        = 94;   // where the tablet's back face meets the top deck
groove_d  = 12;   // how deep the tablet edge sits, along the slope
cheek_len = 75;   // cheek support length (horizontal)
cheek_w   = 14;

// ---------- panel parts ----------
jack_d  = 8.2;           // 4 mm banana jack
jack_x  = [20, 42, 64];  jack_z = 38;
lcd_c   = [109, 37];     lcd_win = [72, 26];  lcd_pitch = [75, 31];
btn_x   = 156;  btn_z = 37;  btn_d = 12.2;    // front push button (EN / wake)
rocker  = [13.2, 19.2];  rocker_yz = [58, 34]; // on the RIGHT side wall
zif_cut = [43, 17];      zif_y = 50;
usbc    = [12, 7];       // TP4056 USB-C (back wall)
usb_esp = [16, 11];      // ESP32 micro-USB (left wall)

// PCB at the rear (board y = 0 edge toward the back wall)
pcb_off = [14, D - 6];
standoff_h = 6;

font = "DejaVu Sans:style=Bold";
eng = 0.6;  $fn = 48;  eps = 0.01;

// ---------- derived ----------
s45 = sin(tab_angle); c45 = cos(tab_angle);
boss_pos  = [[8,9],[W-8,9],[8,D-8],[W-8,D-8]];
pcb_holes = [[2.54,2.54],[86.36,2.54]];
pcb_posts = [[2.54,63.5],[86.36,63.5]];
function pcb_xy(p) = [pcb_off[0] + p[0], pcb_off[1] - p[1]];
cheek_x   = [0, W - cheek_w];
cheek_screw_y = [Yg + 22, Yg + 55];

module rbox(s, r) { linear_extrude(s.z) offset(r=r) offset(delta=-r) square([s.x, s.y]); }

// side profile of the shell (Y,Z) with the front chamfer
ft  = (H - chamfer) * tan(front_tilt);          // how far the front top sits back
function prof() = [[0,0],[D,0],[D,H],[ft+chamfer,H],[ft,H-chamfer]];
module side_profile() { polygon(prof()); }
// local frame on the front panel: x = across, z = up the face, +y = into the case
module front_frame() { rotate([-front_tilt,0,0]) children(); }
Lf = (H - chamfer) / cos(front_tilt);            // usable face length
module outer() {
  intersection() {
    rbox([W, D, H], r_corner);
    rotate([90,0,90]) translate([0,0,-1]) linear_extrude(W+2) side_profile();
  }
}

// groove cross-section (Y,Z): back wall = tablet back plane
module groove_2d() {
  n = [-s45, c45];                         // normal pointing front-up
  rb = [Yg - groove_d*c45, H - groove_d*s45];
  fb = rb + tab_t*1.15*n;
  rt = [Yg + 2, H + 2];
  ft = [fb[0] + (H + 2 - fb[1]) * c45/s45, H + 2];
  polygon([rt, rb, fb, ft]);
}

// =================== BODY ===================
module body() {
  difference() {
    union() {
      difference() {
        outer();
        intersection() {   // cavity, following the chamfer so the wall stays 'wall' thick
          translate([wall, wall, -eps]) rbox([W-2*wall, D-2*wall, H-top_t+eps], r_corner-wall);
          rotate([90,0,90]) translate([0,0,-1]) linear_extrude(W+2)
            translate([0,-5]) offset(delta=-wall) translate([0,5]) polygon(concat([[0,-5],[D,-5]], [for (i=[2:4]) prof()[i]], [[0,0]]));
        }
      }
      // solid block that carries the tablet groove
      translate([wall, Yg - groove_d*c45 - tab_t*1.15*s45 - 5, H - groove_d*s45 - 5])
        cube([W - 2*wall, groove_d*c45 + tab_t*1.2 + 9, groove_d*s45 + 5]);
      intersection() { outer(); for (p = boss_pos) translate([p[0], p[1], 0]) cylinder(d=8, h=H-top_t-1); }
      front_frame() for (sx=[-1,1], sz=[-1,1])
        translate([lcd_c[0] + sx*lcd_pitch[0]/2, wall-eps, lcd_c[1] + sz*lcd_pitch[1]/2])
          rotate([-90,0,0]) cylinder(d=2.7, h=5);
    }
    for (p = boss_pos) translate([p[0], p[1], -eps]) cylinder(d=2.6, h=16);

    // tablet groove (full width, open at the sides)
    rotate([90,0,90]) translate([0,0,-1]) linear_extrude(W+2) groove_2d();

    // FRONT (tilted): 3 probes + LCD + push button, recessed bezel, accent line
    front_frame() {
    translate([6, -eps, 12]) cube([W-12, 0.8, Lf-22]);                       // recessed bezel
    translate([10, -eps, 6]) cube([W-20, 1.0, 1.2]);                         // accent groove
    for (i=[0:2]) translate([jack_x[i], -eps, jack_z]) rotate([-90,0,0]) cylinder(d=jack_d, h=wall+1);
    ftext("10A", jack_x[0], 22); ftext("COM", jack_x[1], 22); ftext("VΩ", jack_x[2], 22);
    translate([lcd_c[0]-lcd_win[0]/2, -eps, lcd_c[1]-lcd_win[1]/2]) cube([lcd_win[0], wall+1, lcd_win[1]]);
    translate([btn_x, -eps, btn_z]) rotate([-90,0,0]) cylinder(d=btn_d, h=wall+1);
    ftext("WAKE", btn_x, 22, 3.6);
    }

    // TOP: ZIF socket + title
    translate([W/2 - zif_cut[0]/2, zif_y - zif_cut[1]/2, H-top_t-eps]) cube([zif_cut[0], zif_cut[1], top_t+1]);
    ttext("TESTER  1-2-3", W/2, zif_y - 15, 3.6);
    ttext("COLORCAST SMART METER", W/2, zif_y + 16, 4);
    for (x = cheek_x, y = cheek_screw_y) translate([x + cheek_w/2, y, H-top_t-eps]) cylinder(d=3.4, h=top_t+1);

    // RIGHT side: power rocker switch
    translate([W-wall-eps, rocker_yz[0]-rocker[0]/2, rocker_yz[1]-rocker[1]/2]) cube([wall+1, rocker[0], rocker[1]]);
    stext("POWER", rocker_yz[0], rocker_yz[1] + 16);
    // LEFT: ESP32 USB ; BACK: USB-C charge + vents
    translate([-eps, pcb_xy([0,38.1])[1] - usb_esp[0]/2, 12]) cube([wall+1, usb_esp[0], usb_esp[1]]);
    translate([W - 30 - usbc[0]/2, D-wall-eps, 1.5]) cube([usbc[0], wall+1, usbc[1]]);
    hexvents([22, D-wall-eps, 14], 11, 3);                                   // back hex vents
    for (sx=[0,1]) side_styling(sx);
    // top: groove frame around ZIF + title
    translate([W/2-60, zif_y-22, H-0.8]) difference() { cube([120, 44, 1]); translate([1.2,1.2,-1]) cube([117.6, 41.6, 3]); }
  }
}
module hexvents(p, nx, ny) {
  for (i=[0:nx-1], j=[0:ny-1]) translate([p[0] + i*11 + (j%2)*5.5, p[1], p[2] + j*9.5])
    rotate([-90,0,0]) rotate([0,0,30]) cylinder(d=7, h=wall+1, $fn=6);
}
module side_styling(right) {
  x0 = right ? W - 0.8 : -eps;
  // three grooves parallel to the tilted front
  for (k=[0:2]) translate([x0, 14 + k*6, 0]) rotate([-front_tilt,0,0]) translate([0,0,8]) cube([0.8+eps, 1.2, Lf-16]);
  // belt line
  translate([x0, 30, 9]) cube([0.8+eps, D-40, 1.2]);
  // rear hex vents on the sides
  translate([right ? W-wall-eps : -eps, 0, 0])
    for (i=[0:4], j=[0:2]) translate([0, D-70 + i*11 + (j%2)*5.5, 32 + j*9.5]) rotate([0,90,0]) rotate([0,0,0]) cylinder(d=7, h=wall+1, $fn=6);
}
module ftext(t, x, z, s=4.5) {
  translate([x, 0.8 + eng - eps, z]) rotate([90,0,0]) linear_extrude(eng+eps)
    text(t, size=s, font=font, halign="center", valign="center");
}
module ttext(t, x, y, s=4) {
  translate([x, y, H-eng]) linear_extrude(eng+eps) text(t, size=s, font=font, halign="center", valign="center");
}
module stext(t, y, z, s=4) {
  translate([W-eng, y, z]) rotate([90,0,90]) linear_extrude(eng+eps) text(t, size=s, font=font, halign="center", valign="center");
}

// =================== CHEEK (tablet back support) ===================
// triangle: slope face = tablet back plane (continues the groove back wall)
module cheek() {
  L = cheek_len;
  difference() {
    rotate([90,0,90]) linear_extrude(cheek_w)
      polygon([[Yg, 0], [Yg + L, 0], [Yg + L, L*s45/c45]]);
    for (y = cheek_screw_y) translate([cheek_w/2, y, -eps]) cylinder(d=2.6, h=12);
    // lightening slot
    translate([-1, Yg + L*0.55, 6]) cube([cheek_w+2, L*0.3, L*0.25]);
  }
}

// =================== BASE PLATE ===================
module base() {
  bt = 2.5;
  difference() {
    union() {
      translate([0,0,-bt]) rbox([W, D, bt], r_corner);
      for (p = pcb_holes) translate(concat(pcb_xy(p), 0)) cylinder(d=6, h=standoff_h);
      for (p = pcb_posts) translate(concat(pcb_xy(p), 0)) cylinder(d=5, h=standoff_h);
      for (dy = [-1, 1]) translate([30, 48 + dy*12 - 1, 0]) cube([78, 2, 4]);   // 18650 holder guides
    }
    for (p = boss_pos) {
      translate([p[0], p[1], -bt-eps]) cylinder(d=3.4, h=bt+1);
      translate([p[0], p[1], -bt-eps]) cylinder(d1=6.8, d2=3.4, h=1.8);
    }
    for (p = pcb_holes) translate(concat(pcb_xy(p), -bt-eps)) cylinder(d=2.6, h=standoff_h+bt+1);
    for (p = [[20,20],[W-20,20],[20,D-20],[W-20,D-20]]) translate([p[0], p[1], -bt-eps]) cylinder(d=10.4, h=1);
    for (x=[48,90]) translate([x, 48-14, -bt-eps]) cube([3, 28, bt+1]);
  }
}

// =================== OUTPUT ===================
if (part == "body")       translate([0,0,H]) rotate([180,0,0]) body();
else if (part == "cheek") rotate([0,-90,0]) translate([0,-Yg,0]) cheek();   // lies flat on its side
else if (part == "base")  translate([0,0,2.5]) base();
else {
  color("#2b313b") body();
  for (x = cheek_x) color("#3b4452") translate([x, 0, H]) cheek();
  color("#555") base();
  // tablet ghost (10" landscape)
  %translate([(W-240)/2, Yg - groove_d*c45, H - groove_d*s45]) rotate([tab_angle,0,0]) cube([240, 160, tab_t]);
}
echo(str("Body ", W, " x ", D, " x ", H, " | cheek height ", cheek_len*s45/c45));
