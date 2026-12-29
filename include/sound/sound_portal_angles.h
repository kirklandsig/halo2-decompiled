/* Works out from which directions a listener hears a sound environment that lies behind a cluster portal. */

#ifndef SOUND_PORTAL_ANGLES_H
#define SOUND_PORTAL_ANGLES_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sound_listener_rotation;
struct s_structure_bsp_tag;
union point3f;

/* The arc from which the listener hears an environment, and how much its direction matters. The azimuths bound the
   arc in radians. For each speaker the driver takes the fraction of its sector that the arc covers, scales its
   difference from offset by scale and adds offset again. The result times the environment's fade is the speaker's
   gain. */
struct s_sound_portal_angles
{
	real lower_azimuth;
	real upper_azimuth;
	real scale;
	real offset;
};
CHECK_SIZE(s_sound_portal_angles, 0x10);

/* A sound environment is the reverb of a part of the level. It fades in or out over transition_time seconds.
   fade runs from 0 to 1. */
struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;  /* reverb tag or NONE */
	s_sound_portal_angles angles;
};
CHECK_SIZE(s_sound_environment, 0x1c);
CHECK_OFFSET(s_sound_environment, angles, 0xc);

/* Writes the arc from which the listener hears an environment through a portal.
   listener supplies the listener's axes and point its world position.
   environment_radius is measured in world units from the portal disk. reverse is set inside the environment,
   where the arc faces away from the portal.
   Within range, scale and offset depend on the portal center's absolute height in listener space.
   Scale is one minus that height and can be negative. For portal_index NONE or a portal at least environment_radius
   away, gives a full circle with offset zero and scale 1 inside, 0 outside. */
void __fastcall sound_portal_compute_angles(
	s_sound_listener_rotation const *listener, s_structure_bsp_tag const *bsp, long portal_index,
	point3f const *point, real environment_radius, bool reverse, s_sound_portal_angles *angles);

#endif
