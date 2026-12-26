/* Movie playback shares the sound device with voice effects and sound streams.
   The movie header gives the player the frame size and timing it needs to display the movie. */

#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include "base_definitions.h"

/* How a movie plays (bink_playback_open_movie). */
#define k_movie_flag_keep_open 1                    /* the last frame does not end it */
#define k_movie_flag_skippable 2
#define k_movie_flag_measures_memory 4              /* checks free memory twice more before the first frame */
#define k_movie_flag_request_main_menu 0x20         /* when it ends */
#define k_movie_flag_allow_during_map_copy 0x100    /* more memory, ignores gamepad changes */
#define k_movie_flag_start_unskippable 0x200        /* until the loading screen allows it */
#define k_movie_flag_ignores_gamepad_changes 0x400  /* a gamepad that comes or goes does not end it */

/* Nothing reads these. */
#define k_movie_flag_unread_8 8
#define k_movie_flag_unread_40 0x40
#define k_movie_flag_unread_80 0x80

/* Playback settings for the two intros, attract mode and credits. */
#define k_intro_movie_flags (k_movie_flag_skippable | k_movie_flag_measures_memory | k_movie_flag_unread_40 | \
	k_movie_flag_unread_80 | k_movie_flag_allow_during_map_copy)
#define k_loading_intro_movie_flags (k_intro_movie_flags | k_movie_flag_start_unskippable)
#define k_attract_movie_flags (k_movie_flag_skippable | k_movie_flag_measures_memory | k_movie_flag_unread_8)
#define k_credits_movie_flags (k_movie_flag_measures_memory | k_movie_flag_unread_8 | \
	k_movie_flag_ignores_gamepad_changes)

/* Playback needs only the surround flag and the device in s_sound_driver_globals (sound_driver.h).
   The channels, voices, listener and effect settings lie between them. */
struct s_bink_sound_settings
{
	byte is_initialized;
	bool surround;
	byte unknown0002[0x2ab0 - 0x2];
	void *direct_sound;
};

/* The open decoder supplies the frame size in pixels and rate in frames per second (rate divided by divisor). */
struct s_bink_movie
{
	dword width;
	dword height;
	dword frames;
	dword frame_number;  /* equals frames on the last frame */
	dword last_frame_number;
	dword frame_rate;
	dword frame_rate_divisor;
};

extern s_bink_sound_settings *g_sound_driver_globals;
extern dword g_attract_mode_idle_start_time;  /* window manager time in milliseconds */
extern byte g_immediate_draw_interrupted;
extern bool g_main_time_vblank_sync_override;

/* True when the player is initialized and the decoder is open, even if the frame texture failed. */
bool __fastcall bink_playback_has_open_movie(void);

/* Close the movie, restart the attract mode idle timer and return to the main menu if requested. */
void __fastcall bink_playback_end(void);

/* Shutdown also clears the initialization flag, so the player must be set up again before use. */
void bink_playback_shutdown(void);

/* Reserve size bytes from the borrowed texture memory. Allow up to 16 allocations, with up to 12 KB
   of padding after each. Return NULL if out of space or allocation slots. */
void *__stdcall bink_memory_allocate(unsigned long size);

/* A freed buffer becomes available again only after the last buffer is free. */
void __stdcall bink_memory_free(void *block);

/* Without vertical sync, a synchronous poll waits for the next frame. A skippable movie that can run
   during a map copy also needs the loader's permission to skip. The last frame schedules a close on
   the next poll unless k_movie_flag_keep_open is set. */
void __fastcall bink_playback_poll_frame_and_skip(bool synchronous);

/* Draw the open movie and poll for a skip. Decode on every draw with vertical sync, otherwise wait
   after drawing for the next frame to become due. */
void __fastcall bink_playback_present_frame(void);

/* Open the movie at name and decode the first frame. Requires an initialized player and, during a map
   copy, k_movie_flag_allow_during_map_copy. If the frame texture fails, the decoder can remain open. */
void __fastcall bink_playback_open_movie(char const *name, dword flags);

#endif
