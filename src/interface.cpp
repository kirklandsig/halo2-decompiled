// @flags /O1 /Oi /arch:SSE /Gr
/* The interface callbacks in g_game_subsystem_callback_table set up the HUD, first-person weapons
   and mission objectives. The globals tag supplies the interface assets shared across maps. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "interface.h"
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

// Each new map starts with all five objectives hidden and the default text colors restored.
// @retail 0x13e5d6
void interface_initialize_for_new_map(void)
{
	hud_reset_for_map();
	text_style_reset();
	first_person_users_reset_all();
	memset(g_mission_objective_states, 0, k_mission_objective_count * sizeof(long));
	text_set_style(0, NONE, _text_justification_left, 0, g_color_argb_white, (color4f const *)g_color_argb_black);
}

// @retail 0x13e610
void interface_dispose_from_old_map(void)
{
	first_person_users_detach_all();
}

struct s_interface_tag_reference
{
	dword group_tag;
	long index;
};

struct s_interface_globals_view
{
	byte unknown00[0x110];
	long interface_tag_count;
	s_interface_tag_reference *interface_tags;
};

// Gives the tag in a slot of the interface tag list. The caller supplies a valid slot.
// @retail 0x13e615
long interface_globals_tag_at(short asset_kind)
{
	s_interface_globals_view *globals = (s_interface_globals_view *)g_globals_tag;
	s_interface_tag_reference *references = globals->interface_tag_count ? globals->interface_tags : NULL;

	return references[asset_kind].index;
}
