// The music visualizer. See viz.c.
#include <stdint.h>
enum { VIZ_FULL = 1, VIZ_WAVE = 2 };        // what a look asks for: in place of the album art, or a strip
enum { VIZ_WARP, VIZ_BARS, VIZ_SCOPE, VIZ_MODES };
#define VIZ_MAXW 340
#define VIZ_MAXH 340
void viz_song(const char *id);              // Spotify's id for the song; the same one always looks the same
// Draws one frame, w x h of 0xRRGGBB, over bg. ink: the wave's color. Returns 0 once it has come to rest.
int viz_frame(uint32_t *px, const uint32_t *bg, int w, int h, int kind, int mode, const uint8_t *ink, int pos_ms, int dur_ms, int playing, double t);
