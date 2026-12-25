/* How much a zoom level magnifies the view of a unit. */

#ifndef UNIT_VIEW_SCALING_H
#define UNIT_VIEW_SCALING_H

#include "base_definitions.h"

/* Returns the magnification of a zoom level (field_240, NONE for no zoom). */
real __fastcall unit_zoom_level_scale(long unit_index, short field_240);

#endif
