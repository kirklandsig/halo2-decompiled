// @flags /O1 /Oi /arch:SSE /Gr
/* INTERFACE.CPP: the interface game system (its entries sit in the game
   system table at 0x441500) and the interface tags of the globals tag */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

void hud_allocate_all_state(void);
void first_person_weapons_allocate(void);
void mission_objectives_init();
void hud_reset_for_map(void);
void text_style_reset();
void first_person_users_reset_all(void);
void first_person_users_detach_all(void);
void text_set_style(long font, long style, long justification, dword flags, color4f const *color, color4f const *field_24);

/* hs_game_evaluators.cpp */
extern long *g_mission_objective_states;

/* shader_external_vector.cpp: the second global colour pointer */
struct s_default_color_view;
extern s_default_color_view *g_color_argb_black;

// Initializes the hud, the first person weapons and the mission objectives.
// @retail 0x13e5c7
void interface_start_parts(void)
{
	hud_allocate_all_state();
	first_person_weapons_allocate();
	mission_objectives_init();
}

// @retail 0x13e5d6
void interface_initialize_for_new_map(void)
{
	hud_reset_for_map();
	text_style_reset();
	first_person_users_reset_all();
	memset(g_mission_objective_states, 0, 5 * sizeof(long));
	text_set_style(0, NONE, 0, 0, g_color_argb_white, (color4f const *)g_color_argb_black);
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

// Returns the tag that the globals list for the given kind of interface asset.
// @retail 0x13e615
long interface_globals_tag_at(short asset_kind)
{
	s_interface_globals_view *globals = (s_interface_globals_view *)g_globals_tag;
	s_interface_tag_reference *references = globals->interface_tag_count ? globals->interface_tags : NULL;

	return references[asset_kind].index;
}
