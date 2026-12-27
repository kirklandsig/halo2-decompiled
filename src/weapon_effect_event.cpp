// @flags /O2 /arch:SSE /Gr
/* Plays the Assault bomb effect sent by simulation_event_send_weapon_effect when the bomb detonates
   or returns home. */

#include <string.h>
#include "globals.h"
#include "tag_links.h"
#include "vector_basis_and_quaternion.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "weapon_objective_type.h"
#include "effects.h"
#include "effect_instances.h"
#include "event_definitions.h"
#include "simulation_item_events.h"
#include "simulation_entity_object.h"
#include "string_handles.h"

enum
{
	_bomb_detonation = 0,
	_bomb_return = 1
};

enum e_bomb_marker
{
	_bomb_direction,
	_bomb_down,
	_bomb_up,
	_bomb_reverse,
	_bomb_node_zero,
	k_bomb_marker_count
};

struct s_bomb_effect_settings
{
	byte unknown00[0xe0];
	long detonation_effect_index;
	byte unknowne4[0xf0 - 0xe4];
	long return_effect_index;
};
CHECK_OFFSET(s_bomb_effect_settings, detonation_effect_index, 0xe0);
CHECK_OFFSET(s_bomb_effect_settings, return_effect_index, 0xf0);
CHECK_SIZE(s_bomb_effect_settings, 0xf4);

struct s_bomb_runtime
{
	byte unknown00[0x534];
	s_bomb_effect_settings *constants;
};
CHECK_OFFSET(s_bomb_runtime, constants, 0x534);
CHECK_SIZE(s_bomb_runtime, 0x538);

struct s_bomb_globals_tag
{
	byte unknown00[0xc];
	s_bomb_runtime *runtime;
};
CHECK_SIZE(s_bomb_globals_tag, 0x10);

// Plays the Assault bomb's detonation or return effect at the event position and always returns false.
// Each marker gives the effect a named direction at that position, either up or down.
// @retail 0xa36a0
bool c_weapon_effect_event::apply(
	long entity_count, long const *entities, long data_size, void const *payload)
{
	long weapon_index = simulation_entity_get_object(entities[0]);
	if (weapon_index != NONE)
	{
		s_object_common_datum *weapon = OBJECT_DATUM_AT(weapon_index);
		s_weapon_definition *definition =
			(s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes;
		if (definition->objective_type == _weapon_objective_flag_or_bomb)
		{
			long globals_index = g_globals_tag->multiplayer_globals_tag_index;
			byte *settings =
				(byte *)((s_bomb_globals_tag *)g_tag_instances[globals_index & k_tag_index_mask].bytes)->runtime->constants;
			s_bomb_effect_event const *event = (s_bomb_effect_event const *)payload;
			long kind = event->kind;
			long effect_index;
			// The switch selects a byte offset before loading the effect tag to match the original's code.
			// The host handles detonation damage separately.
			switch (kind)
			{
			case _bomb_detonation:
				effect_index = *(long *)(settings + offsetof(s_bomb_effect_settings, detonation_effect_index));
				break;
			case _bomb_return:
				effect_index = *(long *)(settings + offsetof(s_bomb_effect_settings, return_effect_index));
				break;
			default:
				effect_index = NONE;
				break;
			}

			if (effect_index != NONE)
			{
				// The bomb has no incoming shot, so the incident direction is world up.
				point3f const *source_position = &event->position;
				vector3f up = *g_real_math_up3d;
				s_effect_marker markers[k_bomb_marker_count];
				markers[_bomb_direction].position = markers[_bomb_down].position =
					markers[_bomb_up].position = markers[_bomb_reverse].position =
					markers[_bomb_node_zero].position = *source_position;
				markers[_bomb_direction].forward = *g_real_math_up3d;
				markers[_bomb_down].forward = *g_real_math_down3d;
				markers[_bomb_up].forward = *g_real_math_up3d;
				markers[_bomb_reverse].forward.i = 0.0f - up.i;
				markers[_bomb_reverse].forward.j = 0.0f - up.j;
				markers[_bomb_reverse].forward.k = 0.0f - up.k;
				markers[_bomb_node_zero].forward = *g_real_math_up3d;
				markers[_bomb_direction].name = _marker_effect_direction;
				markers[_bomb_down].name = _marker_effect_down;
				markers[_bomb_up].name = _marker_effect_up;
				markers[_bomb_reverse].name = _marker_effect_reverse;
				markers[_bomb_node_zero].name = _marker_effect_node_zero_fallback;

				// The effect starts at the event position without attaching to the weapon.
				s_effect_parameters parameters;
				memset(&parameters, 0, sizeof(parameters));
				parameters.color_b = parameters.color_a = k_default_effect_color;
				parameters.scale_a_function = _string_id_none;
				parameters.scale_b_function = _string_id_none;
				parameters.tint_color_index = 0;
				parameters.marker_name = _string_id_none;
				parameters.source = NULL;
				parameters.node_index = NONE;
				parameters.object_index = NONE;
				parameters.scale_b = parameters.scale_a = 1.0f;
				parameters.owner.object_index = NONE;
				parameters.owner.player_index = NONE;
				parameters.owner.team = NONE;
				parameters.tag_index = effect_index;
				parameters.marker_count = k_bomb_marker_count;
				parameters.markers = markers;
				parameters.flags = k_force_effect_creation;
				effect_new_from_parameters(&parameters);
			}
		}
	}
	return false;
}
