// Glow, for looks made of light (Cyberpunk): everything bright shines on what is around it.
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef struct { int x, y, w, h; } glow_box_t;
// Adds to dst what the bright parts of src give off (both RGB, w x h; may be the same picture).
// skip: pictures in it that don't shine. Returns 0 if there was no memory for it.
int glow_add(uint8_t *dst, const uint8_t *src, int w, int h, const glow_box_t *skip, int nskip);
// The pictures a page asks to leave out: its "raw" text chunk, "x y w h" each.
int glow_skips(const uint8_t *png, size_t n, glow_box_t *out, int max);
// For letters: h rows of w coverage bytes, m wider on every side, blurred (out: (w + 2m) x (h + 2m)).
void glow_halo(const uint8_t *a, int stride, int w, int h, int m, uint8_t *out, int ostride);
