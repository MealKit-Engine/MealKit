// Vendored copy of module-script v0.1.0; change it in that repo (tools\module.ps1 update), not here.
// A small view script: counts "Hit" events, shows the count as the value "hits" (for a UI label), and echoes a reaction.
#include "mk.h"

static int hits;

MK_EXPORT("mk_init") void init(void) { mk_log(MK_STR("hit counter ready")); }

MK_EXPORT("mk_on_feedback") void on_feedback(const char* kind, int length, int player) {
    (void)player;
    if (length != 3 || kind[0] != 'H' || kind[1] != 'i' || kind[2] != 't') return;
    ++hits;
    char text[12];
    int n = 0, v = hits;
    char digits[12];
    do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    for (int i = 0; i < n; ++i) text[i] = digits[n - 1 - i];
    mk_set_value(MK_STR("hits"), text, n);
    mk_play_feedback(MK_STR("Hit.echo"));
}
