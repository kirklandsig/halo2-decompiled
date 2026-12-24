/* Movie playback shares the sound device with voice effects and sound streams.
   The movie header gives the player the frame size and timing it needs to display the movie. */

#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include "base_definitions.h"

struct s_bink_sound_settings
{
	byte unknown0000;
	bool surround;
	byte unknown0002[0x2ab0 - 0x2];
	void *direct_sound;
};

extern s_bink_sound_settings *g_sound_driver_globals;

/* The frame rate in frames per second is frame_rate divided by frame_rate_divisor. */
struct s_bink_movie
{
	dword width;
	dword height;
	dword frames;
	dword frame_number;
	dword last_frame_number;
	dword frame_rate;
	dword frame_rate_divisor;
};

#endif
