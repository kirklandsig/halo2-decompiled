// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "timed_effect.h"
#include <string.h>

struct s_object_list;
struct s_cutscene_globals;
struct s_unknown_78;
extern s_object_list *g_object_globals;
extern s_cutscene_globals *g_cutscene_globals;
extern s_unknown_78 *g_camera_scripting_globals;
extern byte g_cutscene_object_shadows_enabled;
byte *g_bloom_settings;

struct s_object_reset_flags
{
	byte unknown00[0x80];
	bool flag80;
	bool flag81;
};

struct s_interface_reset_flags
{
	real value;
	bool flag4;
	bool flag5;
};

// Ends a cutscene: gives back control and actors, hides the letterbox and resets the screen effect.
// @retail 0x13ca80
void cutscene_end(void)
{
	s_object_reset_flags *objects = (s_object_reset_flags *)g_object_globals;
	s_index_table *players = g_local_player_assignments;
	objects->flag81 = false;
	objects->flag80 = false;
	g_current_game_options->flag11f8 = false;
	s_interface_reset_flags *interface_state = (s_interface_reset_flags *)g_cutscene_globals;
	interface_state->flag4 = false;
	players->unknown00[6] = false;
	g_ai_shared_state->unknown20 = true;
	interface_state->flag5 = false;
	if (g_timed_effect_globals)
	{
		memset(g_timed_effect_globals, 0, sizeof(*g_timed_effect_globals));
		g_timed_effect_globals->unknown180[0] = 1.0f;
		g_timed_effect_globals->unknown180[1] = 1.0f;
		g_timed_effect_globals->unknown180[2] = 1.0f;
		g_timed_effect_globals->unknown180[3] = 1.0f;
		g_timed_effect_globals->unknown3f8 = 1.0f;
		g_timed_effect_globals->unknown190 = 0.0f;
	}
	*g_bloom_settings = false;
	memset((byte *)g_camera_scripting_globals + 4, 0, 4 * sizeof(long));
	g_cutscene_object_shadows_enabled = false;
}

void projectile_delete_all(void);

// Starts a cutscene: stops control and actors, shows the letterbox and deletes all projectiles.
// @retail 0x13bff0
void cutscene_begin(void)
{
	s_object_reset_flags *local_1 = (s_object_reset_flags *)g_object_globals;
	s_ai_globals *local_2 = g_ai_shared_state;
	local_1->flag81 = true;
	local_1->flag80 = true;
	g_local_player_assignments->unknown00[6] = true;
	s_interface_reset_flags *local_3 = (s_interface_reset_flags *)g_cutscene_globals;
	local_2->unknown20 = false;
	local_3->flag4 = true;
	local_3->flag5 = true;
	projectile_delete_all();
	*g_bloom_settings = true;
	g_current_game_options->flag11f8 = true;
	g_object_looping_sound_globals->flag240 = true;
	g_cutscene_object_shadows_enabled = false;
}
