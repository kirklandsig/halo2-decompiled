// @flags /O2 /arch:SSE /Gr
/* The main loop measures frame time in vertical blanks, the pauses between two refreshes of the display,
   and converts it to seconds. Start at main_time_advance_frame, which the main loop calls on each unsuspended frame.
   Drawing calls main_time_wait_for_vblank before it shows a picture.
   This file also keeps a millisecond clock that continues across wraps of the system tick count. */

#include "vertical_blank_counts.h"
#include "render_device_settings.h"
#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include <xtl.h>
#include <string.h>
#include "main_frame_timing.h"
#include "render_device.h"
#include "game_state_module_callbacks.h"
#include "movie_player.h"
#include "window_manager_events.h"

enum
{
	k_minimum_vblank_interval = 2,
	k_maximum_late_vblanks = 0x7fff
};

#define k_vblank_history_count 15
#define k_tick_count_high_mask 0xffffffff00000000
#define k_tick_count_wrap 0x100000000
#define k_maximum_frame_seconds 10.0f

/* The high half counts wraps of the 32-bit millisecond clock. */
union u_tick_count
{
	__int64 value;
	struct
	{
		dword low;
		dword high;
	} parts;
};

u_tick_count g_main_time_last_tick_count;

/* The ring holds the last 15 intervals between buffer swaps, measured in vertical blanks.
   The game never reads them back. */
struct s_vblank_history
{
	short next;
	short counts[k_vblank_history_count];
};

struct s_frame_timing
{
	short frame_interval;
	short requested_interval;
	bool frame_due;
	byte unknown05[0x43];
	s_vblank_history history;
};

s_frame_timing g_frame_timing;

// Advances the display's vertical blank count and records the interval between buffer swaps.
// The display calls this on every vertical blank. Only a new swap adds a sample to the history.
// @retail 0x12b2a0
void __cdecl main_vblank_callback(D3DVBLANKDATA *vblank_data)
{
	long count = render_device_count_vblanks(vblank_data);

	if (count > 0)
	{
		g_frame_timing.history.counts[g_frame_timing.history.next] = (short)count;
		g_frame_timing.history.next = (g_frame_timing.history.next + 1) % k_vblank_history_count;
	}
}

// Starts the frame clock and the display callback before the first frame.
// @retail 0x12b070
void main_frame_timing_reset(void)
{
	g_main_time_last_tick_count.parts.low = GetTickCount();
	g_main_time_last_tick_count.parts.high = 0;
	g_main_time_last_frame_target_vblank.low = 0;
	g_main_time_last_frame_target_vblank.high = 0;
	D3DDevice_SetVerticalBlankCallback(main_vblank_callback);
	g_frame_timing.history.next = 0;
	memset(g_frame_timing.history.counts, 0, sizeof(g_frame_timing.history.counts));
}

/* The live count of vertical blanks. The display updates it while the main loop waits, so every read goes
   to memory. g_main_time_last_frame_target_vblank normally holds the last frame's scheduled end,
   which can still be ahead of the display. A checkpoint write or BSP change resets it to the live count.
   Network timers use it too. link_connection.cpp defines it. */
#define VBLANK_COUNT (*(__int64 volatile *)&g_vertical_blank_counts.current.value)

__int64 g_main_time_wait_begin_vblank_count;
__int64 g_main_time_wait_end_vblank_count;

/* Waits for the last frame's scheduled end and records whether the frame is on time.
   The wait ends one blank before the target so the buffers can swap on the next blank.
   At the start and end of the wait, the game records the next blank by adding one to the live count.
   A late frame leaves frame_due in g_frame_timing clear.
   The game only writes frame_due and g_main_time_wait_begin_vblank_count and never reads them. */
