// Looks (Settings > Display): the colors and lettering of everything the mirror draws itself,
// to go with the pages the Worker draws (dashboard.mjs BASE, lcars.mjs, tron.mjs ...). A look is the "&skin="
// setting; without one, or a font picked after it, it's the first. The splash always has the first.
// Included by wifi.c after the text code. The main thread switches (skin_use), with mu held.
typedef uint8_t rgb_t[3];
typedef struct {
  const char *font;  // the setting's value
  int blocks;  // solid blocks with dark capitals instead of outlined buttons (LCARS)
  int max_r;   // corners no rounder than this; 0 = as drawn, -1 = square
  const ui_face_t *face[6];
  rgb_t bg0, card, edge, ink, sub, faint, acc, accdim, bad, ok, press;
  rgb_t warn, faint2, edge2, past, next;           // Space's panel and chips; radar's time bar
  rgb_t off, offedge, offtext, offtext2;           // choice buttons on the Settings pages, not picked ...
  rgb_t on, onedge, ontext;                        // ... and picked (choice() in dashboard.mjs)
  int tube;    // 1: one green tube, so the 3D scene and the map are green too, with its scan lines (Pip-Boy)
  int panel;   // where on the page the background for Space's panel is; 0 = left of what frames it
  int glow;    // 1: what is bright shines on what is around it (Cyberpunk; glow.c)
  int light;   // 1: dark letters on light pages; over the 3D scene and the map they turn light (Windows 3.1)
} skin_t;
static const skin_t SKIN[] = {
  {"standard", 0, 0, {&ui_r20_def, &ui_r24_def, &ui_b24_def, &ui_b30_def, &ui_b40_def, &ui_b76_def},
   {11, 17, 32}, {22, 35, 63}, {34, 49, 80}, {242, 246, 255}, {138, 160, 198}, {90, 111, 149}, {74, 168, 255}, {29, 58, 99}, {255, 90, 90}, {76, 217, 123}, {40, 62, 104},
   {255, 200, 61}, {106, 128, 168}, {52, 72, 112}, {44, 84, 140}, {34, 44, 64},
   {22, 35, 63}, {34, 49, 80}, {138, 160, 198}, {242, 246, 255}, {29, 58, 99}, {74, 168, 255}, {74, 168, 255}},
  {"lcars", 1, 0, {&ui_lr20_def, &ui_lr24_def, &ui_lb24_def, &ui_lb30_def, &ui_lb40_def, &ui_lb76_def},
   {0, 0, 0}, {18, 18, 31}, {77, 68, 102}, {255, 204, 153}, {204, 153, 204}, {153, 153, 204}, {255, 153, 0}, {74, 44, 0}, {255, 90, 90}, {76, 217, 123}, {90, 84, 120},
   {255, 200, 61}, {153, 153, 204}, {77, 68, 102}, {153, 102, 51}, {58, 52, 78},
   {153, 153, 204}, {153, 153, 204}, {0, 0, 0}, {0, 0, 0}, {255, 153, 0}, {255, 153, 0}, {0, 0, 0}},
  {"tron", 0, 5, {&ui_tr20_def, &ui_tr24_def, &ui_tb24_def, &ui_tb30_def, &ui_tb40_def, &ui_tb76_def},
   {1, 3, 6}, {7, 20, 28}, {31, 94, 117}, {228, 251, 255}, {140, 201, 219}, {106, 163, 182}, {95, 228, 255}, {12, 58, 75}, {255, 90, 90}, {76, 217, 123}, {24, 88, 112},
   {255, 200, 61}, {106, 163, 182}, {31, 94, 117}, {24, 120, 150}, {11, 39, 51},
   {7, 20, 28}, {31, 94, 117}, {140, 201, 219}, {228, 251, 255}, {12, 58, 75}, {95, 228, 255}, {95, 228, 255}},
  {"pipboy", 0, 3, {&ui_pr20_def, &ui_pr24_def, &ui_pb24_def, &ui_pb30_def, &ui_pb40_def, &ui_pb76_def},
   {2, 11, 6}, {5, 23, 13}, {23, 122, 69}, {77, 255, 160}, {35, 216, 115}, {28, 173, 92}, {77, 255, 160}, {12, 53, 30}, {255, 90, 90}, {77, 255, 160}, {18, 90, 50},
   {255, 200, 61}, {28, 173, 92}, {23, 122, 69}, {20, 110, 62}, {12, 53, 30},
   {5, 23, 13}, {23, 122, 69}, {35, 216, 115}, {77, 255, 160}, {77, 255, 160}, {77, 255, 160}, {2, 11, 6}, .tube = 1},
  {"winamp", 0, 3, {&ui_wr20_def, &ui_wr24_def, &ui_wb24_def, &ui_wb30_def, &ui_wb40_def, &ui_wb76_def},
   {12, 13, 21}, {6, 10, 7}, {91, 95, 130}, {47, 240, 47}, {185, 190, 216}, {145, 151, 184}, {47, 240, 47}, {13, 61, 18}, {255, 90, 90}, {47, 240, 47}, {52, 54, 76},
   {255, 200, 61}, {145, 151, 184}, {91, 95, 130}, {24, 120, 30}, {40, 42, 58},
   {6, 10, 7}, {91, 95, 130}, {185, 190, 216}, {47, 240, 47}, {13, 61, 18}, {47, 240, 47}, {47, 240, 47}, .panel = 1286},
  {"win31", 0, -1, {&ui_ar20_def, &ui_ar24_def, &ui_ab24_def, &ui_ab30_def, &ui_ab40_def, &ui_ab76_def},
   {192, 192, 192}, {255, 255, 255}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 128}, {0, 0, 128}, {255, 0, 0}, {0, 128, 0}, {192, 192, 192},
   {128, 0, 0}, {0, 0, 0}, {0, 0, 0}, {128, 128, 128}, {192, 192, 192},
   {192, 192, 192}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 128}, {0, 0, 0}, {255, 255, 255}, .light = 1},
  {"cyber", 0, 3, {&ui_cr20_def, &ui_cr24_def, &ui_cb24_def, &ui_cb30_def, &ui_cb40_def, &ui_cb76_def},
   {8, 6, 11}, {20, 11, 19}, {125, 35, 52}, {234, 252, 255}, {255, 154, 163}, {196, 116, 127}, {252, 238, 10}, {46, 43, 6}, {255, 59, 83}, {94, 246, 255}, {74, 30, 44},
   {252, 238, 10}, {196, 116, 127}, {125, 35, 52}, {150, 142, 12}, {61, 21, 33},
   {20, 11, 19}, {125, 35, 52}, {255, 154, 163}, {234, 252, 255}, {252, 238, 10}, {252, 238, 10}, {11, 10, 2}, .glow = 1},
};
static const skin_t *skin = SKIN;
static const rgb_t ON_DARK[4] = {{255, 255, 255}, {192, 192, 192}, {192, 192, 192}, {255, 255, 0}};
#define S_INK (skin->light ? ON_DARK[0] : INK)  // over the scene
#define S_SUB (skin->light ? ON_DARK[1] : SUB)
#define S_FAINT (skin->light ? ON_DARK[2] : skin->faint2)
#define S_BAD (skin->light ? ON_DARK[3] : BAD)
#define P_ACC (skin->light ? ON_DARK[0] : ACC)  // on something picked: there it's a navy bar
#define P_SUB (skin->light ? ON_DARK[0] : SUB)
#define P_ON (skin->light ? ON_DARK[0] : INK)
#define P_OK (skin->light ? ON_DARK[0] : OK)
#define BG0 (skin->bg0)
#define CARD (skin->card)
#define EDGE (skin->edge)
#define INK (skin->ink)
#define SUB (skin->sub)
#define FAINT (skin->faint)
#define ACC (skin->acc)
#define ACCDIM (skin->accdim)
#define BAD (skin->bad)
#define OK (skin->ok)
#define PRESS (skin->press)

