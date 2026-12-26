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

/* Playback restarts the attract mode idle timer when it ends. k_movie_flag_request_main_menu also requests the main
   menu. */
void __fastcall bink_playback_end(void);

/* Shutdown also clears the initialization flag, so the player must be set up again before use. */
void bink_playback_shutdown(void);

/* bink_playback_register_memory_callbacks registers this allocator and bink_memory_free. */
void *__stdcall bink_memory_allocate(unsigned long size);

/* A freed buffer becomes available again only after the last buffer is free. */
void __stdcall bink_memory_free(void *block);

/* Without vertical sync, the synchronous poll waits for the next frame. k_movie_flag_skippable allows
   skipping. With k_movie_flag_allow_during_map_copy set, the loader must also allow it. Unless k_movie_flag_keep_open is
   set, the last frame marks the movie for closing on the next poll. */
void __fastcall bink_playback_poll_frame_and_skip(bool synchronous);

/* With vertical sync, every presentation advances the movie by one frame. Otherwise the poll after drawing
   waits for the next frame and requests a decode for the next draw. */
void __fastcall bink_playback_present_frame(void);

/* How a movie plays (bink_playback_open_movie). */
#define k_movie_flag_keep_open 1                    /* the last frame does not end it */
#define k_movie_flag_skippable 2
#define k_movie_flag_measures_memory 4              /* counts the free memory once more as it opens */
#define k_movie_flag_request_main_menu 0x20         /* when it ends */
#define k_movie_flag_allow_during_map_copy 0x100    /* also gives it more memory, and works like the next but one */
#define k_movie_flag_start_unskippable 0x200        /* until the loading screen allows it */
#define k_movie_flag_ignores_gamepad_changes 0x400  /* a gamepad that comes or goes does not end it */

/* Nothing reads these. */
#define k_movie_flag_unread_8 8
#define k_movie_flag_unread_40 0x40
#define k_movie_flag_unread_80 0x80

/* The game's movies: the intro from the main menu and from the loading screen, the attract movie and the credits. */
#define k_intro_movie_flags (k_movie_flag_skippable | k_movie_flag_measures_memory | k_movie_flag_unread_40 | \
	k_movie_flag_unread_80 | k_movie_flag_allow_during_map_copy)
#define k_loading_intro_movie_flags (k_intro_movie_flags | k_movie_flag_start_unskippable)
#define k_attract_movie_flags (k_movie_flag_skippable | k_movie_flag_measures_memory | k_movie_flag_unread_8)
#define k_credits_movie_flags (k_movie_flag_measures_memory | k_movie_flag_unread_8 | k_movie_flag_ignores_gamepad_changes)

/* Opening a movie sets up sound and decodes the first frame. */
void __fastcall bink_playback_open_movie(char const *name, dword flags);

extern dword g_attract_mode_idle_start_time;
extern byte g_immediate_draw_interrupted;
extern byte g_main_time_vblank_sync_override;

#endif
