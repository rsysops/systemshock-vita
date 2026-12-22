#ifndef __SLIDERBAR_H
#define __SLIDERBAR_H

// The in-game menu's bars (sliders in wrapper.c): the handle's pixel, 0 to
// span, against the setting's value, 0 to maxval. Both ways round to the
// nearest, so the ends are exact and a pixel touched opens the same pixel
// again. A bar narrower than its values (Double-click: 65535 over 38 px)
// can't give every value: its default may fall between two pixels, so the
// default's mark (the pixel nearest it) gives the default itself.

// bars of up to this many steps move one value a D-pad press (the look
// speeds); the others move OPANEL_SLIDER_STEP pixels
#define SLIDERBAR_FINE_MAX 25

// the pixel nearest a value
static inline unsigned int sliderbar_pos(unsigned int val, unsigned int maxval, unsigned int span) {
    if (val > maxval)
        val = maxval;
    return (unsigned int)(((unsigned long long)val * span + maxval / 2) / maxval);
}

// the value at a pixel: the default on its mark (basepos), else the nearest
static inline unsigned int sliderbar_val(unsigned int pos, unsigned int maxval, unsigned int span,
                                         unsigned int basepos, unsigned int defval) {
    unsigned int val;

    if (pos == basepos)
        return defval;
    val = (unsigned int)(((unsigned long long)pos * maxval + span / 2) / span);
    return val > maxval ? maxval : val;
}

static inline int sliderbar_fine(unsigned int maxval) { return maxval <= SLIDERBAR_FINE_MAX; }

#endif // __SLIDERBAR_H