// The tube's greens, from how bright a color is; [1] is for its scan lines, every third row of the
// screen (scan() in pipboy.mjs).
static uint32_t tube_lut[2][256];
static void tube_make(void) {
  if (tube_lut[0][255]) return;
  for (int i = 0; i < 256; i++) {
    double k = i / 191.0, w = k > 1 ? (k - 1) * 3 : 0, c[3] = {77, 255, 160}, o[2][3];
    for (int j = 0; j < 3; j++) o[0][j] = (k > 1 ? c[j] + (235 - c[j] > 0 ? 235 - c[j] : 0) * w * 0.7 : c[j] * k) + (j == 1 ? 4 : 2) * (1 - i / 255.0), o[1][j] = o[0][j] * 0.66;
    for (int s = 0; s < 2; s++) tube_lut[s][i] = (uint32_t)(o[s][0] > 255 ? 255 : o[s][0]) << 16 | (uint32_t)(o[s][1] > 255 ? 255 : o[s][1]) << 8 | (uint32_t)(o[s][2] > 255 ? 255 : o[s][2]);
  }
}
#define TUBE_ROW(y) (tube_lut[(y) % 3 == 1])
#define LUMA(r, g, b) (((r) * 77 + (g) * 150 + (b) * 29) >> 8)

static const skin_t *skin_in(const char *q) {  // the look a settings string asks for
  const char *p = strstr(q, "&skin="), *f = strstr(q, "&font=");
  if (!p || (f && f > p)) return SKIN;  // fontParam in the Worker does the same
  for (size_t i = 1; i < sizeof SKIN / sizeof *SKIN; i++)
    if (strlen(SKIN[i].font) == strcspn(p + 6, "&") && !strncmp(p + 6, SKIN[i].font, strlen(SKIN[i].font))) return &SKIN[i];
  return SKIN;
}
static int skin_use(const skin_t *s) {  // 1 = it changed
  if (s == skin) return 0;
  face_t *const f[6] = {&F_r20, &F_r24, &F_b24, &F_b30, &F_b40, &F_b76};
  skin = s, all_caps = s->blocks, max_r = s->max_r, glows = s->glow;
  if (s->tube) tube_make();
  for (int i = 0; i < 6; i++) free(f[i]->a), f[i]->d = s->face[i], face_load(f[i]);
  return 1;
}
// A Windows 3.1 button in its own pixels, two by two of ours (key() in win31.mjs): what is at u, v of
// one U x V of them. 0 black, 1 gray, 2 white, 3 shade, 4 navy (its middle, while picked), -1 not in it.
static const rgb_t WIN[5] = {{0, 0, 0}, {192, 192, 192}, {255, 255, 255}, {128, 128, 128}, {0, 0, 128}};
static int win_px(int u, int v, int U, int V, int down, int picked) {
  int ex = u == 0 || u == U - 1, ey = v == 0 || v == V - 1;
  if (u < 0 || v < 0 || u >= U || v >= V || (ex && ey)) return -1;
  if (ex || ey) return 0;
  if (down) return v == 1 || u == 1 ? 3 : picked && u > 2 && v > 2 && u < U - 3 && v < V - 3 ? 4 : 1;
  if (u >= U - 2 || v >= V - 2) return 3;
  if ((u == U - 3 && v > 1) || (v == V - 3 && u > 1)) return 3;
  return u == 1 || v == 1 ? 2 : 1;
}
static void win_button(int x, int y, int w, int h, int down, int picked, int dflt, const char *label, const face_t *f, const uint8_t *ink) {
  x &= ~1, y &= ~1;
  if (dflt) cv_fill(x - 2, y, w + 4, h, WIN[0]), cv_fill(x, y - 2, w, h + 4, WIN[0]);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int k = win_px(i / 2, j / 2, w / 2, h / 2, down, picked);
      if (k >= 0) cv_blend(x + i, y + j, WIN[k], 255);
    }
  int tx = (x + (w - text_w(f, label)) / 2 + 2 * down) & ~1, ty = (y + h / 2 + f->d->base * 7 / 20 + 2 * down) & ~1;
  text(f, tx, ty, label, picked ? WIN[2] : ink);
}
// A block with its label: st 0 plain, 1 picked, 2 off, 3 under the finger; alt: the second color.
static void skin_block(int x, int y, int w, int h, int r, int st, int alt, const char *label, const face_t *f) {
  static const rgb_t dark = {40, 38, 58}, white = {255, 240, 220};
  cv_rrect_fill(x, y, w, h, r, st == 3 ? white : st == 2 ? dark : st == 1 ? ACC : alt ? SUB : FAINT);
  text_c(f, x + w / 2, y + h / 2 + (f->d->base * 3 + 4) / 8, label, st == 2 ? EDGE : BG0);
}
