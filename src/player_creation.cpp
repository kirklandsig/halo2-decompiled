// @flags /O2 /arch:SSE /Gr
/* Adds players to a running game, restores returning players and moves players between parts of a level.
   Start at player_create for a new player or player_rejoin for a returning player.
   players_prepare_for_map_reset restores active players in their old slots.
   players_relocate_after_bsp_load moves the group when the game switches to another part
   of the level (a structure BSP). */

#include "collision_flags.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "data_array.h"
#include "data_iterator.h"
#include "vehicle_ray.h"
#include <string.h>
#include "object_search_marks.h"
#include "player_creation.h"
#include "game_option_records.h"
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
#include "cutscene_points.h"
#include "trigger_volumes.h"
#include "port_differences.h"

#define k_vehicle_regroup_lift 1.0f

// Reads the position member of scenario->cutscene_flags[index]. A trigger volume's corner
// is at the same offset in a larger record. Keep byte strides when the compiler chooses
// between a flag and a volume.
#define REGROUP_POSITION(flags, index) \
	((point3f *)((flags) + (index) * (long)sizeof(s_cutscene_flag) + offsetof(s_cutscene_flag, position)))

// Restores a returning player in the old slot and notifies the game engine. Even a record marked
// as having left counts as an active player here. The simulation adds the
// player only if it is initialized and is not loading a saved game.
// @retail 0x14bf80
void __stdcall player_rejoin(long player_index, s_session_player const *record)
{
	player_initialize_from_record(player_index, false, record);
	++g_local_player_assignments->player_count;
	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, player_index);
	game_engine_on_player_rejoined(player_index);
}

// Puts a new player into a free slot and fills in the player's record. Returns the new player's handle, or NONE
// for an occupied or out-of-range slot. A player who has left only reserves a slot. For an active player the
// function also tells the AI, the game engine and, when it is ready, the simulation.
// @retail 0x14bc00
long player_create(long slot_index, s_session_player const *record)
{
	long player_handle = record_pool_allocate_at_index(g_player_records, slot_index);
	if (player_handle != NONE)
	{
		player_initialize_from_record(player_handle, true, record);
		PLAYER_DATUM_AT(player_handle)->spawn_count = 0;
		// Only an active player counts and is announced. Any nonzero byte means that the player has left.
		if (!record->has_left_game)
		{
			++g_local_player_assignments->player_count;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, player_handle);
			ai_player_add(player_handle);
			game_engine_on_player_joined(player_handle);
		}
	}
	return player_handle;
}

// Makes every active player leave and rejoin in the same slot, with the settings the player submitted. Unless the
// simulation is restarting, every occupied slot goes back to waiting for its first spawn.
static __forceinline void players_rejoin_in_place(s_record_pool_iterator *iterator_reference)
{
	long absolute_index;
	while ((absolute_index = data_next_absolute_index_inlined(iterator_reference->data,
		iterator_reference->index + 1)) != NONE)
	{
		byte *player = iterator_reference->data->data +
			iterator_reference->data->size * absolute_index;
		// The high half of the handle is s_player_datum::identifier, the salt that distinguishes
		// successive occupants of the same slot. The short read through the byte cursor prevents a wider load.
		long player_handle = (*(short *)(player + (long)offsetof(s_player_datum, identifier)) << k_record_pool_salt_shift) |
			absolute_index;
		iterator_reference->index = absolute_index;
		if (!(((s_player_datum *)player)->flags & k_player_has_left_flag))
		{
			s_session_player record;
			memset(&record, 0, sizeof(record));
			s_player_datum *datum = (s_player_datum *)player;
			record.machine = datum->machine_address;
			record.machine_user_index = datum->machine_user_index;
			record.controller = datum->machine_controller_index;
			memcpy(&record.id, datum->key, sizeof(record.id));
			record.active = true;
			/* the settings go from the name to the rating */
			memcpy(record.name, &datum->submitted_settings, sizeof(datum->submitted_settings));
			player_leave_game(player_handle);
			player_initialize_from_record(player_handle, false, &record);
			++g_local_player_assignments->player_count;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, player_handle);
			game_engine_on_player_rejoined(player_handle);
		}
		if (!g_simulation_restarting)
			((s_player_datum *)player)->flags |= k_player_initial_spawn_flag;
	}
}

// Lets the active players join again in their own slots before the map resets. Each keeps the same identity,
// machine and submitted settings. Unless the simulation is restarting, every occupied slot is marked for a
// first spawn, even that of a player who has left.
// @retail 0x14bac0
void players_prepare_for_map_reset()
{
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;

	// The caller takes the iterator's address for the inlined rejoin loop to match the original's code.
	s_record_pool_iterator *iterator_reference = &iterator;
	players_rejoin_in_place(iterator_reference);
}

