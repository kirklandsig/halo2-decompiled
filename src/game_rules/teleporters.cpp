// @flags /O2 /arch:SSE /Gr
/* The multiplayer teleporters take players on foot from an entrance marker to its matching exit.
   A blocked exit triggers a message. A successful trip starts the recharge timer.
   teleporters_update is one tick of them all. It first marks every player on foot near a ready entrance and only
   then lets each entrance try a trip (teleporter_update), so that nobody travels twice in one tick. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "marker_search.h"
#include "data_array.h"
#include "game_engine_events.h"
#include "object_attachment.h"
#include "object_transforms.h"
#include "teleporters.h"
#include "x87_round.h"
#include <math.h>
#include <string.h>

#include "simulation_entity_create.h"
#include "localized_string_tables.h"
#include "hud_message_display.h"
#include "player_queries.h"
#include "player_datum.h"
#include "bipeds.h"
#include "collision_queries.h"
#include "collision_shape_tests.h"
#include "simulation_event_senders.h"
#include "marker_accessors.h"
#include "vector_magnitudes.h"
#include "player_control_view.h"
#include "player_update_fields.h"

enum
{
	k_teleporter_message_capacity = 0x100,
	k_teleporter_message_length = k_teleporter_message_capacity - 1,
	_teleporter_marker_entrance = 7,
	_teleporter_marker_exit = 8
};

#define k_teleporter_blocked_message_seconds 4

/* Shows a local player the message that the exit of the teleporter is blocked. */
// @retail 0x19ca10
void teleporter_display_blocked_message(long player_index)
{
	s_player_datum *player;
	s_teleporter_globals_definition *definition;
	word text[k_teleporter_message_capacity];

	text[0] = 0;
	player = PLAYER_DATUM_AT(player_index);
	wcsncpy(text, L"", k_teleporter_message_length);
	text[k_teleporter_message_length] = 0;
	definition = (s_teleporter_globals_definition *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
	if (definition->runtime_count)
	{
		long string_handle = definition->runtime->constants->blocked_message;

		text[0] = 0;
		if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
			localized_text_copy(g_hud_tag_settings->string_list, string_handle, text);
	}
	hud_message_queue_text(player->user_index, text);
}

/* Returns true if it finds both an entrance and an exit for the teleporter.
   Uses the first marker of each type with the given key, the number that pairs them.
   Always resets both timers. A missing marker gives false. */
// @retail 0x19cb20
bool teleporter_find_markers(s_teleporter *teleporter, long key)
{
	long marker_index;

	marker_index = NONE;
	marker_find_matching(NULL, 0.0f, _teleporter_marker_entrance, NONE, (short)key, 1, &marker_index, 0.0f);
	teleporter->entrance_marker_index = marker_index;
	marker_index = NONE;
	marker_find_matching(NULL, 0.0f, _teleporter_marker_exit, NONE, (short)key, 1, &marker_index, 0.0f);
	teleporter->exit_marker_index = marker_index;
	teleporter->recharge_ticks = 0;
	teleporter->blocked_message_ticks = 0;

	return teleporter->entrance_marker_index != NONE && teleporter->exit_marker_index != NONE;
}

/* Builds the teleporters of the map from the markers of the scenario. */
// @retail 0x19cad0
void teleporters_initialize()
{
	s_multiplayer_match_state *match = g_multiplayer_match_state;
	long key;

	match->teleporter_count = 0;
	for (key = 0; key < (long)NUMBEROF(match->teleporters); key++)
	{
		if (teleporter_find_markers(&match->teleporters[match->teleporter_count], key))
			match->teleporter_count++;
	}
}

/* The entrance radius is half a world unit. Distance tests use its square. */
real const g_teleporter_entrance_radius_squared = 0.25f;

// Marks players on foot within the entrance radius unless the teleporter is recharging. The shared walk over the
// players takes its iterator as longs.
// @retail 0x19ce10
void teleporter_mark_players_near_entrance(s_teleporter *teleporter)
{
	if (!teleporter->recharge_ticks)
	{
		s_marker_entry const &entrance = g_scenario->marker_entries[teleporter->entrance_marker_index];
		point3f position = entrance.position;
		s_teleporter_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			s_teleporter_player *player = iterator.player;
			long unit_index = player->unit_index;
			point3f unit_position;
			vector3f delta;

			object_get_world_position(unit_index, &unit_position);
			vector3d_from_points3d(&position, &unit_position, &delta);
			if (((s_teleporter_object_header *)g_object_headers->data)[unit_index & k_record_pool_index_mask]
					.object->parent_index == NONE &&
				delta.j * delta.j + delta.i * delta.i + delta.k * delta.k < g_teleporter_entrance_radius_squared)
			{
				player->near_entrance = true;
			}
		}
	}
}

