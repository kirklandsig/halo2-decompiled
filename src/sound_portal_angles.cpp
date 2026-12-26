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

#define k_full_turn 6.2831855f
#define k_minimum_environment_radius 0.001f

// Finds the azimuth range, scale and offset in the listener's axes. With reverse set, the listener is inside
// the environment and the portal leads out of it. Without a portal, or with the portal at least radius away,
// the range is the full circle, at scale 1 inside the environment and 0 outside.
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
			angles->lower_azimuth = azimuth - half_width;
			angles->upper_azimuth = azimuth + half_width;
			if (angles->lower_azimuth < -k_full_turn)
			{
				angles->lower_azimuth += k_full_turn;
				angles->upper_azimuth += k_full_turn;
			}
			else if (angles->upper_azimuth > k_full_turn)
			{
				angles->lower_azimuth -= k_full_turn;
				angles->upper_azimuth -= k_full_turn;
			}

			// The direction is unnormalized, so a height over one unit gives a negative scale.
			if (reverse)
				angles->offset = (real)((1.0f + fabs(ratio)) * 0.5f);
			else
				angles->offset = (real)((1.0f - fabs(ratio)) * 0.5f);
			angles->offset = (real)(fabs(direction.k) * angles->offset);
			angles->scale = (real)(1.0f - fabs(direction.k));
			return;
		}
	}

	angles->lower_azimuth = 0.0f;
	angles->upper_azimuth = k_full_turn;
	angles->scale = reverse ? 1.0f : 0.0f;
	angles->offset = 0.0f;
}
