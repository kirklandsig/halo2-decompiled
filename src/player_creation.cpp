// @flags /O2 /arch:SSE /Gr
/* Adds players to a running game, brings players back who left or whose map is reset, and moves the players
   when the game switches to another part of the level (a structure BSP). */

#include "collision_flags.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "data_array.h"
#include "data_iterator.h"
#include "vehicle_ray.h"
#include <string.h>
#include "object_masks_storage.h"
#include "player_creation.h"
#include "game_state_module_callbacks.h"
#include "simulation_world_and_updates.h"
#include "player_lifecycle.h"
#include "ai.h"
#include "game_engine_shared_rules.h"
#include "player_interaction.h"
#include "simulation_entity_create.h"
#include "object_transforms.h"
#include "collision_queries.h"
#include "bipeds.h"
#include "player_relocation.h"
#include "record_pool.h"

#define k_vehicle_regroup_lift 1.0f

// Cutscene flags and trigger volumes both carry a position, but their strides differ.
struct s_regroup_flag
{
	byte unknown00[0x24];
	point3f position;
	real yaw;
	real pitch;
};
CHECK_OFFSET(s_regroup_flag, position, 0x24);
CHECK_SIZE(s_regroup_flag, 0x38);

struct s_switch_volume
{
	byte unknown00[0x24];
	point3f corner;
	byte unknown30[0x14];
};
CHECK_OFFSET(s_switch_volume, corner, 0x24);
CHECK_SIZE(s_switch_volume, 0x44);

// The slot keeps the player key and submitted settings across a map reset.
#pragma pack(push, 2)
struct s_player_creation_record
{
	bool active;
	bool has_left;
	short user_index;
	long controller_index;
	s_machine_address machine;
	dword key[3];
	byte unknown1a[2];
	dword configuration[sizeof(s_player_settings_block) / sizeof(dword)];
	byte unknownac[0xe4 - 0xac];
};
#pragma pack(pop)
CHECK_SIZE(s_player_creation_record, 0xe4);
CHECK_OFFSET(s_player_creation_record, has_left, 1);
CHECK_OFFSET(s_player_creation_record, key, 0xe);
CHECK_OFFSET(s_player_creation_record, configuration, 0x1c);

// Keep byte strides when the compiler chooses between a flag and a volume.
#define REGROUP_POSITION(markers, index) \
	((point3f *)((markers) + (index) * (long)sizeof(s_regroup_flag) + offsetof(s_regroup_flag, position)))

// Restores a returning player in the old slot and notifies the game engine. The simulation adds the
// player only if it is initialized and is not loading a saved game.
// @retail 0x14bf80
void __stdcall player_rejoin(long player_index, s_player_creation_record const *record)
{
	player_initialize_from_record(player_index, false, record);
	++((s_players_globals *)g_local_player_assignments)->player_count;
	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, player_index);
	game_engine_on_player_rejoined(player_index);
}

// Returns the new player's handle, or -1 for an occupied or out-of-range slot. A player who has left
// only reserves a slot. Notify the AI and game engine of active players and the simulation when ready.
// @retail 0x14bc00
long player_create(long player_index, s_player_creation_record const *record)
{
	long index = record_pool_allocate_at_index(g_player_records, player_index);
	if (index != NONE)
	{
		player_initialize_from_record(index, true, record);
		PLAYER_DATUM_AT(index)->spawn_count = 0;
		// Test the whole byte supplied with the slot.
		if (!*(byte const *)&record->has_left)
		{
			++((s_players_globals *)g_local_player_assignments)->player_count;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, index);
			ai_player_add(index);
			game_engine_on_player_joined(index);
		}
	}
	return index;
}

// Rejoin active players with their submitted settings. Unless the simulation is
// restarting, every slot goes back to waiting for its first spawn.
static __forceinline void players_pending_creation_process(s_record_pool_iterator *iterator_reference)
{
	long absolute_index;
	while ((absolute_index = data_next_absolute_index_inlined(iterator_reference->data,
		iterator_reference->index + 1)) != NONE)
	{
		byte *player = iterator_reference->data->data +
			iterator_reference->data->size * absolute_index;
		// The byte cursor keeps the compiler from widening the identifier load.
		long index = (*(short *)player << 16) | absolute_index;
		iterator_reference->index = absolute_index;
		if (!(((s_player_datum *)player)->flags & k_player_has_left_flag))
		{
			s_player_creation_record record;
			memset(&record, 0, sizeof(record));
			s_player_datum *datum = (s_player_datum *)player;
			record.machine = datum->machine_address;
			record.user_index = datum->machine_user_index;
			record.controller_index = datum->machine_controller_index;
			memcpy(record.key, datum->key, sizeof(record.key));
			record.active = true;
			memcpy(record.configuration, &datum->submitted_settings, sizeof(record.configuration));
			player_leave_game(index);
			player_initialize_from_record(index, false, &record);
			++((s_players_globals *)g_local_player_assignments)->player_count;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, index);
			game_engine_on_player_rejoined(index);
		}
		if (!g_simulation_restarting)
			((s_player_datum *)player)->flags |= k_player_initial_spawn_flag;
	}
}

// Makes the players anew in their slots before the map is reset, keeping identity, machine and configuration.
// @retail 0x14bac0
void players_prepare_for_map_reset()
{
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;

	// Keep the iterator address in the caller when the rejoin loop is inlined.
	s_record_pool_iterator *iterator_reference = &iterator;
	players_pending_creation_process(iterator_reference);
}

