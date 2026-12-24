// @flags /O2 /arch:SSE /Gr
/* Adds players to a running game, brings players back who left or whose map is reset, and moves the players
   when the game switches to another part of the level (a structure BSP). */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "data_iterator.h"
#include "simulation_view_records.h"
#include "vehicle_ray.h"
#include <string.h>

#include "object_masks_storage.h"

struct s_player_creation_record;
class c_simulation_world_state;
extern byte g_simulation_loading_game_state;
extern byte g_simulation_restarting;

/* what a player is made from: its controller, machine, identity (key) and configuration */
#pragma pack(push, 2)
struct s_player_creation_record
{
	bool active;
	bool field_2_2; /* set for a player who has left: it gets a slot but does not take part */
	short controller_index;
	long gamepad_index;
	s_machine_address machine;
	dword key[3];
	byte unknown1a[2];
	dword configuration[0x24];
	byte unknownac[0xe4 - 0xac];
};
#pragma pack(pop)

void __stdcall player_initialize_from_record(long index, bool reuse, s_player_creation_record const *record);
void simulation_world_add_player(c_simulation_world_state *world, long index);
void ai_player_add(long index);
void game_engine_on_player_joined(dword index);
void game_engine_on_player_rejoined(long index);
void player_leave_game(long index);
point3f *object_get_world_position(long object_index, point3f *point);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update);
bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray, long ignore, long ignore2);
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);
void ai_dismount_other_bsp_riders(long player_index, short value);
void __stdcall player_relocate_on_bsp_switch(long player_index, long target_index, point3f const *position,
	point3f const *alternate);
void players_update_dead_flags();

// Brings a returning player back in its old slot and tells the simulation and the game engine.
// @retail 0x14bf80
void __stdcall player_rejoin(long player_index, s_player_creation_record const *record)
{
	player_initialize_from_record(player_index, false, record);
	++*(long *)g_local_player_assignments;
	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, player_index);
	game_engine_on_player_rejoined(player_index);
}

// Makes a player in the requested slot and, unless it has left already, tells the simulation, the AI and the
// game engine. Returns the player's index, or -1 if the slot is taken.
// @retail 0x14bc00
long player_create(long player_index, s_player_creation_record const *record)
{
	long index = record_pool_allocate_at_index(g_player_records, player_index);
	if (index != NONE)
	{
		player_initialize_from_record(index, true, record);
		*(short *)(g_player_records->data + (index & 0xffff) * 0x21c + 0x218) = 0;
		if (!*((byte const *)record + 1))
		{
			++*(long *)g_local_player_assignments;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, index);
			ai_player_add(index);
			game_engine_on_player_joined(index);
		}
	}
	return index;
}

void players_prepare_for_map_reset();

/* Takes each player who has not left out of the game and lets it join again with the same data. Unless the
   simulation restarts, all players get flag 8, which marks one that has not spawned yet. */
static __forceinline void players_pending_creation_process(s_record_pool_iterator * iterator_reference)
{
	long absolute_index;
	while ((absolute_index = data_next_absolute_index_inlined(iterator_reference->data, iterator_reference->index + 1)) != NONE)
	{
		byte *player = iterator_reference->data->data + iterator_reference->data->size * absolute_index;
		long index = (*(short *)player << 16) | absolute_index;
		iterator_reference->index = absolute_index;
		if (!(player[2] & 2))
		{
			s_player_creation_record record;
			memset(&record, 0, sizeof(record));
			record.machine = *(s_machine_address *)(player + 0x14);
			record.controller_index = *(short *)(player + 0x1c);
			record.gamepad_index = *(long *)(player + 0x20);
			memcpy(record.key, player + 4, sizeof(record.key));
			record.active = true;
			memcpy(record.configuration, player + 0xd4, sizeof(record.configuration));
			player_leave_game(index);
			player_initialize_from_record(index, false, &record);
			++*(long *)g_local_player_assignments;
			if (g_simulation_initialized && !g_simulation_loading_game_state)
				simulation_world_add_player((c_simulation_world_state *)g_simulation_shared_game, index);
			game_engine_on_player_rejoined(index);
		}
		if (!g_simulation_restarting)
			player[2] |= 8;
	}
}

// Makes the players anew in their slots before the map is reset, keeping identity, machine and configuration.
// @retail 0x14bac0
void players_prepare_for_map_reset()
{
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	
	s_record_pool_iterator *iterator_reference = &iterator;
	players_pending_creation_process(iterator_reference);
}

