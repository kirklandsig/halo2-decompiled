// @flags /O2 /arch:SSE /Gr
/* Works out from which directions a listener hears a sound environment that lies behind a cluster portal.
   The angles turn and widen as the listener comes up to the portal and passes through it. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

/* A portal between two clusters: a disk around the opening. */
struct s_sound_portal
{
	short clusters[2];
	long plane_index;
	point3f center;
	real radius;
	byte unknown18[0xc];
};

struct s_sound_portal_bsp
{
	byte unknown00[0x60];
	s_sound_portal *portals;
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

struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);
real arccosine_clamped(real cosine);

// Finds the azimuth range and the scales in the listener's axes. With reverse set, the listener is inside
// the environment and the portal leads out of it. Without a portal, or with the portal at least radius away,
// the range is the full circle, at horizontal scale 1 inside the environment and 0 outside.
// @retail 0x18ab70
void sound_portal_compute_angles(s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index, point3f const *point, real radius, bool reverse, s_sound_portal_angles *angles)
{
	/* Written this way to match the original's code. */
	point3f const *const *point_reference = &point;
	if (portal_index != NONE)
	{
		s_sound_portal const *portal = &bsp->portals[portal_index];
		vector3f direction;
		direction.i = (*point_reference)->x - portal->center.x;
		direction.j = (*point_reference)->y - portal->center.y;
		direction.k = (*point_reference)->z - portal->center.z;
		real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)bsp, (s_bsp3d_disk const *)portal, *point_reference);
		real i = direction.i;
		real j = direction.j;
		real k = direction.k;
		direction.i = listener->rotation.forward.k * k + listener->rotation.forward.j * j + listener->rotation.forward.i * i;
		direction.j = listener->rotation.left.k * k + listener->rotation.left.j * j + listener->rotation.left.i * i;
		direction.k = listener->rotation.up.k * k + listener->rotation.up.j * j + listener->rotation.up.i * i;
		if (radius > distance)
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
			real ratio = distance / (radius > 0.001f ? radius : 0.001f);
			ratio = ratio < -1.0f ? -1.0f : (ratio > 1.0f ? 1.0f : ratio);
			/* The half width is a quarter turn at the portal. Inside, it grows toward half a turn.
			   Outside, the wider of the sphere and disk angles fades toward zero. */
			real sphere_angle = arccosine_clamped(ratio);
			real disk_angle = (real)atan2(portal->radius, distance);
			real azimuth = (real)atan2(direction.j, direction.i);
			real angle;
			if (reverse)
				angle = sphere_angle;
			else
			{
				real fade = (real)(1.0f - fabs(ratio));
				fade = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
				angle = (disk_angle > sphere_angle ? disk_angle : sphere_angle) * fade;
			}
			angles->lower = azimuth - angle;
			angles->upper = azimuth + angle;
			if (angles->lower < -6.2831855f)
			{
				angles->lower += 6.2831855f;
				angles->upper += 6.2831855f;
			}
			else if (angles->upper > 6.2831855f)
			{
				angles->lower -= 6.2831855f;
				angles->upper -= 6.2831855f;
			}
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
	angles->upper = 6.2831855f;
	angles->horizontal_scale = reverse ? 1.0f : 0.0f;
	angles->vertical_scale = 0.0f;
}