// Moves the players after a trigger volume has switched the level to another structure BSP. The scenario can
// shift all players and their vehicles together, then regroup the others at a flag or beside the player who
// touched the trigger. Failed placement on foot requests an immediate respawn. Even without a switch, the game clears
// every player's cluster (the region of the level occupied by the player) and updates the dead flags.
// @retail 0x14b6a0
void players_relocate_after_bsp_load()
{
	// The local assignments are the start of the player globals, which also hold the switch request.
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	short trigger_index = globals->bsp_switch_trigger_index;
	if (trigger_index != NONE)
	{
		long player_index = globals->bsp_switch_player_index;
		s_loaded_scenario *scenario = g_scenario;
		// This is &scenario->bsp_switch_triggers[trigger_index]. The byte arithmetic matches the original's code.
		s_bsp_switch_trigger *trigger = (s_bsp_switch_trigger *)((byte *)scenario->bsp_switch_triggers +
			trigger_index * (long)sizeof(s_bsp_switch_trigger));
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		if (trigger->destination_flag_index != NONE)
		{
			byte *flags = (byte *)scenario->cutscene_flags;
			/* The offset runs from the origin cutscene flag or trigger volume to the destination flag. */
			point3f const *destination = REGROUP_POSITION(flags, trigger->destination_flag_index);
			point3f const *origin;
			if (trigger->origin_flag_index != NONE)
				origin = REGROUP_POSITION(flags, trigger->origin_flag_index);
			else
			{
				// This is scenario->trigger_volume_entries[trigger->trigger_volume_index].position.
				// Indexing the array directly changes the code that selects the origin.
				origin = (point3f *)(scenario->trigger_volumes +
					trigger->trigger_volume_index * (long)sizeof(s_scenario_trigger_volume) +
					offsetof(s_scenario_trigger_volume, position));
			}
			vector3f offset;
			offset.i = destination->x - origin->x;
			offset.j = destination->y - origin->y;
			offset.k = destination->z - origin->z;

			/* Move each root object once even if it carries several players. */
			++g_object_search_marks.stamp;
			g_object_search_marks.active = true;
			s_data_datum_iterator player_walk;
			player_walk.data = g_player_records;
			player_walk.index = NONE;
			while (data_datum_iterator_next_called(&player_walk))
			{
				long object_index = ((s_player_datum *)player_walk.datum)->unit_index;
				if (object_index != NONE)
				{
					s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
					long root;
					do
					{
						root = object_index;
						s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
						object_index = object->parent_index;
					}
					while (object_index != NONE);
					long slot = root & k_object_pool_index_mask;

					if (g_object_search_marks.marks[slot] != g_object_search_marks.stamp)
					{
						g_object_search_marks.marks[slot] = g_object_search_marks.stamp;
						point3f translated;
						object_get_world_position(root, &translated);
						translated.x += offset.i;
						translated.y += offset.j;
						translated.z += offset.k;
						object_set_position_and_axes(root, &translated, NULL, NULL, NULL, false);
					}
				}
			}
			g_object_search_marks.active = false;
		}

		// Other players can regroup on foot or bring a vehicle to the alternate flag.
		if (g_local_player_assignments->player_count > 1)
		{
			bool have_on_foot_position = false;
			bool have_vehicle_position = false;
			point3f on_foot_position, vehicle_position;
			// Each supplied flag must be clear. The collision test reads only the point at the start of a ray.
			// The console tests a point inside solid ground forever. In the PC version it counts as no flag.
#define FLAG_IS_IN_SOLID_GROUND(point) \
	collision_point_is_inside_solid(k_collision_level_geometry_mask, (s_vehicle_ray const *)&(point), NONE, NONE)
			short regroup_flag = trigger->regroup_flag_index;
			if (regroup_flag != NONE)
			{
				s_cutscene_flag *flag = &scenario->cutscene_flags[regroup_flag];
				point3f point = flag->position;
				CONSOLE_ONLY(while (FLAG_IS_IN_SOLID_GROUND(point)) {})
				have_on_foot_position = PORT_OR_CONSOLE(!FLAG_IS_IN_SOLID_GROUND(point), true);
				on_foot_position = point;
			}
			short alternate_flag = trigger->alternate_flag_index;
			if (alternate_flag != NONE)
			{
				s_cutscene_flag *flag = &scenario->cutscene_flags[alternate_flag];
				point3f point = flag->position;
				CONSOLE_ONLY(while (FLAG_IS_IN_SOLID_GROUND(point)) {})
				have_vehicle_position = PORT_OR_CONSOLE(!FLAG_IS_IN_SOLID_GROUND(point), true);
				vehicle_position = point;
				vehicle_position.z += k_vehicle_regroup_lift;
			}
#undef FLAG_IS_IN_SOLID_GROUND
			{
				point3f center;
				real height, radius;
				biped_get_collision_capsule(player->unit_index, &center, &height, &radius);
				/* Raise a regroup flag by the triggering biped's radius. Without a flag, try the
				   center of the biped's lower collision sphere if that point is clear. */
				if (have_on_foot_position)
					on_foot_position.z += radius;
				else if (!collision_point_is_inside_solid(k_collision_level_geometry_mask,
					(s_vehicle_ray const *)&center, NONE, NONE))
				{
					on_foot_position = center;
					have_on_foot_position = true;
				}
			}

			// Regroup everyone except the triggering player. The earlier translation applied to all.
			if (have_on_foot_position)
			{
				s_data_datum_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (data_datum_iterator_next(&iterator))
				{
					// Read bsp_switch_player_index here and clear bsp_switch_trigger_index after regrouping.
					// Byte addressing preserves both late accesses to the switch request.
					if (iterator.datum_index != *(long *)((byte *)g_local_player_assignments +
						offsetof(s_players_globals, bsp_switch_player_index)))
					{
						ai_dismount_other_bsp_riders(iterator.datum_index, g_scenario_loaded_structure);
						player_relocate_on_bsp_switch(iterator.datum_index, player->unit_index, &on_foot_position,
							have_vehicle_position ? &vehicle_position : NULL);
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