// Moves the players after a structure BSP switch that a player set off by entering a trigger volume. The
// scenario's record of the switch may shift all players, with what they ride, by the offset from one cutscene
// flag (or the volume) to another. It may also name a flag to which the other players are brought, and one
// for those in vehicles; without the first flag they go to the player who set off the switch. Last, the
// cluster of every player is unset, to be found again.
// @retail 0x14b6a0
void players_relocate_after_bsp_load()
{
	byte *globals = (byte *)g_local_player_assignments;
	short request = *(short *)(globals + 0xa4);
	if (request != NONE)
	{
		long player_index = *(long *)(globals + 0xa8);
		byte *scenario = (byte *)g_scenario;
		byte *record = *(byte **)(scenario + 0x134) + request * 14;
		byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
		if (*(short *)(record + 8) != NONE)
		{
			byte *markers = *(byte **)(scenario + 0x1e4);
			point3f const *destination = (point3f *)(markers + *(short *)(record + 8) * 0x38 + 0x24);
			point3f const *origin;
			if (*(short *)(record + 6) != NONE)
				origin = (point3f *)(markers + *(short *)(record + 6) * 0x38 + 0x24);
			else
				origin = (point3f *)(*(byte **)(scenario + 0x10c) + *(short *)record * 0x44 + 0x24);
			vector3f offset;
			offset.i = destination->x - origin->x;
			offset.j = destination->y - origin->y;
			offset.k = destination->z - origin->z;
			/* each root object moves once, also if it carries several players */
			++g_object_masks_storage.stamp;
			g_object_masks_storage.active = true;
			s_data_datum_iterator player_walk;
			player_walk.data = g_player_records;
			player_walk.index = NONE;
			while (data_datum_iterator_next_called(&player_walk))
			{
				long unit = *(long *)(player_walk.datum + 0x2c);
				if (unit != NONE)
				{
					byte *headers = g_object_headers->data;
					long root;
					do
					{
						root = unit;
						byte *object = *(byte **)(headers + (unit & 0xffff) * 12 + 8);
						unit = *(long *)(object + 0x14);
					} while (unit != NONE);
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
		if (*(long *)g_local_player_assignments > 1)
		{
			bool have_destination = false;
			bool have_alternate = false;
			point3f destination, alternate;
			short target_marker = *(short *)(record + 0xa);
			if (target_marker != NONE)
			{
				byte *marker = *(byte **)(scenario + 0x1e4) + target_marker * 0x38;
				point3f point = *(point3f *)(marker + 0x24);
				while (collision_point_is_inside_solid(0x800005, (s_vehicle_ray const *)&point, NONE, NONE)) {}
				have_destination = true;
				destination = point;
			}
			short alternate_marker = *(short *)(record + 0xc);
			if (alternate_marker != NONE)
			{
				byte *marker = *(byte **)(scenario + 0x1e4) + alternate_marker * 0x38;
				point3f point = *(point3f *)(marker + 0x24);
				while (collision_point_is_inside_solid(0x800005, (s_vehicle_ray const *)&point, NONE, NONE)) {}
				have_alternate = true;
				alternate = point;
				alternate.z += 1.0f;
			}
			{
				point3f center;
				real height, radius;
				biped_get_collision_capsule(*(long *)(player + 0x2c), &center, &height, &radius);
				if (have_destination)
					destination.z += radius;
				else if (!collision_point_is_inside_solid(0x800005, (s_vehicle_ray const *)&center, NONE, NONE))
				{
					destination = center;
					have_destination = true;
				}
			}
			if (have_destination)
			{
				s_data_datum_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (data_datum_iterator_next(&iterator))
				{
					if (iterator.datum_index != *(long *)((byte *)g_local_player_assignments + 0xa8))
					{
						ai_dismount_other_bsp_riders(iterator.datum_index, g_scenario_loaded_structure);
						player_relocate_on_bsp_switch(iterator.datum_index, *(long *)(player + 0x2c), &destination,
							have_alternate ? &alternate : NULL);
					}
				}
			}
		}
		*(short *)((byte *)g_local_player_assignments + 0xa4) = NONE;
	}
	s_record_pool_iterator players;
	byte *player;

	players.data = g_player_records;
	players.index = NONE;
	while ((player = data_iterator_next_inlined(&players)) != NULL)
		*(short *)(player + 0x2a) = NONE;
	players_update_dead_flags();
}
