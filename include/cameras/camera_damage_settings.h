/* Describes how the camera moves after a hit. Both fade_curve fields select an e_transition_curve.
   The shake's wave_curve selects an e_periodic_curve. See curve_tables.h for both sets of curves. */

#ifndef CAMERA_DAMAGE_SETTINGS_H
#define CAMERA_DAMAGE_SETTINGS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A hit briefly pushes the view along the horizontal hit direction relative to the player's facing.
   The view turns about a horizontal axis perpendicular to that direction. A random offset also
   moves the view at right angles to the push. */
struct s_camera_kick_settings
{
	real duration;	/* in seconds, in ticks while the kick runs */
	short fade_curve;
	byte unknown06[2];
	real angle;  /* Radians. */
	real distance;  /* World units along the kick. */
	/* the bounds of the random offset to the side */
	real smallest_offset;
	real largest_offset;
};
CHECK_SIZE(s_camera_kick_settings, 0x18);

/* The local camera moves and turns at random. A periodic wave changes the strength of that motion
   as the shake fades. values spans all seven 32-bit words of the record, and no code reads it. */
struct s_camera_shake_settings
{
	enum { k_camera_shake_word_count = 7 };

	union
	{
		real values[k_camera_shake_word_count];
		struct
		{
			real duration;	/* in seconds */
			short fade_curve;
			byte unknown06[2];
			real distance;  /* World units. */
			real angle;  /* Radians. */
			short wave_curve;
			byte unknown12[2];
			real wave_period;	/* in seconds */
			real wave_share;	/* Fraction of the strength that the wave scales, from 0 to 1. */
		};
	};
};
CHECK_SIZE(s_camera_shake_settings, 0x1c);

#endif
