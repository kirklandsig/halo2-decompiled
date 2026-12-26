/* Works out from which directions a listener hears a sound environment that lies behind a cluster portal. */

#ifndef SOUND_PORTAL_ANGLES_H
#define SOUND_PORTAL_ANGLES_H

#include "base_definitions.h"

struct s_sound_listener_rotation;
struct s_sound_portal_bsp;
union point3f;
struct s_sound_portal_angles;

/* Write the audible arc in radians. Measure radius in world units from the portal disk.
   Set reverse inside the environment, where the arc faces away from the portal.
   Within range, both scales use the portal center's absolute height in listener space.
   Horizontal scale is one minus that height and can be negative. For portal_index NONE or a
   portal at least radius away, use a full circle with zero vertical scale and horizontal scale 1 inside, 0 outside. */
void __fastcall sound_portal_compute_angles(
	s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index,
	point3f const *point, real radius, bool reverse, s_sound_portal_angles *angles);

#endif