// @retail 0x12b2e0
void main_time_wait_for_vblank(void)
{
	__int64 vblanks_past_target;
	short late_vblanks;

	g_main_time_wait_begin_vblank_count = VBLANK_COUNT + 1;
	// The repeated test matches the original's code. The display callback can advance the count between reads.
	if (VBLANK_COUNT < g_main_time_last_frame_target_vblank.value - 1)
	{
		while (VBLANK_COUNT < g_main_time_last_frame_target_vblank.value - 1)
		{
		}
	}
	g_main_time_wait_end_vblank_count = VBLANK_COUNT + 1;
	vblanks_past_target = g_main_time_wait_end_vblank_count - g_main_time_last_frame_target_vblank.value;
	late_vblanks = (short)(vblanks_past_target < 0 ? 0 : (vblanks_past_target > k_maximum_late_vblanks ?
		k_maximum_late_vblanks : vblanks_past_target));
	if (g_frame_timing.frame_interval > 0 && !late_vblanks)
	{
		g_frame_timing.frame_due = true;
	}
	else
	{
		g_frame_timing.frame_due = false;
	}
}

// Returns true if frames should follow the display's vertical blanks. That needs a running game and
// a display interval. Movie playback can then override the answer.
// @retail 0x12b3c0
bool main_time_is_synced_to_vblank(void)
{
	bool result = true;

	if (!g_runtime_device_configuration.interval)
	{
		result = false;
	}
	else
	{
		if (!g_current_game)
		{
			return false;
		}
		short game_running = g_current_game->is_running;
		if (!game_running)
		{
			return false;
		}
		if (g_main_time_vblank_sync_overridden)
		{
			result = g_main_time_vblank_sync_override;
		}
	}
	return result;
}

short g_video_refresh_rate;
long g_main_time_last_game_time;
__int64 g_main_time_last_update_vblank_count;

/* Schedules the end of the next frame and returns the time from the last target to it in seconds,
   limited to the range 0 to 10. The next interval starts at the later of the last target and
   the first blank after the wait. If the display has passed the new target, its count takes precedence. */
// @retail 0x12b0e0
real main_time_advance_frame(void)
{
	real frame_seconds;
	// The two clock reads match the original's code. Only the second supplies the saved millisecond timestamp.
	dword now = GetTickCount();
	__int64 base_vblank = g_main_time_last_frame_target_vblank.value > g_main_time_wait_end_vblank_count ?
		g_main_time_last_frame_target_vblank.value : g_main_time_wait_end_vblank_count;
	__int64 target_vblank;
	__int64 extended_milliseconds;
	long game_time;
	long rate;
	real elapsed;

	if (g_current_game && g_current_game->is_running)
		game_time = g_game_time_globals->game_time;
	else
		game_time = 0;

	target_vblank = base_vblank;
	if (main_time_is_synced_to_vblank())
	{
		g_frame_timing.requested_interval = g_runtime_device_configuration.interval;
		// Gameplay, the main menu and the Press Start screen all require at least two blanks.
		if (g_current_game->is_running && (g_current_game->game_mode != _game_mode_main_menu ||
			window_manager_main_menu_focused()))
			g_frame_timing.requested_interval = g_frame_timing.requested_interval > k_minimum_vblank_interval ?
				g_frame_timing.requested_interval : k_minimum_vblank_interval;
		g_frame_timing.frame_interval = g_frame_timing.requested_interval;
		target_vblank = base_vblank + g_frame_timing.frame_interval;
	}

	// Carry a wrap of the millisecond clock into the high half of the timestamp.
	now = GetTickCount();
	extended_milliseconds = now;
	extended_milliseconds |= g_main_time_last_tick_count.value & k_tick_count_high_mask;
	if (extended_milliseconds < g_main_time_last_tick_count.value)
		extended_milliseconds += k_tick_count_wrap;

	if (VBLANK_COUNT > target_vblank)
		target_vblank = VBLANK_COUNT;
	rate = g_video_refresh_rate;
	// The display runs at 50 or 60 Hz. An unknown rate defaults to 60 Hz.
	if (rate <= 0)
		rate = k_default_video_refresh_rate;
	real frequency = rate;
	elapsed = (real)(target_vblank - g_main_time_last_frame_target_vblank.value) / frequency;
	frame_seconds = 0.0f > elapsed ? 0.0f : (elapsed > k_maximum_frame_seconds ? k_maximum_frame_seconds : elapsed);

	g_main_time_last_game_time = game_time;
	g_main_time_last_frame_target_vblank.value = target_vblank;
	g_main_time_last_tick_count.value = extended_milliseconds;
	g_main_time_last_update_vblank_count = VBLANK_COUNT;
	return frame_seconds;
}
