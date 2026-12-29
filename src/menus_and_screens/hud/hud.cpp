// @flags /O1 /Oi /Gr
/* The HUD keeps messages, waypoints and motion sensor readings in the game state.
   Each map starts with empty displays and its own HUD settings. */

#include "base_definitions.h"
#include "globals.h"
#include "hud_status.h"
#include <string.h>
#include "hud.h"
#include "game_state_memory.h"
#include "hud_state_allocation.h"
#include "hud_scripted_waypoints.h"
#include "radar_blips.h"
#include "new_hud_state_and_layouts.h"
#include "hud_message_display.h"
#include "interface.h"
#include "tag_links.h"

// If set at map reset, this disables the action prompt, campaign teammate markers and scripted waypoints.
// HUD allocation clears it. Nothing sets it to true.
bool g_hud_items_disabled;
bool g_4ee4c1; // HUD allocation clears this flag. Nothing reads it.

/* The place of the HUD's settings in the interface tag list of the globals tag. */
enum { _interface_tag_hud_globals = 6 };

// Allocates the shared HUD state and the displays for all local players.
// @retail 0x19170f
void hud_allocate_all_state(void)
{
	g_hud_visibility_flags = (s_hud_flags *)game_state_reserve_block("hud", NULL, sizeof(s_hud_flags));
	g_4ee4c1 = false;
	g_hud_items_disabled = false;
	hud_state_allocate();
	hud_nav_points_initialize();
	motion_sensor_initialize();
	new_hud_allocate_state();
}

/* Finds the map's HUD settings, marks all waypoint slots as free and clears the previous map's messages and
   sensor readings. */
// @retail 0x19173e
void hud_reset_for_map(void)
{
	s_hud_flags *flags = g_hud_visibility_flags;

	memset(flags, 0, sizeof(s_hud_flags));
	flags->draw_prompt_and_markers = !g_hud_items_disabled;
	flags->tutorials_enabled = false;
	flags->draw_messages = true;

	// The interface list supplies the tag index for this map's HUD settings.
	g_hud_tag_settings = (s_hud_globals_definition *)
		g_tag_instances[interface_globals_tag_at(_interface_tag_hud_globals) & k_tag_index_mask].bytes;
	memset(g_hud_state, 0, sizeof(s_hud_state));
	memset(g_hud_player_waypoints, NONE, k_hud_user_count * sizeof(s_nav_points));
	memset(g_motion_sensor_globals, 0, sizeof(s_motion_sensor_globals));
	new_hud_initialize_for_new_map();
}

/* Runs the HUD for one tick. The sequence that orders the messages of a tick starts over here. Waypoint
   visibility still updates when the message display is off. */
// @retail 0x1917b2
void hud_tick_all_players(void)
{
	long local_player_index;

	motion_sensor_sample_players();
	new_hud_update();
	g_hud_state->next_sequence = 0;
	for (local_player_index = 0; local_player_index < k_hud_user_count; local_player_index++)
	{
		hud_nav_refresh_waypoint_visibility(local_player_index);
		if (g_hud_visibility_flags->draw_messages)
		{
			hud_messages_update(local_player_index);
		}
	}
}
