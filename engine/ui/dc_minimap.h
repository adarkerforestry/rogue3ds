/* The level on the bottom screen, in tiny letters and marks. */
#ifndef DC_MINIMAP_H
#define DC_MINIMAP_H

#include <stdbool.h>

#include "dc_view.h"

typedef struct {
    int palette, symbols;
    float glow;
    bool blink; /* the hero's mark is lit */
    bool whole; /* the whole level, when it doesn't fit otherwise */
} PlayLook;

bool minimap_fits(const Map *m); /* no need to choose between a part of the level and all of it */
/* beside: room is left on the right for what stands beside the map. */
void minimap_draw(const Map *m, const PlayLook *p, bool beside);

#endif
