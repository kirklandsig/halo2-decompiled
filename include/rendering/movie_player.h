/* The movie player opens the game's movies, draws them and closes them again. bink_playback_open_movie starts one,
   with flags for whether it can be skipped and what happens at its end. bink_playback_present_frame draws it and
   bink_playback_end closes it. Playback shares the sound device with voice effects and sound streams. The movie's
   header gives the frame size and timing. */

#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include "base_definitions.h"

/* How a movie plays (bink_playback_open_movie). One more flag, 0x10, stretches the movie over the whole screen. It
   stands in bink_frame_display.cpp, which alone tests it, and none of the settings below has it. */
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

/* The part of s_sound_driver_globals (sound_driver.h) that playback needs: the surround flag and the sound device.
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
extern byte g_immediate_draw_interrupted;  /* a textured quad, such as the movie's, broke into immediate drawing */
extern bool g_main_time_vblank_sync_override;  /* what main_time_is_synced_to_vblank returns during a movie */

/* True when the player is initialized and the decoder is open, even if the frame texture failed. */
bool __fastcall bink_playback_has_open_movie(void);

/* Close the movie, restart the attract mode idle timer and return to the main menu if requested. */
void __fastcall bink_playback_end(void);

/* Closes the movie like bink_playback_end and clears the whole state of the player, also the initialization flag, so
   the player must be set up again before use. */
void bink_playback_shutdown(void);

/* Gives the decoder size bytes from the block that bink_playback_open_movie borrows from the texture cache.
   Allows up to 16 allocations with up to 12 KB of padding after each. Returns NULL if out of space or slots. */
void *__stdcall bink_memory_allocate(unsigned long size);

/* Marks a decoder buffer as free. Its space becomes available again only after the last buffer is free. */
void __stdcall bink_memory_free(void *block);

/* Checks whether the next frame is due and ends a movie that is over or that the player skips. Without vertical sync,
   a synchronous poll waits for the next frame. A skippable movie that can run during a map copy also needs the
   loader's permission to skip. The last frame schedules a close on the next poll unless k_movie_flag_keep_open is
   set. */
void __fastcall bink_playback_poll_frame_and_skip(bool synchronous);

/* Draw the open movie and poll for a skip. Decode on every draw with vertical sync, otherwise wait
   after drawing for the next frame to become due. */
void __fastcall bink_playback_present_frame(void);

/* Open the movie at name and decode the first frame. Requires an initialized player and, during a map
   copy, k_movie_flag_allow_during_map_copy. If the frame texture fails, the decoder can remain open. */
void __fastcall bink_playback_open_movie(char const *name, dword flags);

#endif
