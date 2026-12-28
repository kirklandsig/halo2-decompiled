// @flags /O2 /arch:SSE /Gr
/* Revives a unit taken over by a swarm creature and tries to assign it a new actor. */

#include "actor_swarm_conversion.h"
#include "actor_lifecycle.h"
#include "actor_state_and_controls.h"
#include "actor_unit_management.h"
#include "ai_actor.h"
#include "game_allegiances.h"
#include "object_tag_definitions.h"
#include "tag_links.h"
#include "unit_animation_control.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "unit_request_dispatch.h"
#include "unit_requests.h"

enum
{
	k_revival_hold_seconds = 3,
	k_revival_fallback_line = 0x15,
	k_revival_dialogue_priority = 0xd
};

CHECK_OFFSET(s_biped_definition, biped.reanimation_character.tag_index, 0x304);

// Asks the unit to hold its revival pose and returns whether it accepts.
PRIVATE inline bool unit_request_revival_hold(long unit_index, short hold_ticks, short animation_variant)
{
	s_unit_request request;
	request.type = _unit_request_revival_hold;
	request.revival.hold_ticks = hold_ticks;
	request.revival.animation_variant = animation_variant;
	return unit_request_dispatch(unit_index, &request);
}

// Revives the unit and returns its new actor index or NONE. The unit is the creature's parent, the dead
// body that the creature rides. A unit on the creature's team or an allied team keeps its character
// if it has one. Otherwise the biped tag supplies the character.
// The unit can revive even if no actor is created.
// @retail 0x1e0dc0
long actor_revive_ridden_body(short creature_team, long unit_index, short animation_variant, short squad_index)
{
	long actor_index = NONE;
	// The unit and squad indices and the animation variant stay on the stack to match the original's code.
	const long *unit_reference = &unit_index;
	const short *variant_reference = &animation_variant;
	const short *squad_reference = &squad_index;
	s_biped_record *unit = (s_biped_record *)ai_object_get(*unit_reference);
	unit_revive(*unit_reference);
	// Apply the old character's vitality limits before choosing the new actor's character.
	actor_initialize_unit_loadout(NONE, unit->character_definition_index, *unit_reference, NONE, NONE);

	long character_index;
	if (unit->character_definition_index != NONE &&
		(unit->team == creature_team || game_has_team_alliance(unit->team, creature_team)))
		character_index = unit->character_definition_index;
	else
		character_index = ((s_biped_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes)->
			biped.reanimation_character.tag_index;
	if (character_index != NONE)
	{
		actor_index = actor_initialize_unit_controller(character_index, *squad_reference, *unit_reference, false);
		if (actor_index != NONE)
		{
			if (*squad_reference == NONE)
				actor_change_activation(actor_index, true);
			if (unit_request_revival_hold(*unit_reference, g_game_time_globals->ticks_per_second * k_revival_hold_seconds,
				*variant_reference))
				unit_dialogue_submit_fallback_then_entry(k_revival_fallback_line, NONE, actor_get(actor_index)->unit_index,
					k_revival_dialogue_priority, NULL);
		}
	}
	return actor_index;
}
