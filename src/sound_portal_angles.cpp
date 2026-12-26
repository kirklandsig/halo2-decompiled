// @flags /O2 /arch:SSE /Gr
/* Works out from which directions a listener hears a sound environment that lies behind a cluster portal.
   The angles turn and widen as the listener comes up to the portal and passes through it. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "sound_portal_angles.h"
#include "structure_cluster_portals.h"
#include "clamped_arccosine.h"
#include "structure_geometry.h"

struct s_sound_portal_bsp
{
	byte unknown00[0x60];
	s_structure_portal *portals;
};

struct s_sound_listener_rotation
{
	byte unknown00[0xc];
	matrix3x3 rotation;
};

/* The azimuths bound the audible arc in radians. Within range, the scales use the absolute vertical
   offset of the portal center in listener space. The direction is not normalized, so the horizontal
   scale can be negative when the offset exceeds one unit. */
struct s_sound_portal_angles
{
	real lower;
	real upper;
	real horizontal_scale;
	real vertical_scale;
};

#define k_full_turn 6.2831855f
#define k_minimum_environment_radius 0.001f

// Finds the azimuth range and the scales in the listener's axes. With reverse set, the listener is inside
// the environment and the portal leads out of it. Without a portal, or with the portal at least radius away,
// the range is the full circle, at horizontal scale 1 inside the environment and 0 outside.
// @retail 0x18ab70
void sound_portal_compute_angles(s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index,
	point3f const *point, real environment_radius, bool reverse, s_sound_portal_angles *angles)
{
	/* point_reference holds the address of the listener's position pointer to match the original's code. */
	point3f const *const *point_reference = &point;
	if (portal_index != NONE)
	{
		// Measure distance to the disk, but take the direction from its center.
		s_structure_portal const *portal = &bsp->portals[portal_index];
		vector3f direction;
		direction.i = (*point_reference)->x - portal->center.x;
		direction.j = (*point_reference)->y - portal->center.y;
		direction.k = (*point_reference)->z - portal->center.z;
		real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)bsp,
			(s_bsp3d_disk const *)portal, *point_reference);

		// Project onto the listener axes before choosing which way the arc faces.
		real i = direction.i;
		real j = direction.j;
		real k = direction.k;
		direction.i = listener->rotation.forward.k * k + listener->rotation.forward.j * j + listener->rotation.forward.i * i;
		direction.j = listener->rotation.left.k * k + listener->rotation.left.j * j + listener->rotation.left.i * i;
		direction.k = listener->rotation.up.k * k + listener->rotation.up.j * j + listener->rotation.up.i * i;

		if (environment_radius > distance)
		{
			/* The arc faces away from the portal inside the environment and toward it outside. */
			if (reverse)
				distance = -distance;
			else
			{
				direction.i = -direction.i;
				direction.j = -direction.j;
				direction.k = -direction.k;
			}
			real ratio = distance / (environment_radius > k_minimum_environment_radius ? environment_radius : k_minimum_environment_radius);
			ratio = ratio < -1.0f ? -1.0f : (ratio > 1.0f ? 1.0f : ratio);

			/* The half width is a quarter turn at the portal. Inside, it grows toward half a turn.
			   Outside, the wider of the sphere and disk angles fades toward zero. */
			real sphere_angle = arccosine_clamped(ratio);
			real disk_angle = (real)atan2(portal->radius, distance);
			real azimuth = (real)atan2(direction.j, direction.i);
			real half_width;
			if (reverse)
				half_width = sphere_angle;
			else
			{
				real fade = (real)(1.0f - fabs(ratio));
				fade = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
				half_width = (disk_angle > sphere_angle ? disk_angle : sphere_angle) * fade;
			}

			// Wrap both ends together so the arc stays continuous.
			angles->lower = azimuth - half_width;
			angles->upper = azimuth + half_width;
			if (angles->lower < -k_full_turn)
			{
				angles->lower += k_full_turn;
				angles->upper += k_full_turn;
			}
			else if (angles->upper > k_full_turn)
			{
				angles->lower -= k_full_turn;
				angles->upper -= k_full_turn;
			}

			// The driver uses vertical_scale as a common offset. horizontal_scale controls how much
			// each speaker's gain differs from that offset according to its overlap with the arc.
			if (reverse)
				angles->vertical_scale = (real)((1.0f + fabs(ratio)) * 0.5f);
			else
				angles->vertical_scale = (real)((1.0f - fabs(ratio)) * 0.5f);
			angles->vertical_scale = (real)(fabs(direction.k) * angles->vertical_scale);
			angles->horizontal_scale = (real)(1.0f - fabs(direction.k));
			return;
		}
	}

	angles->lower = 0.0f;
	angles->upper = k_full_turn;
	angles->horizontal_scale = reverse ? 1.0f : 0.0f;
	angles->vertical_scale = 0.0f;
}
