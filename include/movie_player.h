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

bool __fastcall bink_playback_has_open_movie(void);

/* Playback restarts the attract mode idle timer when it ends. Flag 0x20 also requests the main menu. */
void __fastcall bink_playback_end(void);

/* Shutdown also clears the initialization flag, so the player must be set up again before use. */
void bink_playback_shutdown(void);

/* bink_playback_register_memory_callbacks registers this allocator and bink_memory_free. */
void *__stdcall bink_memory_allocate(unsigned long size);

/* A freed buffer becomes available again only after the last buffer is free. */
void __stdcall bink_memory_free(void *block);

/* Without vertical sync, the synchronous poll waits for the next frame. Flag 2 allows skipping. With 0x100
   set, the loader must also allow it. Unless flag 1 is set, the last frame marks the movie for closing
   on the next poll. */
void __fastcall bink_playback_poll_frame_and_skip(bool synchronous);

/* With vertical sync, every presentation advances the movie by one frame. Otherwise the poll after drawing
   waits for the next frame and requests a decode for the next draw. */
void __fastcall bink_playback_present_frame(void);

/* Opening a movie sets up sound and decodes the first frame. */
void __fastcall bink_playback_open_movie(char const *name, dword flags);

extern dword g_attract_mode_idle_start_time;
extern byte g_immediate_draw_interrupted;
extern byte g_main_time_vblank_sync_override;

#endif
