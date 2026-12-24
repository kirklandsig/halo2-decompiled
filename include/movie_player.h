/* MOVIE_PLAYER.H: the sound settings Bink plays through (movie_player.cpp
   defines g_sound_driver_globals; the voice effects of sound_effects_image.cpp and the sound
   streams of sound_stream_codecs.cpp use its DirectSound object), and the movie
   head the Bink files (movie_player.cpp, bink_frame_display.cpp) read */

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

/* the head of a Bink movie (HBINK) */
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
