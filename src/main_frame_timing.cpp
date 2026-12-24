// @flags /O2 /arch:SSE /Gr
#include "counters_storage.h"
#include "device_setup_storage.h"
/* MAIN_FRAME_TIMING.CPP: the main loop's timing: the time it started, and the
   lengths of the last 15 vertical blanks reported by the rasterizer */

#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include <xtl.h>
#include <string.h>

long __fastcall render_device_count_vblanks(void const *data);

extern s_connection_counter g_main_time_last_frame_vblank_count;
extern byte g_main_time_vblank_sync_overridden;
extern byte g_main_time_vblank_sync_override;

/* the tick count, carried past its wrap to 64 bits */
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
/* the lengths of the last vertical blanks, a ring of 15 */
struct s_vblank_history
{
	short next;
	short counts[15];
};

/* the frame's interval in vertical blanks, the interval the game asks for,
   whether a frame is due, and the vertical blank history */
struct s_frame_timing
{
	short frame_interval;
	short requested_interval;
	bool frame_due;
	byte unknown05[0x43];
	s_vblank_history history;
};

s_frame_timing g_frame_timing;

// @retail 0x12b2a0
void __cdecl main_vblank_callback(D3DVBLANKDATA *data)
{
	long count = render_device_count_vblanks(data);

	if (count > 0)
	{
		g_frame_timing.history.counts[g_frame_timing.history.next] = (short)count;
		g_frame_timing.history.next = (g_frame_timing.history.next + 1) % 15;
	}
}

// Starts the clock of the main loop and the count of vertical blanks.
// @retail 0x12b070
void main_frame_timing_reset(void)
{
	g_main_time_last_tick_count.parts.low = GetTickCount();
	g_main_time_last_tick_count.parts.high = 0;
	g_main_time_last_frame_vblank_count.low = 0;
	g_main_time_last_frame_vblank_count.high = 0;
	D3DDevice_SetVerticalBlankCallback(main_vblank_callback);
	g_frame_timing.history.next = 0;
	memset(g_frame_timing.history.counts, 0, sizeof(g_frame_timing.history.counts));
}

/* the vertical blank count (game_state_memory.cpp) and the one of the last frame */

#define VBLANK_COUNT (*(__int64 volatile *)&g_counters_storage.current)
#define LAST_FRAME_VBLANK_COUNT (*(__int64 *)&g_main_time_last_frame_vblank_count)

__int64 g_main_time_wait_begin_vblank_count;
__int64 g_main_time_wait_end_vblank_count;

/* waits for the vertical blank before the one the last frame asked for, and
   notes whether a frame is due */
// @retail 0x12b2e0
void main_time_wait_for_vblank(void)
{
	__int64 elapsed;
	short frames;

	g_main_time_wait_begin_vblank_count = VBLANK_COUNT + 1;
	if (VBLANK_COUNT < LAST_FRAME_VBLANK_COUNT - 1)
	{
		while (VBLANK_COUNT < LAST_FRAME_VBLANK_COUNT - 1)
		{
		}
	}
	g_main_time_wait_end_vblank_count = VBLANK_COUNT + 1;
	elapsed = g_main_time_wait_end_vblank_count - LAST_FRAME_VBLANK_COUNT;
	frames = (short)(elapsed < 0 ? 0 : (elapsed > 0x7fff ? 0x7fff : elapsed));
	if (g_frame_timing.frame_interval > 0 && !frames)
	{
		g_frame_timing.frame_due = true;
	}
	else
	{
		g_frame_timing.frame_due = false;
	}
}

// Tells whether frames are timed to vertical blanks: an interval is set and a game is in progress.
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
		if (!g_current_game_options)
		{
			return false;
		}
		short local_0 = g_current_game_options->is_running;
		if (!local_0)
		{
			return false;
		}
		if (g_main_time_vblank_sync_overridden)
		{
			result = *(bool *)&g_main_time_vblank_sync_override;
		}
	}
	return result;
}

short g_video_refresh_rate;
long g_main_time_last_game_time;
__int64 g_main_time_last_update_vblank_count;

bool window_manager_main_menu_focused(void);

/* the frame's timing: the vertical blank it ends on (no earlier than the
   one the last frame asked for, plus the interval the game asks for), the
   tick count, and the frame's length in seconds (at most 10) */
// @retail 0x12b0e0
real main_time_advance_frame(void)
{
	real local_0;
	dword now = GetTickCount();
	__int64 target = LAST_FRAME_VBLANK_COUNT > g_main_time_wait_end_vblank_count ? LAST_FRAME_VBLANK_COUNT : g_main_time_wait_end_vblank_count;
	__int64 next;
	__int64 ticks;
	long game_time;
	long rate;
	real elapsed;

	if (g_current_game_options && g_current_game_options->is_running)
		game_time = g_game_time_globals->game_time;
	else
		game_time = 0;
	next = target;
	if (main_time_is_synced_to_vblank())
	{
		g_frame_timing.requested_interval = g_runtime_device_configuration.interval;
		if (g_current_game_options->is_running && (g_current_game_options->state != 3 || window_manager_main_menu_focused()))
			g_frame_timing.requested_interval = g_frame_timing.requested_interval > 2 ? g_frame_timing.requested_interval : 2;
		g_frame_timing.frame_interval = g_frame_timing.requested_interval;
		next = target + g_frame_timing.frame_interval;
	}
	now = GetTickCount();
	ticks = now;
	ticks |= g_main_time_last_tick_count.value & 0xffffffff00000000;
	if (ticks < g_main_time_last_tick_count.value)
		ticks += 0x100000000;
	if (VBLANK_COUNT > next)
		next = VBLANK_COUNT;
	rate = g_video_refresh_rate;
	if (rate <= 0)
		rate = 60;
	real frequency = rate;
	elapsed = (real)(next - LAST_FRAME_VBLANK_COUNT) / frequency;
	local_0 = 0.0f > elapsed ? 0.0f : (elapsed > 10.0f ? 10.0f : elapsed);
	g_main_time_last_game_time = game_time;
	LAST_FRAME_VBLANK_COUNT = next;
	g_main_time_last_tick_count.value = ticks;
	g_main_time_last_update_vblank_count = VBLANK_COUNT;
	return local_0;
}