/* Tells whether something stands in the way of a player at the exit. Tests the player's collision capsule there.
   If the deepest obstruction is a player's unit, flags that player. player_lifecycle.cpp warns a flagged player.
   At three seconds or more it requests fatal damage unless death is pending or this is a distributed client. */
// @retail 0x19cb90
bool teleporter_exit_blocked(s_teleporter *teleporter, long player_index)
{
	bool blocked = false;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	s_marker_entry const &exit = g_scenario->marker_entries[teleporter->exit_marker_index];
	point3f destination = exit.position;
	point3f center;
	real radius;
	real height;
	biped_get_collision_capsule(player->unit_index, &center, &height, &radius);

	// Gather around the capsule midpoint, then test the center of its lower end.
	real extent = height * 0.5f + radius;
	point3f origin = destination;
	origin.z += extent;
	// Both collision calls use the same collection in this stack buffer.
	byte shapes_storage[sizeof(s_collision_shape_collection)];
	if (collision_gather_shapes_in_sphere(k_collision_teleporter_exit_mask, &origin, extent, height, radius,
		player->unit_index, NONE, (s_collision_shape_collection *)shapes_storage))
	{
		point3f point = destination;
		point.z += radius;
		// Only the header of the collision result is public. The buffer holds the full result.
		s_teleporter_exit_shape obstruction;
		if (collision_find_deepest_penetration((s_collision_shape_collection *)shapes_storage, &point, (s_shape_result *)&obstruction))
		{
			long object_index = obstruction.header.object_index;
			if (object_index != NONE)
			{
				s_teleporter_object *object =
					((s_teleporter_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
				if ((1 << object->type) & k_object_unit_mask)
				{
					long blocking_player_index = object->player_index;
					if (blocking_player_index != NONE)
					{
						s_player_datum *blocking_player = PLAYER_DATUM_AT(blocking_player_index);
						blocking_player->blocking_teleporter = true;
						game_engine_player_mark_changed(object->player_index_short, k_player_update_teleporter_warning_flag);
					}
				}
			}
			blocked = true;
		}
	}
	return blocked;
}

/* Tries to teleport the nearest player on foot within the entrance radius. While the teleporter recharges, it
   only counts down. After a trip, the player must go one tick without a mark from any ready entrance.
   If that player is still the nearest, the others must wait.
   The unit's heading changes by the difference in marker angles. While attempts stay blocked, the teleporter
   skips four seconds of blocked ticks between messages, even if the nearest player changes.
   A ready tick without a blocked attempt clears the message timer. */
// @retail 0x19cf20
void __stdcall teleporter_update(s_teleporter *teleporter)
{
	if (!teleporter->recharge_ticks)
	{
		/* Find the nearest player on foot inside the entrance radius. */
		real closest_distance_squared = g_teleporter_entrance_radius_squared;
		// Each marker begins with its position and yaw in radians.
		s_marker_position_angle const &entrance =
			(s_marker_position_angle const &)g_scenario->marker_entries[teleporter->entrance_marker_index];
		point3f position = entrance.position;
		real entrance_angle = entrance.angle;
		long closest_player = NONE;
		s_teleporter_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			long unit_index = iterator.player->unit_index;
			point3f unit_position;
			object_get_world_position(unit_index, &unit_position);
			vector3f delta;
			vector3d_from_points3d(&position, &unit_position, &delta);
			real distance_squared = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
			if (((s_teleporter_object_header *)g_object_headers->data)[unit_index & k_record_pool_index_mask]
					.object->parent_index == NONE &&
				closest_distance_squared > distance_squared)
			{
				closest_player = iterator.datum_index;
				closest_distance_squared = distance_squared;
			}
		}

		// Check eligibility after the search. A player still on an entrance can hold up the queue.
		if (closest_player != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(closest_player);
			if (!(player->flags_word & (1 << _teleporter_player_teleported_bit)))
			{
				if (!teleporter_exit_blocked(teleporter, closest_player))
				{
					// Report the trip before changing the unit's position.
					s_teleporter_object *object =
						((s_teleporter_object_header *)g_object_headers->data)[player->unit_index & k_record_pool_index_mask].object;
					vector3f forward = object->forward;
					point3f destination;
					real exit_angle;
					marker_get_position_and_angle(teleporter->exit_marker_index, &destination, &exit_angle);
					// Only the teleporter view names the trip bit in flags_word.
					((s_teleporter_player *)player)->has_teleported = true;
					s_event event;
					game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_teleported);
					event.cause_player_index = closest_player;
					event.recipient_player_index = closest_player;
					game_engine_event_send(&event);

					// Preserve the player's heading relative to the entrance and discard pitch.
					real angle = (real)atan2(forward.j, forward.i) + exit_angle - entrance_angle;
					forward.i = (real)cos(angle);
					forward.j = (real)sin(angle);
					forward.k = 0.0f;
					vector3f_normalize_get_length(&forward);
					object_detach_by_type(player->unit_index);
					object_set_position_and_axes(player->unit_index, &destination, &forward, g_real_math_up3d, NULL, false);
					if (player->user_index != NONE)
						player_control_point_view(player->user_index, &forward);

					// Recharge time comes from the multiplayer globals.
					s_teleporter_globals_definition *definition =
						(s_teleporter_globals_definition *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
					teleporter->recharge_ticks = real_to_long(g_game_time_globals->ticks_per_second *
						definition->runtime->constants->recharge_seconds);
				}
				else
				{
					// The message timer belongs to the exit, even when a different player is waiting.
					player = PLAYER_DATUM_AT(closest_player);
					if (teleporter->blocked_message_ticks > 0)
						teleporter->blocked_message_ticks--;
					else
					{
						teleporter->blocked_message_ticks = g_game_time_globals->ticks_per_second * k_teleporter_blocked_message_seconds;
						if (player->user_index != NONE)
							teleporter_display_blocked_message(closest_player);
						simulation_event_send_teleporter_blocked(player->unit_index);
					}
					return;
				}
			}
		}
		// Only the blocked path returns early and preserves the message countdown.
		teleporter->blocked_message_ticks = 0;
	}
	else
		teleporter->recharge_ticks--;
}

/* Runs one tick of all teleporters. A player can teleport again after a tick without a mark from any ready entrance.
   All entrances mark their players before anyone moves so that a player cannot travel twice in the same tick. */
// @retail 0x19cd10
void teleporters_update(void)
{
	s_record_pool *players = g_player_records;
	s_teleporter_player_iterator iterator;
	iterator.data = players;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
		iterator.player->near_entrance = false;
	s_multiplayer_match_state *match = g_multiplayer_match_state;
	for (long i = 0; i < match->teleporter_count; i++)
		teleporter_mark_players_near_entrance(&match->teleporters[i]);
	iterator.data = players;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		if (!(iterator.player->flags & (1 << _teleporter_player_near_entrance_bit)))
			iterator.player->has_teleported = false;
	}
	for (long j = 0; j < match->teleporter_count; j++)
	{
		teleporter_update(&match->teleporters[j]);
		match = g_multiplayer_match_state;
	}
}
