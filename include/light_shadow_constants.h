/* A projected light needs a shadow map sized to its beam. */

#ifndef LIGHT_SHADOW_CONSTANTS_H
#define LIGHT_SHADOW_CONSTANTS_H

#include "base_definitions.h"

/* The matrix supplies the light frame, state holds the beam shape and tag holds the light definition.
   Depth scales by the inverse of the far distance. Only projection mode 1 includes the origin offset. */
void __fastcall light_shadow_set_constants(byte const *matrix, byte const *state, byte const *tag);

#endif
