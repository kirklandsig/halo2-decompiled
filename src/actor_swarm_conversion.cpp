// @flags /O2 /arch:SSE /Gr
/* Revives a unit taken over by a swarm creature and assigns it a new actor. */

#include "base_definitions.h"
#include "ai_actor.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "object_queries.h"
#include "marker_search.h"
#include "ai_actor_traversal.h"
#include <string.h>
#include "unit_requests.h"

void unit_revive(long unit_index);
long character_vitality_settings_get(long tag_index);
void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);
bool game_has_team_alliance(short first, short second);
bool actor_change_activation(long actor_index, bool active);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag);

void actor_initialize_unit_loadout(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);

/* For request 0x31, duration is in ticks and value selects the marker and animation. */
PRIVATE inline bool unit_send_request_31(long unit_index, short duration, short value)
{
	s_unit_request request;
	request.type = 0x31;
	*(short *)(request.arguments + 0) = duration;
	*(short *)(request.arguments + 2) = value;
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
	byte *unit = (byte *)ai_object_get(*unit_reference);
	unit_revive(*unit_reference);
	actor_initialize_unit_loadout(NONE, *(long *)(unit + 0x3d8), *unit_reference, NONE, NONE);
	long definition_index;
	if (*(long *)(unit + 0x3d8) != NONE &&
		(*(short *)(unit + 0x138) == team || game_has_team_alliance(*(short *)(unit + 0x138), team)))
		definition_index = *(long *)(unit + 0x3d8);
	else
		definition_index = *(long *)(g_tag_instances[*(long *)unit & 0xffff].bytes + 0x304);
	if (definition_index != NONE)
	{
		result = actor_initialize_unit_controller(definition_index, *squad_reference, *unit_reference, false);
		if (result != NONE)
		{
			if (*squad_reference == NONE)
				actor_change_activation(result, true);
			if (unit_send_request_31(*unit_reference, g_game_time_globals->ticks_per_second * 3, *request_reference))
				unit_submit_entry_request(0x15, NONE, actor_get(result)->unit_index, 0xd, NULL);
		}
	}
	return result;
}