// After a trigger volume switches the structure BSP, the scenario can shift all players and their
// vehicles together, then regroup the other players. Even without a switch request, the game clears
// every player's cluster and updates the dead flags.
// @retail 0x14b6a0
void players_relocate_after_bsp_load()
{
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	short request = globals->bsp_switch_trigger_index;
	if (request != NONE)
	{
		long player_index = globals->bsp_switch_player_index;
		s_loaded_scenario *scenario = g_scenario;
		s_bsp_switch_trigger *record = (s_bsp_switch_trigger *)(scenario->relocations +
			request * (long)sizeof(s_bsp_switch_trigger));
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		if (record->destination_flag_index != NONE)
		{
			byte *markers = scenario->cutscene_flags;
			/* The offset runs from the origin cutscene flag or trigger volume to the destination flag. */
			point3f const *destination = REGROUP_POSITION(markers, record->destination_flag_index);
			point3f const *origin;
			if (record->origin_flag_index != NONE)
				origin = REGROUP_POSITION(markers, record->origin_flag_index);
			else
				origin = (point3f *)(scenario->trigger_volumes +
					record->trigger_volume_index * (long)sizeof(s_switch_volume) + offsetof(s_switch_volume, corner));
			vector3f offset;
			offset.i = destination->x - origin->x;
			offset.j = destination->y - origin->y;
			offset.k = destination->z - origin->z;

			/* Move each root object once even if it carries several players. */
			++g_object_masks_storage.stamp;
			g_object_masks_storage.active = true;
			s_data_datum_iterator player_walk;
			player_walk.data = g_player_records;
			player_walk.index = NONE;
			while (data_datum_iterator_next_called(&player_walk))
			{
				long unit = ((s_player_datum *)player_walk.datum)->unit_index;
				if (unit != NONE)
				{
					s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
					long root;
					do
					{
						root = unit;
						s_object_common_datum *object = headers[unit & 0xffff].object;
						unit = object->parent_index;
					}
					while (unit != NONE);
					long slot = root & 0xffff;

					if (g_object_masks_storage.marks[slot] != g_object_masks_storage.stamp)
					{
						g_object_masks_storage.marks[slot] = g_object_masks_storage.stamp;
						point3f translated;
						object_get_world_position(root, &translated);
						translated.x += offset.i;
						translated.y += offset.j;
						translated.z += offset.k;
						object_set_position_and_axes(root, &translated, NULL, NULL, NULL, false);
					}
				}
			}
			g_object_masks_storage.active = false;
		}

		// Other players can regroup on foot or bring a vehicle to the alternate flag.
		if (((s_players_globals *)g_local_player_assignments)->player_count > 1)
		{
			bool have_destination = false;
			bool have_alternate = false;
			point3f destination, alternate;
			// Each supplied flag must be clear. The game retries the same point unchanged.
			short target_marker = record->regroup_flag_index;
			if (target_marker != NONE)
			{
				s_regroup_flag *marker = &((s_regroup_flag *)scenario->cutscene_flags)[target_marker];
				point3f point = marker->position;
				while (collision_point_is_inside_solid(k_collision_level_geometry_mask,
					(s_vehicle_ray const *)&point, NONE, NONE))
				{
				}
				have_destination = true;
				destination = point;
			}
			short alternate_marker = record->alternate_flag_index;
			if (alternate_marker != NONE)
			{
				s_regroup_flag *marker = &((s_regroup_flag *)scenario->cutscene_flags)[alternate_marker];
				point3f point = marker->position;
				while (collision_point_is_inside_solid(k_collision_level_geometry_mask,
					(s_vehicle_ray const *)&point, NONE, NONE))
				{
				}
				have_alternate = true;
				alternate = point;
				alternate.z += k_vehicle_regroup_lift;
			}
			{
				point3f center;
				real height, radius;
				biped_get_collision_capsule(player->unit_index, &center, &height, &radius);
				/* Without a target flag, regroup near the triggering player only if the center is clear. */
				if (have_destination)
					destination.z += radius;
				else if (!collision_point_is_inside_solid(k_collision_level_geometry_mask,
					(s_vehicle_ray const *)&center, NONE, NONE))
				{
					destination = center;
					have_destination = true;
				}
			}

			// Leave the player who triggered the switch in place.
			if (have_destination)
			{
				s_data_datum_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (data_datum_iterator_next(&iterator))
				{
					// Byte addressing preserves both late accesses to the switch request.
					if (iterator.datum_index != *(long *)((byte *)g_local_player_assignments +
						offsetof(s_players_globals, bsp_switch_player_index)))
					{
						ai_dismount_other_bsp_riders(iterator.datum_index, g_scenario_loaded_structure);
						player_relocate_on_bsp_switch(iterator.datum_index, player->unit_index, &destination,
							have_alternate ? &alternate : NULL);
					}
				}
			}
		}
		*(short *)((byte *)g_local_player_assignments + offsetof(s_players_globals, bsp_switch_trigger_index)) = NONE;
	}

	// Every player needs a fresh cluster lookup in the new BSP.
	s_record_pool_iterator players;
	byte *player;

	players.data = g_player_records;
	players.index = NONE;
	while ((player = data_iterator_next_inlined(&players)) != NULL)
		((s_player_datum *)player)->cluster_index = NONE;
	players_update_dead_flags();
}
