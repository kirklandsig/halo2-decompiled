// @flags /O2 /arch:SSE /Gr
/* Revives a unit taken over by a swarm creature and assigns it a new actor. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "ai_actor.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "object_queries.h"
#include "marker_search.h"
#include "ai_actor_traversal.h"
#include <string.h>
#include "unit_requests.h"
#include "actor_swarm_conversion.h"
#include "unit_object_type.h"
#include "character_tag_accessors.h"
#include "damage.h"
#include "game_allegiances.h"
#include "actor_state_and_controls.h"
#include "unit_animation_control.h"
#include "actor_unit_management.h"
#include "actor_lifecycle.h"

/* For request 0x31, duration is in ticks and value selects the marker and animation. */
PRIVATE inline bool unit_send_request_31(long unit_index, short duration, short value)
{
	s_unit_request request;
	request.type = _unit_request_revival_hold;
	request.revival.hold_ticks = duration;
	request.revival.animation_variant = value;
	return unit_request_dispatch(unit_index, &request);
}

// Revives the unit and returns its new actor index or NONE. A unit on the given team or an allied team
// keeps its character if it has one. Otherwise the unit definition supplies it. An actor without a squad
// gets an activation request. If the unit accepts the three-second animation, it requests fallback line 0x15.
// @retail 0x1e0dc0
long actor_initialize_parent(short team, long unit_index, short request_value, short squad_index)
{
	long result = NONE;
	const long *unit_reference = &unit_index;
	const short *request_reference = &request_value;
	const short *squad_reference = &squad_index;
	s_biped_record *unit = (s_biped_record *)ai_object_get(*unit_reference);
	unit_revive(*unit_reference);
	actor_initialize_unit_loadout(NONE, unit->character_definition_index, *unit_reference, NONE, NONE);
	long definition_index;
	if (unit->character_definition_index != NONE &&
		(unit->team == team || game_has_team_alliance(unit->team, team)))
		definition_index = unit->character_definition_index;
	else
		definition_index = *(long *)(g_tag_instances[unit->definition_index & 0xffff].bytes + 0x304);
	if (definition_index != NONE)
	{
		result = actor_initialize_unit_controller(definition_index, *squad_reference, *unit_reference, false);
		if (result != NONE)
		{
			if (*squad_reference == NONE)
				actor_change_activation(result, true);
			if (unit_send_request_31(*unit_reference, g_game_time_globals->ticks_per_second * 3, *request_reference))
				unit_dialogue_submit_fallback_then_entry(0x15, NONE, actor_get(result)->unit_index, 0xd, NULL);
		}
	}
	return result;
}
