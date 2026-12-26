// @flags /O2 /arch:SSE /Gr
/* Takes a unit out of zoom when something ends it, such as a reload or a hit: resets the zoom of the unit and of its
   local player's controls and plays the sound of zooming out. */

#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "unit_weapon_views.h"
#include "unit_weapon_zoom.h"
#include "unit_record.h"
#include "weapon_definition.h"
#include "unit_view_scaling.h"
#include "player_datum.h"
#include "player_control_gamepad_input.h"
#include "weapons.h"
#include "sound_play_requests.h"
#include "player_lifecycle.h"

// Returns the tag index of the sound that the weapon makes when zoom ends, or NONE.
static __forceinline long weapon_get_zoom_out_sound(long weapon_index)
{
	if (weapon_index == NONE)
		return NONE;

	s_object_common_datum *weapon = OBJECT_DATUM_AT(weapon_index);

	return ((s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes)->zoom_out_sound;
}

// Clears the unit's current and requested zoom and the zoom controls of its local player, if it has one.
// With keep_weapon_zoom set, zoom stays in effect if the current weapon can zoom now.
// A local player leaving zoom hears the weapon's sound if it can zoom, or the global sound if it cannot.
// A missing sound leaves the transition silent.
// @retail 0xc86e0
void unit_zoom_cancel(long unit_index, bool keep_weapon_zoom)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	long user_index;

	if (unit_get_player_index(unit_index) == NONE)
		user_index = NONE;
	else
		user_index = ((s_player_datum *)(g_player_records->data +
			(unit_get_player_index(unit_index) & k_player_slot_mask) * (long)sizeof(s_player_datum)))->user_index;

	// The unit is looked up again, through a reference to the pool, to match the original's code.
	s_record_pool *objects = g_object_headers;
	s_record_pool *&pool = objects;
	s_unit_weapon_view *weapon_unit =
		(s_unit_weapon_view *)((s_object_header_weapon_view *)pool->data)[unit_index & k_object_pool_index_mask].object;
	short slot_index = weapon_unit->current_weapon_index;
	long weapon_index = unit_weapon_in_slot(weapon_unit, slot_index);
	bool weapon_can_zoom_now = weapon_index == NONE ? false : weapon_can_zoom(weapon_index);
	bool was_zoomed = false;

	// Clear the local button state along with the unit's zoom request.
	if (!keep_weapon_zoom || !weapon_can_zoom_now)
	{
		was_zoomed = unit->current_zoom_level != NONE;
		unit->current_zoom_level = NONE;
		unit->desired_zoom_level = NONE;
		unit->zoom_transition = 0.0f;
		if (user_index != NONE)
		{
			// The globals declare their entries by a shorter view, s_player_control_view.
			s_player_control_action_state *controls =
				(s_player_control_action_state *)&g_player_control_globals->entries[user_index];

			controls->desired_zoom_level = NONE;
			controls->is_zoom_held = false;
		}
	}

	// Play the sound only when a local unit actually leaves zoom.
	if (user_index != NONE && was_zoomed)
	{
		long sound_index;

		if (weapon_can_zoom_now && !keep_weapon_zoom)
			sound_index = weapon_get_zoom_out_sound(weapon_index);
		else
			sound_index = g_globals_tag->zoom_settings->zoom_out_sound;
		if (sound_index != NONE)
			sound_play_nonspatial(1.0f, sound_index);
	}
}
