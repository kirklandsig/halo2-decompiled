// @flags /O1 /Oi /Gr
/* The HUD keeps messages, waypoints and motion sensor readings in the game state.
   Each map starts with empty displays and its own HUD settings. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

void *game_state_reserve_block(char const *name, char const *type, long size);
void hud_state_allocate(void);
void hud_nav_points_initialize();
void motion_sensor_initialize(void);
void new_hud_allocate_state(void);

struct s_view_globals;
extern s_view_globals *g_hud_visibility_flags;

bool g_hud_tutorial_messages_disabled;
bool g_4ee4c1;

/* All local players share these three visibility flags. Scripts can change the tutorial
   and message flags independently. */
struct s_hud_flags
{
	bool draw_items;
	bool tutorials_enabled;
	bool draw_messages;
};

struct s_hud_state;
struct s_nav_points;
struct s_motion_sensor_globals;
extern s_hud_state *g_hud_state;
extern s_nav_points *g_hud_player_waypoints;
extern s_motion_sensor_globals *g_motion_sensor_globals;

long interface_globals_tag_at(short index);
void new_hud_initialize_for_new_map(void);

// @retail 0x19170f
void hud_allocate_all_state(void)
{
	g_hud_visibility_flags = (s_view_globals *)game_state_reserve_block("hud", NULL, 3);
	g_4ee4c1 = false;
	g_hud_tutorial_messages_disabled = false;
	hud_state_allocate();
	hud_nav_points_initialize();
	motion_sensor_initialize();
	new_hud_allocate_state();
}

/* Interface slot 6 supplies the map's HUD settings. The reset marks all four waypoint
   slots per player as free and clears the previous map's messages and sensor readings. */
// @retail 0x19173e
void hud_reset_for_map(void)
{
	s_hud_flags *flags = (s_hud_flags *)g_hud_visibility_flags;

	memset(flags, 0, sizeof(s_hud_flags));
	flags->draw_items = !g_hud_tutorial_messages_disabled;
	flags->tutorials_enabled = false;
	flags->draw_messages = true;
	g_hud_tag_settings = (s_hud_globals_definition *)g_tag_instances[interface_globals_tag_at(6) & 0xffff].bytes;
	memset(g_hud_state, 0, 0x13a8);
	memset(g_hud_player_waypoints, NONE, 0xc0);
	memset(g_motion_sensor_globals, 0, 0xbc8);
	new_hud_initialize_for_new_map();
}

void motion_sensor_sample_players(void);
void new_hud_update(void);
void __stdcall hud_nav_refresh_waypoint_visibility(long player_index);
void hud_messages_update(long player_index);

/* Messages and timed events share a sequence counter to order entries within a tick. */
struct s_hud_state_view
{
	byte unknown0000[0x1385];
	bool next_sequence;
};

/* The sequence starts over once per tick for all four local players. Waypoint visibility
   still updates when the message display is off. */
// @retail 0x1917b2
void hud_tick_all_players(void)
{
	long player_index;

	motion_sensor_sample_players();
	new_hud_update();
	((s_hud_state_view *)g_hud_state)->next_sequence = false;
	for (player_index = 0; player_index < 4; player_index++)
	{
		hud_nav_refresh_waypoint_visibility(player_index);
		if (((s_hud_flags *)g_hud_visibility_flags)->draw_messages)
		{
			hud_messages_update(player_index);
		}
	}
}
