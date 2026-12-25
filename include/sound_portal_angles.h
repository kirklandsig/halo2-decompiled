/* Works out from which directions a listener hears a sound environment that lies behind a cluster portal. */

#ifndef SOUND_PORTAL_ANGLES_H
#define SOUND_PORTAL_ANGLES_H

#include "base_definitions.h"

struct s_sound_listener_rotation;
struct s_sound_portal_bsp;
union point3f;
struct s_sound_portal_angles;

/* Finds the azimuth range and the scales in the listener's axes. */
void __fastcall sound_portal_compute_angles(
	s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index,
	point3f const *point, real radius, bool reverse, s_sound_portal_angles *angles);

#endif
