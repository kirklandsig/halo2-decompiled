/* Motion of the camera after a hit. */

#ifndef CAMERA_DAMAGE_SETTINGS_H
#define CAMERA_DAMAGE_SETTINGS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The local camera applies the kick along its direction with a random sideways offset. */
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

/* The local camera mixes a periodic wave with random motion and fades both together. */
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
			real wave_share;	/* how much of the strength follows the wave, 0 to 1 */
		};
	};
};
CHECK_SIZE(s_camera_shake_settings, 0x1c);

#endif
