// @flags /O2 /arch:SSE /Gr
/* UNIT_WEAPON_ZOOM.CPP: a unit leaving its weapon's zoom. Lane S
   wrote it for the weapon functions 0x103b10..0x103ce0, which call it. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_views.h"

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool weapon_can_zoom(long weapon_index);
long sound_play_nonspatial(real scale, long tag_index);
long unit_get_player_index(long unit_index);

/* the unit (a view of the object data) */
struct s_zoom_unit
{
	byte unknown000[0x13c];
	long player_index;
	byte unknown140[0x212 - 0x140];
	char current_weapon_slot;
	byte unknown213[0x218 - 0x213];
	long weapon_indices[4];
	byte unknown228[0x240 - 0x228];
	char current_zoom_level;
	char desired_zoom_level;
	byte unknown242[0x26c - 0x242];
	real zoom_transition;
};

struct s_zoom_object_header
{
	byte unknown00[8];
	s_zoom_unit *unit;
};

/* the weapon's definition: its zoom-out sound */
struct s_zoom_weapon_definition
{
	byte unknown000[0x278];
	long zoom_out_sound_index;
};

/* the player (0x21c bytes): its local user */
struct s_zoom_player
{
	byte unknown00[0x28];
	short user_index;
};

/* the globals' sound tags */
struct s_zoom_sounds
{
	byte unknown00[0xd0];
	long zoom_out_sound_index;
};

struct s_zoom_globals
{
	byte unknown000[0x134];
	s_zoom_sounds *sounds;
};

#define ZOOM_UNIT_GET(index) (((s_zoom_object_header *)g_object_headers->data)[(index) & 0xffff].unit)

static __forceinline long weapon_get_zoom_out_sound(long weapon_index)
{
	if (weapon_index == NONE)
		return NONE;

	s_zoom_unit *weapon = ZOOM_UNIT_GET(weapon_index);

	return ((s_zoom_weapon_definition *)g_tag_instances[*(long *)weapon & 0xffff].bytes)->zoom_out_sound_index;
}
// Matched source: the unit is fetched at the entry through the file's macro; the weapon lookup fetches it again after
// the two player-index lookups through a copy of the object pool bound to a reference (the idiom src/unit_actions.cpp's
// 0xe8c10 uses), so the pool, its data and the unit are read again as retail does, with the data pointer as the address
// base; the current weapon comes from the shared unit_weapon_in_slot (unit_weapon_views.h), given that second fetch
// and its current slot as a short. was_zoomed is declared after the weapon query, the weapon flag is
// `weapon_index == NONE ? false : weapon_can_zoom(weapon_index)`, and the zoom-out sound helper returns early.
// @retail 0xc86e0
void unit_zoom_cancel(long unit_index, bool keep_weapon_zoom)
{
	s_zoom_unit *unit = ZOOM_UNIT_GET(unit_index);
	long user_index;
	if (unit_get_player_index(unit_index) == NONE)
		user_index = NONE;
	else
		user_index = ((s_zoom_player *)(g_player_records->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c))->user_index;
	s_record_pool *objects = g_object_headers;
	s_record_pool *&pool = objects;
	s_unit_weapon_view *weapon_unit = (s_unit_weapon_view *)((s_object_header_weapon_view *)pool->data)[unit_index & 0xffff].object;
	short slot_index = weapon_unit->current_weapon_index;
	long weapon_index = unit_weapon_in_slot(weapon_unit, slot_index);
	bool weapon_zoomed = weapon_index == NONE ? false : weapon_can_zoom(weapon_index);
	bool was_zoomed = false;

	if (!keep_weapon_zoom || !weapon_zoomed)
	{
		was_zoomed = unit->current_zoom_level != NONE;
		unit->current_zoom_level = NONE;
		unit->desired_zoom_level = NONE;
		unit->zoom_transition = 0.0f;
		if (user_index != NONE)
		{
			s_player_control_view *entry = &g_player_control_globals->entries[user_index];

			entry->index = NONE;
			entry->flag = false;
		}
	}
	if (user_index != NONE && was_zoomed)
	{
		long sound_index;

		if (weapon_zoomed && !keep_weapon_zoom)
			sound_index = weapon_get_zoom_out_sound(weapon_index);
		else
			sound_index = ((s_zoom_globals *)g_globals_tag)->sounds->zoom_out_sound_index;
		if (sound_index != NONE)
			sound_play_nonspatial(1.0f, sound_index);
	}
}
