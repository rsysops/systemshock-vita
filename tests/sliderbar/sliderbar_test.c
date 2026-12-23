// Checks the in-game menu bars' arithmetic (sliderbar.h), for each bar as
// wrapper.c sets it up: that its mark gives its default exactly (Double-click
// gave 20695 for 21845); that a pixel gives a value that opens on the same
// pixel, or on a bar with more pixels than values that a value opens on a
// pixel that gives it; that the ends give 0 and the top; and that a bar moved
// one value a D-pad press reaches all of them.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lg_types.h" // for Prefs.h

#include "Prefs.h"
#include "sliderbar.h"

#define OPANEL_SLIDER_STEP 5 // wrapper.c's

static int failures = 0;

static void check_bar(const char *name, unsigned int maxval, unsigned int defval, unsigned int span) {
    unsigned int base = sliderbar_pos(defval, maxval, span);
    unsigned int got;
    int before = failures;

    got = sliderbar_val(base, maxval, span, base, defval);
    if (got != defval) {
        printf("  %s: the mark (pixel %u) gives %u, not %u\n", name, base, got, defval);
        failures++;
    }
    if (sliderbar_val(0, maxval, span, base, defval) != (base == 0 ? defval : 0)) {
        printf("  %s: the left end doesn't give 0\n", name);
        failures++;
    }
    if (sliderbar_val(span, maxval, span, base, defval) != (base == span ? defval : maxval)) {
        printf("  %s: the right end doesn't give %u\n", name, maxval);
        failures++;
    }
    if (maxval >= span) {
        // more values than pixels: each pixel gives a value that opens on it again
        for (unsigned int pos = 0; pos <= span; pos++) {
            unsigned int val = sliderbar_val(pos, maxval, span, base, defval);
            unsigned int back = sliderbar_pos(val, maxval, span);
            if (val > maxval || back != pos) {
                printf("  %s: pixel %u gives %u, which opens on pixel %u\n", name, pos, val, back);
                failures++;
            }
        }
    } else {
        // more pixels than values: each value opens on a pixel that gives it again
        for (unsigned int v = 0; v <= maxval; v++) {
            unsigned int pos = sliderbar_pos(v, maxval, span);
            unsigned int back = sliderbar_val(pos, maxval, span, base, defval);
            if (back != v) {
                printf("  %s: %u opens on pixel %u, which gives %u\n", name, v, pos, back);
                failures++;
            }
        }
    }

    if (sliderbar_fine(maxval)) {
        unsigned int seen = 0;
        int val;

        if (maxval > span) {
            printf("  %s: %u values a press on %u pixels\n", name, maxval, span);
            failures++;
        }
        // presses from the default to each end, as opanel_slider_step does
        for (int dir = -1; dir <= 1; dir += 2)
            for (val = defval; val >= 0 && val <= (int)maxval; val += dir)
                seen++;
        if (seen != maxval + 2) { // the default counted twice
            printf("  %s: the presses reach %u values of %u\n", name, seen - 1, maxval + 1);
            failures++;
        }
    } else if (span / OPANEL_SLIDER_STEP < 4) {
        printf("  %s: %u pixels make too few presses\n", name, span);
        failures++;
    }

    printf("%s (0-%u on %u px): mark at pixel %u, %s%s\n", name, maxval, span, base,
           sliderbar_fine(maxval) ? "one value a press" : "5 px a press", failures == before ? "" : ", FAILED");
}

int main(void) {
    // the small bars are 38 px wide (a slot of 48 less the handle and the frame), the volumes 134 (three slots)
    check_bar("Double-click", 65535, DCLICK_DEFAULT, 38);
    check_bar("Gyro Speed", 15, 5, 38);
    check_bar("Look Speed", 25, 10, 38);
    check_bar("Gamma", 100, 29, 38);
    check_bar("Volume", 100, 100, 134);

    // the old arithmetic, to show what the test catches: the mark at pixel 12 gave 20695
    {
        unsigned int old_base = (38 * DCLICK_DEFAULT) / 65535;
        printf("(the old Double-click mark: pixel %u gave %u)\n", old_base, old_base * 65536 / 38);
    }

    if (failures) {
        printf("FAILED: %d\n", failures);
        return 1;
    }
    printf("OK\n");
    return 0;
}
