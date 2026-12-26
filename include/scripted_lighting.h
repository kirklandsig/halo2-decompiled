/* The two lights of the lighting that a script gives to objects. object_set_uses_scripted_lighting turns it on. */

#ifndef SCRIPTED_LIGHTING_H
#define SCRIPTED_LIGHTING_H

#include "base_definitions.h"

/* Both lights take pitch and yaw in degrees followed by three color components.
   The game stores the reverse of the direction given by the angles. */
void __stdcall scripted_lighting_set_primary_light(real pitch, real yaw, real red, real green, real blue);
void __stdcall scripted_lighting_set_secondary_light(real pitch, real yaw, real red, real green, real blue);

#endif
