// @flags /O1 /Oi /arch:SSE /Gr
/* The interface callbacks in g_game_subsystem_callback_table set up the HUD, first-person weapons
   and mission objectives. The globals tag supplies the interface assets shared across maps. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "interface.h"
#include "ui_definition.h"
#include "hud.h"
#include "first_person_memory.h"
#include "mission_objectives.h"
#include "text_layout.h"
#include "first_person_users.h"
#include "shader_external_vector.h"

/* Campaign scripts reveal and complete objectives in this array. */
extern long *g_mission_objective_states;

// Allocates game state for the HUD, first-person weapons and mission objectives.
// @retail 0x13e5c7
void interface_start_parts(void)
{
	hud_allocate_all_state();
	first_person_weapons_allocate();
	mission_objectives_init();
}

// Resets the HUD, text style and first-person users for a new map.
// It hides all five objectives and restores the default text colors.
// @retail 0x13e5d6
void interface_initialize_for_new_map(void)
{
	hud_reset_for_map();
	text_style_reset();
	first_person_users_reset_all();
	memset(g_mission_objective_states, 0, k_mission_objective_count * sizeof(long));
	text_set_style(k_interface_default_font, NONE, _text_justification_left, 0,
		g_color_argb_white, (color4f const *)g_color_argb_black);
}

// Takes the units of the old map away from the first person views of all local users.
// @retail 0x13e610
void interface_dispose_from_old_map(void)
{
	first_person_users_detach_all();
}

// Returns the tag index for the requested interface asset from the globals tag.
// asset_kind is one of the _interface_tag_ numbers, which hud.cpp, hud_prompts_and_item_messages.cpp
// and radar_blip_rendering.cpp each define for themselves.
// The first entry of the interface block and the requested slot must exist.
// @retail 0x13e615
long interface_globals_tag_at(short asset_kind)
{
	s_global_interface_tags_view *globals = (s_global_interface_tags_view *)g_globals_tag;
	s_ui_tag_references *references = globals->interface_tag_count ? globals->interface_tags : NULL;

	return references->interface_assets[asset_kind].tag_index;
}
