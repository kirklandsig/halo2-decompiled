/* The two lights of the lighting that a script gives to objects. object_set_uses_scripted_lighting turns it on. */

#ifndef SCRIPTED_LIGHTING_H
#define SCRIPTED_LIGHTING_H

#include "base_definitions.h"

/* Set the primary or secondary light of the scripted lighting from pitch and yaw in degrees and three color
   components. The game stores the reverse of the direction given by the angles. The primary light also sets
   the shadow direction to match and sets direction length and shadow intensity to 0.8. */
void __stdcall scripted_lighting_set_primary_light(real pitch, real yaw, real red, real green, real blue);
void __stdcall scripted_lighting_set_secondary_light(real pitch, real yaw, real red, real green, real blue);

#endif
