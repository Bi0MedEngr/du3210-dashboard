// Host test: when the Worker's buttons move, the tap regions follow before the page is shown.
// python3 test/layout_test.py 8801 &   then build like skin_test.c and run: layout_test localhost 8801
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
static int fails;
static void check(const char *what, int ok) { printf("%-60s %s\n", what, ok ? "ok" : "FAIL"), fails += !ok; }
static void set(const char *q) { char p[96]; size_t n; snprintf(p, sizeof p, "/set?%s", q), free(http_get(p, &n)); }
static int count(void) { size_t n; char *b = (char *)http_get("/count", &n); int k = b ? (int)strtol(b, NULL, 10) : -1; free(b); return k; }
static int hits(int x) { const char *p = tap_on(x, 5, "games"); return p && !strcmp(p, "game:one"); }
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  snprintf(host, sizeof host, "%s", argv[1]), snprintf(port, sizeof port, "%s", argv[2]);
  snprintf(want, sizeof want, "weather");
  load_layout();
  check("first layout", hits(110) && !strcmp(layout_tag, "one"));
  fetch_page("weather"), fetch_page("games"), fetch_page("clock");
  int c0 = count();
  check("same tag: the layout isn't fetched again", c0 == 1);
  set("tag=two&x=300");
  fetch_page("weather");  // unchanged picture: a 304 carries the tag too
  check("moved: new regions after the next answer", hits(310) && !hits(110) && !strcmp(layout_tag, "two"));
  check("moved: the other pages' old pictures are gone", !page_slot("games")->png && !page_slot("clock")->png);
  check("moved: the page on screen keeps its picture", page_slot("weather")->png != NULL);
  fetch_page("games"), fetch_page("clock"), fetch_page("weather");
  check("then quiet again", count() == c0 + 1 && page_slot("games")->png && page_slot("clock")->png);
  set("tag=three&x=500&ok=0");
  sleep(10);
  fetch_page("games");
  check("layout unreachable: old regions and pages stay", hits(310) && page_slot("clock")->png);
  int c1 = count();
  fetch_page("games");
  check("no second try within 10 s", count() == c1);
  set("ok=1"), sleep(10);
  fetch_page("games");
  check("reachable again: new regions", hits(510) && !strcmp(layout_tag, "three"));
  printf("%d failed\n", fails);
  return fails > 0;
}
