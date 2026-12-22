// Checks the volumes' arithmetic: that a volume kept in a quest variable
// (VOLUME_TO_QVAR, miscqvar.h) reads back as itself (QVAR_TO_VOLUME), for every
// volume a bar can give and every one from 50 up, where the old rounding lost one
// (72 came back 71); and that the stretched music bar's end plays every channel
// volume as the old default, 75, did (MUSIC_VOLUME_PLAYED, Prefs.h).

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "fix.h"
#include "lg.h"
#include "miscqvar.h"
#include "Prefs.h"

#define OLD_VOLUME_TO_QVAR(x) ((x) * (x) / 100)

static int failures = 0;

static void check_round_trip(int vol, const char *why) {
    int back = QVAR_TO_VOLUME(VOLUME_TO_QVAR(vol));
    if (back != vol) {
        printf("  %d (%s) comes back %d\n", vol, why, back);
        failures++;
    }
}

int main(void) {
    for (int q = 0; q <= 100; q++)
        check_round_trip(QVAR_TO_VOLUME(q), "a bar's");
    for (int vol = 50; vol <= 100; vol++)
        check_round_trip(vol, "from 50 up");
    for (int q = 0; q <= 100; q++)
        if (VOLUME_TO_QVAR(QVAR_TO_VOLUME(q)) > 100) {
            printf("  quest variable %d goes over 100\n", q);
            failures++;
        }

    // the old rounding, to show what the test catches
    int old = QVAR_TO_VOLUME(OLD_VOLUME_TO_QVAR(72));
    if (old != 71) {
        printf("  the old rounding gives %d for 72, not 71: the test proves nothing\n", old);
        failures++;
    }

    for (int chan = 0; chan <= 127; chan++) {
        int was = chan * 75 / 100, now = MUSIC_VOLUME_PLAYED(chan, MUSIC_VOLUME_DEFAULT);
        if (now != was) {
            printf("  channel volume %d plays %d at the bar's default, %d before\n", chan, now, was);
            failures++;
        }
        if (MUSIC_VOLUME_PLAYED(chan, 0) != 0) {
            printf("  channel volume %d isn't silent at 0\n", chan);
            failures++;
        }
    }

    printf("%s\n", failures ? "FAILED" : "OK");
    return failures != 0;
}
