// @flags /O2 /arch:SSE /Gr
/* The link between the objects of the game and the simulation entities that stand for them in a network game:
   creating and ending the entity of an object, writing and reading an object's creation and state, smoothing
   the motion that a client shows, and giving units their players and actor slots. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include <string.h>

void scenario_object_name_encode(long object_name, s_bitstream *stream);

// Writes what a client needs to create an object: its definition, its placement in the scenario (13 bits),
// its map item (7 bits, 0 for none) and its emblem settings, which are left out when all three bytes are 0.
// @retail 0xa6660
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream, c_object_type_definition const *definition)
{
	scenario_object_name_encode(info->definition_index, stream);
	stream_write_bit(stream, info->placement_index != NONE);
	if (info->placement_index != NONE)
		stream_write_checked(stream, info->placement_index, 13);
	stream_write_checked(stream, (signed char)info->map_item_index + 1, 7);
	byte const *fields = (byte const *)info;
	if (!fields[0xc] && !fields[0xd] && !fields[0xe])
    {
        stream_write_bit(stream, false);
        return;
    }
    stream_write_bit(stream, true);
    {
		stream_write_checked(stream, fields[0xc], 6);
		stream_write_checked(stream, fields[0xd], 6);
		stream_write_checked(stream, fields[0xe], 4);
	}
}

__declspec(noinline) void *cache_tag_get_in_group(long group_tag, long tag_index);
void angles_get_forward_and_up(vector3f const *rotation, vector3f *forward, vector3f *up);
struct s_z_initial_placement_type
{
	byte unknown00[0xa];
	short placements_offset;
	short palette_offset;
	short placement_size;
};

struct s_z_initial_placement_block
{
	long count;
	byte *data;
};

struct s_z_initial_placement
{
	byte unknown00[8];
	point3f position;
	vector3f rotation;
	real scale;
};

struct s_z_initial_state
{
	point3f position;
	vector3f forward;
	vector3f up;
	real scale;
	byte unknown28[0x40 - 0x28];
	real body_vitality;
	byte can_recharge_body;
	byte unknown45[3];
	real shield_vitality;
	byte can_recharge_shield;
	byte unknown4d[3];
	byte region_count;
	byte unknown51[0x61 - 0x51];
	byte joint_count;
};

// Fills the state an object starts with, from its definition and its placement in the scenario. Without a
// placement it stands at the origin with scale 1. False if the definition is not that of an object.
// @retail 0xa5bd0
bool simulation_object_build_initial_state(s_entity_info const *info, s_z_initial_state *state, c_object_type_definition const *object_definition)
{
    bool result = false;
	if (cache_tag_get_in_group(0x6f626a65, info->definition_index))
	{
		byte *definition = g_tag_instances[info->definition_index & 0xffff].bytes;
		state->position = *g_real_math_origin3d;
		state->forward = *g_real_math_forward3d;
		state->up = *g_real_math_up3d;
		state->scale = 1.0f;
		if (info->placement_index != NONE)
		{
			s_z_initial_placement_type *type = (s_z_initial_placement_type *)g_object_type_definition_table[*(short *)definition];
			if (type->placements_offset != NONE && type->palette_offset != NONE)
			{
				long placement_size = ((s_z_initial_placement_type *)g_object_type_definition_table[*(short *)definition])->placement_size;
				s_z_initial_placement_block *block = (s_z_initial_placement_block *)((byte *)g_scenario + ((s_z_initial_placement_type *)g_object_type_definition_table[*(short *)definition])->placements_offset);
				long clamped = info->placement_index < 0 ? 0 : (block->count - 1 < info->placement_index ? block->count - 1 : info->placement_index);
				if (clamped == info->placement_index)
				{
					s_z_initial_placement *placement = (s_z_initial_placement *)(block->data + info->placement_index * placement_size);
					state->position = placement->position;
					angles_get_forward_and_up(&placement->rotation, &state->forward, &state->up);
					state->scale = placement->scale > 0.0f ? placement->scale : 1.0f;
				}
			}
		}
		state->region_count = 1;
		state->joint_count = 0;
		state->can_recharge_body = true;
		state->can_recharge_shield = true;
		long model_index = *(long *)(definition + 0x38);
		if (model_index != NONE)
		{
			byte *model = g_tag_instances[model_index & 0xffff].bytes;
			if (*(long *)(model + 0x60) > 0)
			{
				byte *settings = *(byte **)(model + 0x64);
				if (*(real *)(settings + 0x28) > 0.0f)
					state->body_vitality = 1.0f;
				if (*(real *)(settings + 0x8c) > 0.0f)
					state->shield_vitality = 1.0f;
				state->joint_count = settings[0xe0];
			}
			if (*(long *)(model + 0x70) > 0)
				state->region_count = (byte)*(long *)(model + 0x70);
		}
		result = true;
	}
	return result;
}

/* Finds the entity that an index stands for, or null when the index is stale: the entry then holds another
   entity. */
s_simulation_entity *simulation_entity_try_get(s_simulation_entity_table *table, long entity_index)
{
	s_simulation_entity *result = 0;
	if (table->entities[entity_index & 0x3ff].identifier == entity_index)
		result = &table->entities[entity_index & 0x3ff];
	return result;
}

/* The entity flags as the two functions below read them. Bit 2 (value 4) marks an entity that this machine
   created. */
struct s_z_entity_flags
{
	byte flags;
	byte unknown01[7];
};

struct s_z_entity_flags_table
{
	byte unknown00[0x44];
	s_z_entity_flags entries[1];
};

struct s_z_entity_flags_database
{
	byte unknown0000[0x20a4];
	s_z_entity_flags_table *flags;
};

struct s_z_entity_flags_world
{
	byte unknown00[4];
	s_z_entity_flags_database *database;
};

// Gets the simulation entity of an object if this machine created the entity, or -1.
// @retail 0xa5930
long simulation_object_get_owned_entity(long index)
{
	long result = NONE;
	if (index != NONE)
	{
		long identifier = ((s_object_header *)g_object_headers->data)[index & 0xffff].object->network_entity_index;
		if (identifier != NONE)
		{
			s_z_entity_flags_world *world = (s_z_entity_flags_world *)g_simulation_shared_game;
			if (world->database->flags->entries[identifier & 0x3ff].flags & 4)
				result = identifier;
		}
	}
	return result;
}

// Declared noinline to match the original's code.
__declspec(noinline) long simulation_object_get_received_entity(long index);

// Gets the simulation entity of an object if another machine created the entity, or -1.
// @retail 0xa5980
long simulation_object_get_received_entity(long index)
{
	long result = NONE;
	if (index != NONE)
	{
		long identifier = ((s_object_header *)g_object_headers->data)[index & 0xffff].object->network_entity_index;
		if (identifier != NONE)
		{
			s_z_entity_flags_world *world = (s_z_entity_flags_world *)g_simulation_shared_game;
			if (!(world->database->flags->entries[identifier & 0x3ff].flags & 4))
				result = identifier;
		}
	}
	return result;
}

// Tells whether this machine is a client (mode 4) and the object is its copy of one that the host controls.
// @retail 0xa7670
bool simulation_object_is_client_copy(long index)
{
	bool result = false;
	if (g_current_game_options->mode == 4)
		result = ((s_object_header *)g_object_headers->data)[index & 0xffff].object->network_entity_index != NONE;
	return result;
}

void simulation_entity_mark_changed(long index, dword mask);

// Marks parts of an object as changed, so that the host sends them to the clients. Bits 0 to 9 of the mask
// are the parts that simulation_object_write_update writes. Units have more: bit 10 their player and actor
// slot, bits 14 to 17 the types and bits 18 to 21 the states of their four weapons.
// @retail 0xa7a30
void simulation_object_mark_changed(long index, dword mask)
{
	s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	if (object->network_entity_index != NONE)
		simulation_entity_mark_changed(object->network_entity_index, mask);
}


struct s_z_entity_record
{
	long identifier;
	short type;
	bool active;
	byte unknown07;
	long object_index;
	byte unknown0c[0xc];
	long size;
	s_entity_data *data;
};

struct s_z_state_database
{
	byte unknown0000[0x20ac];
	s_z_entity_record entities[0x400];
};

struct s_z_state_world
{
	byte unknown00[4];
	s_z_state_database *database;
	long state;
};

// Reads the smoothed motion (s_z_copy_state) kept with the entity of an object; false when there is none.
// Only a world that replicates entities has it: state 4 is its host, state 5 a client.
// @retail 0xa9820
bool simulation_object_get_smoothing(long *block, long index)
{
	bool result = false;
	if (((s_z_state_world *)g_simulation_shared_game)->state == 4 || ((s_z_state_world *)g_simulation_shared_game)->state == 5)
	{
		s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
		if (object->network_entity_index != NONE)
		{
			s_z_entity_record *entity = &((s_z_state_world *)g_simulation_shared_game)->database->entities[object->network_entity_index & 0x3ff];
			if (entity->active)
			{
				long type = entity->type;
				s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
				if (definitions->definitions[type]->v34(entity->size, entity->data, block))
					result = true;
			}
		}
	}
	return result;
}

// Stores the smoothed motion with the entity of an object.
// @retail 0xa99f0
void simulation_object_set_smoothing(long index, long *block)
{
	if (((s_z_state_world *)g_simulation_shared_game)->state == 4 || ((s_z_state_world *)g_simulation_shared_game)->state == 5)
	{
		s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
		if (object->network_entity_index != NONE)
		{
			s_z_entity_record *entity = &((s_z_state_world *)g_simulation_shared_game)->database->entities[object->network_entity_index & 0x3ff];
			if (entity->active)
			{
				long type = entity->type;
				s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
				definitions->definitions[type]->v35(entity->size, entity->data, block);
			}
		}
	}
}


#include <string.h>

/* The motion that an object is shown with while a correction is smoothed out. Bit 0 of the flags is set while
   the position is smoothed, bit 1 while the axes are. The names of the axes are swapped, here and in the
   functions below: up holds the forward axis and forward the up axis. */
struct s_z_copy_state
{
	dword flags;
	vector3f position;
	vector3f forward;
	vector3f up;
};

PRIVATE inline void z_copy_state_clear(s_z_copy_state *state)
{
	state->flags = 0;
	memset(&state->position, 0, sizeof(*state) - sizeof(state->flags));
}

// Stops smoothing the motion of an object, so that it is shown where it is.
// @retail 0xa9640
void simulation_object_clear_smoothing(long index)
{
	s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	if (object->smoothing_flags & 1)
	{
		s_z_copy_state state;
		z_copy_state_clear(&state);
		simulation_object_get_smoothing((long *)&state, index);
		object->smoothing_flags &= ~1;
		state.flags = 0;
		simulation_object_set_smoothing(index, (long *)&state);
	}
}

// Starts smoothing the movement of an object from the given position.
// @retail 0xa96d0
void simulation_object_smooth_from_position(long index, vector3f const *position)
{
	s_z_copy_state state;
	z_copy_state_clear(&state);
	if (simulation_object_get_smoothing((long *)&state, index))
	{
		byte *flags = &((s_object_header *)g_object_headers->data)[index & 0xffff].object->smoothing_flags;
		*flags |= 1;
		state.flags |= 1;
		state.position = *position;
		simulation_object_set_smoothing(index, (long *)&state);
	}
}

// Starts smoothing the turning of an object from the given axes. The caller passes the forward axis as up and
// the up axis as forward.
// @retail 0xa9770
void simulation_object_smooth_from_orientation(long index, vector3f const *up, vector3f const *forward)
{
	s_z_copy_state state;
	z_copy_state_clear(&state);
	if (simulation_object_get_smoothing((long *)&state, index))
	{
		byte *flags = &((s_object_header *)g_object_headers->data)[index & 0xffff].object->smoothing_flags;
		*flags |= 1;
		state.flags |= 2;
		state.up = *up;
		state.forward = *forward;
		simulation_object_set_smoothing(index, (long *)&state);
	}
}

// Gets the position to show an object at while it is smoothed; false when its own position is to be used, as
// for every object with a parent.
// @retail 0xa98b0
bool simulation_object_get_smoothed_position(long index, vector3f *position)
{
	s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	bool result = false;
	if (object->parent_index == NONE && (object->smoothing_flags & 1))
	{
		s_z_copy_state state;
		z_copy_state_clear(&state);
		if (simulation_object_get_smoothing((long *)&state, index) && (state.flags & 1))
		{
			*position = state.position;
			result = true;
		}
	}
	return result;
}

// Gets the axes to show an object with while it is smoothed; false when its own are to be used, as for every
// object with a parent. The forward axis is stored in up and the up axis in forward.
// @retail 0xa9940
bool simulation_object_get_smoothed_orientation(long index, vector3f *up, vector3f *forward)
{
	s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	bool result = false;
	if (object->parent_index == NONE && (object->smoothing_flags & 1))
	{
		s_z_copy_state state;
		z_copy_state_clear(&state);
		if (simulation_object_get_smoothing((long *)&state, index) && (state.flags & 2))
		{
			*up = state.up;
			*forward = state.forward;
			result = true;
		}
	}
	return result;
}

/* A unit with the index of its simulation actor slot, and the actor slots of the world. */
struct s_z_unit_mapping_view
{
	byte unknown000[0xd4];
	long identifier;
	byte unknown0d8[0x130 - 0xd8];
	long mapping_index;
	byte unknown134[8];
	long player_index;
};

struct s_z_unit_mapping_entry
{
	long first;
	long second;
	long flags;
	byte unknown0c[0x90 - 0xc];
};

struct s_z_unit_mapping_world
{
	byte unknown000[0x8fc];
	s_z_unit_mapping_entry entries[1];
};

void __stdcall unit_set_active(long unit_index, bool active);
void player_set_unit(long player_index, long unit_index);
void players_update_dead_flags(void);
long weapon_get_inventory_slot(long object_index);

// Frees the simulation actor slot of a unit, so that the unit is no longer active, and marks the change for
// sending.
// @retail 0xa7bc0
void simulation_unit_release_actor_slot(long index)
{
	s_z_unit_mapping_view *object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	if (object->mapping_index != NONE)
	{
		s_z_unit_mapping_world *world = (s_z_unit_mapping_world *)g_simulation_shared_game;
		s_z_unit_mapping_entry *entry = &world->entries[object->mapping_index];
		entry->first = NONE;
		entry->second = NONE;
		entry->flags = 0;
		object->mapping_index = NONE;
		unit_set_active(index, false);
		object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
		if (object->identifier != NONE)
			simulation_entity_mark_changed(object->identifier, 0x400);
	}
}

// Takes the player off a unit, keeps the unit as the player's previous one and updates who counts as dead.
// @retail 0xa94b0
void simulation_unit_remove_player(long index)
{
	s_z_unit_mapping_view *object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	long player_index = object->player_index;
	byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
	*(long *)(player + 0x30) = *(long *)(player + 0x2c);
	player_set_unit(player_index, NONE);
	players_update_dead_flags();
}

// Marks the state of a weapon as changed on the unit that carries it, so that the host sends its rounds. Only
// the host (mode 5) gets past the tests, which are written this way to match the original's code.
// @retail 0xa7cd0
void simulation_weapon_mark_ammunition_changed(long index)
{
	long mode = g_current_game_options->mode;
	if (mode >= 4 && mode <= 5)
	{
		switch (mode)
		{
		case 2:
		case 4:
			break;
		default:
		{
		byte *object = (byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
		long parent = NONE;
		if (object[0x12c] & 1)
			parent = *(long *)(object + 0x154);
		long slot = weapon_get_inventory_slot(index);
		if (parent != NONE && slot >= 0 && slot < 4)
			simulation_object_mark_changed(parent, 1 << (slot + 18));
			break;
		}
		}
	}
}

// Moves the smoothed position 45 percent of the way to the true one. Within 0.05 world units it takes the
// true position and ends. The repeated and volatile reads match the original's code.
// @retail 0xa9a70
void simulation_object_blend_position(long index, s_z_copy_state *state)
{
	byte *object = (byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
	struct { vector3f difference; } geometry;
	vector3f const *position = (vector3f const *)(object + 0x64);
	vector3f *saved = &state->position;
	vector3f &difference = geometry.difference;
	difference.i = *(real const *)(object + 0x64) - state->position.i;
	difference.j = position->j - saved->j;
	difference.k = position->k - saved->k;
	if (sqrt(difference.i * difference.i + (difference.j * difference.j + difference.k * difference.k)) > 0.05000000074505806f)
	{
		saved->i = ((real volatile *)saved)[0] * 0.550000011920929f + ((real const volatile *)position)[0] * 0.44999998807907104f;
		real const *component = &saved->j;
		saved->j = *component * 0.550000011920929f + position->j * 0.44999998807907104f;
		saved->k = saved->k * 0.550000011920929f + position->k * 0.44999998807907104f;
	}
	else
	{
		*saved = *position;
		state->flags &= ~1;
	}
}

// Gets the player who controls a biped or vehicle in a network game: its own or, when it has none, that of
// its driver (which is 0) or gunner (which is 1). False when there is no player.
// @retail 0xa7700
bool simulation_unit_get_controlling_player(long index, long which, long *player_out)
{
	long player = NONE;
	long mode = g_current_game_options->mode;
	if (mode >= 4 && mode <= 5)
	{
		byte *object = (byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
		if ((1 << object[0xaa]) & 3)
		{
			player = *(long *)(object + 0x13c);
			switch (which)
			{
			case 0:
				if (player == NONE && *(long *)(object + 0x248) != NONE)
				{
					byte *parent = (byte *)((s_object_header *)g_object_headers->data)[*(long *)(object + 0x248) & 0xffff].object;
					player = *(long *)(parent + 0x13c);
				}
				break;
			case 1:
				if (player == NONE && *(long *)(object + 0x24c) != NONE)
				{
					byte *parent = (byte *)((s_object_header *)g_object_headers->data)[*(long *)(object + 0x24c) & 0xffff].object;
					player = *(long *)(parent + 0x13c);
				}
				break;
			default:
				break;
			}
		}
	}
	if (player_out)
		*player_out = player;
	return player != NONE;
}

// Declared noinline to match the original's code.
__declspec(noinline) bool simulation_unit_is_local_on_client(long index, long which);

// Tells whether this machine is a client and one of its own players controls the unit. which is as in
// simulation_unit_get_controlling_player.
// @retail 0xa76b0
bool simulation_unit_is_local_on_client(long index, long which)
{
	bool result = false;
	if (g_current_game_options->mode == 4 && simulation_unit_get_controlling_player(index, which, &index))
	{
		byte *player = g_player_records->data + (index & 0xffff) * 0x21c;
		result = *(short *)(player + 0x28) != NONE;
	}
	return result;
}

bool biped_is_airborne(long object_index);
bool unit_is_playing_death_animation(long unit_index);

// Tells whether a biped moves in a way that the host's corrections must not steer: it is dead and not in the
// air, plays an animation of dying, or was hit on a lethal region (bit 27 of its state flags).
// @retail 0xaa970
bool biped_is_moving_freely(long index)
{
 s_object_header *header = &((s_object_header *)g_object_headers->data)[index & 0xffff];
 bool result = false;
 if (!header->type_and_cluster[0])
 {
  s_object_view *object = header->object;
  if ((TEST_FIELD_BIT(object->is_body_depleted) && !biped_is_airborne(index)) || unit_is_playing_death_animation(index) ||
   (bool)((*(dword *)((byte *)object + 0x134) >> 27) & 1))
   result = true;
 }
 return result;
}

#include "object_surface_lighting.h"
#include "real_math_types.h"
#include "vector_products.h"

// Keeps a correction of a vehicle's position or velocity from counting as acceleration that is felt. The
// place (+0x270) from which the vehicle's ride acceleration is measured moves along with the correction.
// Those of the riders move by what the change in velocity adds in one tick, and their acceleration is
// smoothed more for one tick (bit 28 of their state flags).
// @retail 0xaa9e0
void vehicle_discount_correction(long index, point3f const *previous_position, vector3f const *velocity)
{
 s_object_header *header = &((s_object_header *)g_object_headers->data)[index & 0xffff];
 if (header->type_and_cluster[0] == 1)
 {
  s_record_pool *objects = g_object_headers;
  byte *object = (byte *)header->object;
  real elapsed = g_game_time_globals->rate;
  vector3f velocity_change;
  s_object_child_iterator iterator;

  if (previous_position)
  {
   vector3f displacement;

   vector3d_from_points3d(previous_position, (point3f const *)(object + 0x64), &displacement);
   /* The place is written once as a pointer and once in full to match the original's code. */
   vector3f *accumulated = (vector3f *)(object + 0x270);
   vector3f_add(accumulated, &displacement, (vector3f *)(object + 0x270));
  }
  if (velocity)
  {
   velocity_change.i = velocity->i - *(real *)(object + 0x88);
   velocity_change.j = velocity->j - *(real *)(object + 0x8c);
   velocity_change.k = velocity->k - *(real *)(object + 0x90);
   velocity_change.i *= elapsed;
   velocity_change.j *= elapsed;
   velocity_change.k *= elapsed;
  }
  unit_rider_iterator_begin(&iterator, index);
  while (unit_rider_iterator_next(&iterator))
  {
   byte *child = (byte *)((s_object_header *)objects->data)[iterator.child_index & 0xffff].object;

   if (velocity)
   {
    vector3f *accumulated = (vector3f *)(child + 0x270);

    vector3f_add(accumulated, &velocity_change, (vector3f *)(child + 0x270));
   }
   *(dword *)(child + 0x134) |= 0x10000000;
  }
 }
}

long simulation_entity_type_from_definition(long tag_index, bool flag);
void simulation_entity_delete(long identifier, long object_index);
void object_dispatch_detach_simulation_entity(long object_index);
struct s_effect_object_placement;

__declspec(noinline)
// Tells whether this machine may create the object itself; a client may not if the host replicates its kind.
// @retail 0xa7640
bool simulation_object_can_create_here(s_effect_object_placement *data)
{
 long tag_index = *(long *)data;
 if (tag_index == NONE) return false;
 if (g_current_game_options->mode == 4)
 {
  if (simulation_entity_type_from_definition(tag_index, true) == NONE) return true;
  return false;
 }
 return true;
}

// Ends the simulation entity of an object and clears the link between them.
// @retail 0xa7a60
void simulation_object_release_entity(long index)
{
 s_object_header *header = &((s_object_header *)g_object_headers->data)[index & 0xffff];
 long identifier = header->object->network_entity_index;
 if (identifier != NONE)
 {
  simulation_entity_delete(identifier, index);
  s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
  object_dispatch_detach_simulation_entity(index);
  object->network_entity_index = NONE;
  object->smoothing_flags = 0;
 }
}

// Lists an object and the variant objects attached to it (bit 26 of their flags) that need entities, with the
// entity type of each. It ends when the lists are full, at maximum.
// @retail 0xa7970
void __stdcall simulation_object_gather_entity_types(long index, bool flag, long maximum, long *count, long *types, long *objects)
{
 s_object_header *header = &((s_object_header *)g_object_headers->data)[index & 0xffff];
 s_object_view *object = header->object;
 if (!(header->flags & 0x10) && object->network_entity_index == NONE)
 {
  long type = simulation_entity_type_from_definition(object->definition_index, flag);
  if (type != NONE && *count < maximum)
  {
   types[*count] = type;
   objects[*count] = index;
   ++*count;
   for (long child = object->first_child; child != NONE; child = object->next_sibling)
   {
    object = ((s_object_header *)g_object_headers->data)[child & 0xffff].object;
    if ((bool)((*(dword *)((byte *)object + 4) >> 26) & 1))
     simulation_object_gather_entity_types(child, false, maximum, count, types, objects);
   }
  }
 }
}

#include "engine_peer.h"
struct c_entry_table
{
 void capture_from_game(dword identifier);
};
long simulation_entity_new(long handler_index, long object_index);

// Creates and announces the simulation entity for the globals of the current game engine.
// @retail 0xa77c0
void game_engine_globals_create_entity()
{
 c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
 if (engine)
 {
  long type = engine->get_current_id();
  if (type != NONE)
  {
   long identifier = simulation_entity_new(type, NONE);
   if (identifier != NONE)
   {
    s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
    c_entry_table *table = (c_entry_table *)&world->database->table;
    g_multiplayer_match_state->globals_entity_index = identifier;
    table->capture_from_game(identifier);
   }
  }
 }
}

// Creates and announces the simulation entity (type 8) for a group of 32 breakable surfaces, on the host
// only.
// @retail 0xa8e90
void breakable_surface_group_create_entity(long slot)
{
 long mode = g_current_game_options->mode;
 if (mode >= 4 && mode <= 5 && mode != 4)
 {
  long identifier = simulation_entity_new(8, slot);
  if (identifier != NONE)
  {
   s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
   ((c_entry_table *)&world->database->table)->capture_from_game(identifier);
   if (slot >= 0 && slot < 8) g_breakable_surface_slot_tables.slot_identifiers[slot] = identifier;
  }
 }
}

struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);

// Fills the placement of a new object from the creation info and state received, and clears the flags of the
// parts it used. state is the address of an s_z_initial_state, and the flags are those of
// simulation_object_write_update. False for an object that the scenario places.
// @retail 0xa5d90
bool simulation_object_fill_placement(void *data, s_entity_info *info, long *flags, long state, c_object_type_definition const *definition)
{
 bool result = false;
 byte *creation = (byte *)data;
 if (info->placement_index == NONE)
 {
  object_placement_set_defaults(data, info->definition_index, NONE, 0);
  *(dword *)(creation + 0x18) |= 0x12;
  *(long *)(creation + 0xa8) = *(long *)((byte *)info + 0xc);
  if (*flags & 2)
  {
   *(point3f *)(creation + 0x1c) = *(point3f *)state;
   *flags &= ~2;
  }
  if (*flags & 4)
  {
   *(vector3f *)(creation + 0x28) = *(vector3f *)(state + 0xc);
   *(vector3f *)(creation + 0x34) = *(vector3f *)(state + 0x18);
   *flags &= ~4;
  }
  if (*flags & 8)
  {
   *(real *)(creation + 0x58) = *(real *)(state + 0x24);
   *flags &= ~8;
  }
  if (*flags & 0x10)
  {
   *(vector3f *)(creation + 0x40) = *(vector3f *)(state + 0x28);
   *flags &= ~0x10;
  }
  if (*flags & 0x20)
  {
   *(vector3f *)(creation + 0x4c) = *(vector3f *)(state + 0x34);
   *flags &= ~0x20;
  }
  result = true;
 }
 return result;
}

#include "bitstream_vectors.h"
void simulation_read_position(s_bitstream *stream, real *position, long bits);
void bitstream_read_direction_and_length(s_bitstream *stream, vector3f *out, real lo, real hi, long bits);
bool vector3f_is_finite(vector3f const *vector);
bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up);

/* Reads a number of the given bits and spreads it over lo to hi. maximum is the number that stands for hi. */
PRIVATE inline real z_decode_state_scalar(s_bitstream *stream, long bits, long maximum, real lo, real hi)
{
 long value = bitstream_read_number(stream, bits);
 real result;
 if (!value) result = lo;
 else if (value >= maximum) result = hi;
 else result = ((maximum - value) * lo + value * hi) * (1.0f / maximum);
 return result;
}
PRIVATE inline bool z_state_real_valid(real value)
{
 return (*(long *)&value & 0x7f800000) != 0x7f800000;
}

// Reads the changed parts of an object and sets the flag of each part that came. False if a value is out of
// its range or the stream ran out. The parts and their order are those of simulation_object_write_update. The
// number of joints is read twice to match the original's code.
// @retail 0xa6d50
bool simulation_object_read_update(long flags_address, long state_address, s_bitstream *stream, c_object_type_definition const *definition)
{
 bool result = true;
 long *flags = (long *)flags_address;
 byte *state = (byte *)state_address;
 if (bitstream_read_flag(stream))
 {
  *(bool *)(state + 0x4d) = bitstream_read_flag(stream);
  *flags |= 1;
 }
 if (bitstream_read_flag(stream))
 {
  simulation_read_position(stream, (real *)state, 16);
  *flags |= 2;
  result = vector3f_is_finite((vector3f *)state) != false;
 }
 if (bitstream_read_flag(stream))
 {
  bitstream_read_forward_and_up(stream, (vector3f *)(state + 0xc), (vector3f *)(state + 0x18));
  *flags |= 4;
  if (result && (vectors_are_orthonormal((vector3f *)(state + 0xc), (vector3f *)(state + 0x18)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  *(real *)(state + 0x24) = z_decode_state_scalar(stream, 7, 127, 0.0f, 10.0f);
  *flags |= 8;
  if (result && (z_state_real_valid(*(real *)(state + 0x24)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  bitstream_read_direction_and_length(stream, (vector3f *)(state + 0x28), 0.03f, 350.0f, 10);
  *flags |= 0x10;
  if (result && (vector3f_is_finite((vector3f *)(state + 0x28)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  bitstream_read_direction_and_length(stream, (vector3f *)(state + 0x34), 0.03f, 30.0f, 8);
  *flags |= 0x20;
  if (result && (vector3f_is_finite((vector3f *)(state + 0x34)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  *(real *)(state + 0x40) = z_decode_state_scalar(stream, 8, 254, -1.0f, 1.0f);
  *(bool *)(state + 0x44) = bitstream_read_flag(stream);
  *flags |= 0x40;
  if (result && (z_state_real_valid(*(real *)(state + 0x40)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  *(real *)(state + 0x48) = z_decode_state_scalar(stream, 8, 254, 0.0f, 3.0f);
  *(bool *)(state + 0x4c) = bitstream_read_flag(stream);
  *flags |= 0x80;
  if (result && (z_state_real_valid(*(real *)(state + 0x48)))) result = true; else result = false;
 }
 if (bitstream_read_flag(stream))
 {
  state[0x50] = (byte)bitstream_read_number(stream, 4);
  if (result && (state[0x50] <= 16)) result = true; else result = false;
  for (long i = 0; i < 16; ++i)
  {
   state[0x51 + i] = (byte)bitstream_read_number(stream, 3);
   if (result && (state[0x51 + i] < 12)) result = true; else result = false;
  }
  *flags |= 0x100;
 }
 if (stream_read_bit(stream))
 {
  state[0x61] = (byte)bitstream_read_number(stream, 5);
  if (result && (state[0x61] <= 16)) result = true; else result = false;
  if (state[0x61] > 0)
  {
   long first_bit_count = state[0x61];
   *(word *)(state + 0x62) = (word)bitstream_read_number(stream, first_bit_count);
   long bit_count = state[0x61];
   *(word *)(state + 0x64) = (word)bitstream_read_number(stream, bit_count);
  }
  *flags |= 0x200;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3))
  return true;
 return false;
}

bool simulation_entities_new(long *identifiers, long count, long const *handler_indices, long const *object_indices);
void object_attach_simulation_entity(long object_index, long value);

// Creates and announces the simulation entities for an object and its variant objects, on the host only.
// @retail 0xa7870
void __stdcall simulation_object_create_entities(long index)
{
 long mode = g_current_game_options->mode;
 if (mode >= 4 && mode <= 5)
 {
  switch (mode)
  {
  case 2:
  case 4:
   break;
  default:
   {
    long count = 0;
    long objects[4], types[4], identifiers[4];
    simulation_object_gather_entity_types(index, true, 4, &count, types, objects);
    if (count == 1)
    {
     long identifier = simulation_entity_new(types[0], objects[0]);
     if (identifier != NONE)
     {
      s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
      c_entry_table *table = (c_entry_table *)&world->database->table;
      object_attach_simulation_entity(objects[0], identifier);
      table->capture_from_game(identifier);
     }
    }
    else if (count > 1 && simulation_entities_new(identifiers, count, types, objects))
    {
     s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
     c_entry_table *table = (c_entry_table *)&world->database->table;
     for (long i = 0; i < count; ++i)
     {
      long identifier = identifiers[i];
      object_attach_simulation_entity(objects[i], identifier);
      table->capture_from_game(identifier);
     }
    }
   }
   break;
  }
 }
}

#include "flags_writer.h"
void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside);
void bitstream_write_flag(s_bitstream *stream, bool value);
void bitstream_write_forward_and_up(s_bitstream *stream, vector3f const *up, vector3f const *forward);
void bitstream_write_direction_and_length(s_bitstream *stream, vector3f const *vector, real lo, real hi, long bits);
void bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);

PRIVATE inline void z_encode_state_scalar(s_bitstream *stream, real value, real minimum, real multiplier, long bits)
{
 bitstream_write_number(stream, real_to_long((value - minimum) * multiplier), bits);
}

// Writes the changed parts of an object to a stream, as far as they fit. b has the flags of the parts to
// write, c is the address of the flags to which those written are added, d that of the state and e that of
// the stream; g is the number of bits that must stay free. a or f asks for a position that is still inside
// the world after the loss of precision. False if there is no room at all.
// @retail 0xa69a0
bool simulation_object_write_update(long a, long b, long c, long d, long e, bool f, long g)
{
 bool result = false;
 long const *requested_reference = &b;
 s_bitstream *stream = (s_bitstream *)e;
 byte const *state = (byte const *)d;
 s_flags_writer writer;
 flags_writer_initialize(&writer, stream, 0, 10, *requested_reference, g);
 if (writer.space)
 {
 if (flags_writer_begin(&writer, 0, "dead-exists"))
  bitstream_write_flag(stream, *(bool const *)(state + 0x4d));
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 1, "position-exists"))
 {
  bool absolute = (byte)a != 0 || f;
  simulation_write_position(stream, (real const *)state, 16, absolute);
 }
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 2, "forward-and-up-exists"))
  bitstream_write_forward_and_up(stream, (vector3f const *)(state + 0xc), (vector3f const *)(state + 0x18));
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 3, "scale-exists"))
  z_encode_state_scalar(stream, *(real const *)(state + 0x24), 0.0f, 12.699999809265137f, 7);
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 4, "translational-velocity-exists"))
  bitstream_write_direction_and_length(stream, (vector3f const *)(state + 0x28), 0.03f, 350.0f, 10);
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 5, "angular-velocity-exists"))
  bitstream_write_direction_and_length(stream, (vector3f const *)(state + 0x34), 0.03f, 30.0f, 8);
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 6, "body-vitality-exists"))
 {
  z_encode_state_scalar(stream, *(real const *)(state + 0x40), -1.0f, 127.0f, 8);
  bitstream_write_flag(stream, *(bool const *)(state + 0x44));
 }
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 7, "shield-vitality-exists"))
 {
  z_encode_state_scalar(stream, *(real const *)(state + 0x48), 0.0f, 84.66666412353516f, 8);
  bitstream_write_flag(stream, *(bool const *)(state + 0x4c));
 }
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 8, "region-state-exists"))
 {
  stream_write_checked(stream, state[0x50], 4);
  for (long i = 0; i < 16; ++i) stream_write_checked(stream, state[0x51 + i], 3);
 }
 flags_writer_end(&writer);
 if (flags_writer_begin(&writer, 9, "constraint-state-exists"))
 {
  stream_write_checked(stream, state[0x61], 5);
  if (state[0x61] > 0)
  {
   bitstream_write_number_checked(stream, *(word const *)(state + 0x62), state[0x61]);
   bitstream_write_number_checked(stream, *(word const *)(state + 0x64), state[0x61]);
  }
 }
 flags_writer_end(&writer);
 *(dword *)c |= writer.written;
 result = true;
 }
 return result;
}

quaternionf *quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);
void quaternion_get_angle_and_axis(quaternionf const *q, real *angle, vector3f *axis);
matrix3x3 *matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *q);

PRIVATE inline void z_orientation_matrix(vector3f const *forward, vector3f const *up, matrix3x3 *matrix)
{
 vector3f *left = &matrix->left;
 matrix->forward = *forward;
 left->i = up->j * forward->k - forward->j * up->k;
 left->j = forward->i * up->k - forward->k * up->i;
 left->k = up->i * forward->j - forward->i * up->j;
 matrix->up = *up;
}

// Turns the smoothed axes 35 percent of the way to the true ones, or takes the true ones and ends. The test
// compares the angles of the two rotations from the world's axes, not the angle between them, so the
// smoothing also ends at once when the true rotation has the smaller angle.
// @retail 0xa9b40
void simulation_object_blend_orientation(long index, s_z_copy_state *state)
{
 byte *object = (byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
 real saved_angle = 0.0f;
 real current_angle = 0.0f;
 matrix3x3 saved_matrix, current_matrix;
 quaternionf saved_rotation, current_rotation, blended;
 vector3f saved_axis, current_axis;
 z_orientation_matrix(&state->up, &state->forward, &saved_matrix);
 vector3f const *current_up = (vector3f const *)(object + 0x7c);
 z_orientation_matrix((vector3f const *)(object + 0x70), current_up, &current_matrix);
 vector3f const *current_forward = (vector3f const *)(object + 0x70);
 quaternion_from_matrix3x3(&saved_matrix, &saved_rotation);
 quaternion_from_matrix3x3(&current_matrix, &current_rotation);
 quaternion_get_angle_and_axis(&saved_rotation, &saved_angle, &saved_axis);
 quaternion_get_angle_and_axis(&current_rotation, &current_angle, &current_axis);
 if (current_angle - saved_angle > 0.0001f)
 {
  real weight = 0.35f;
  real dot = saved_rotation.i * current_rotation.i + saved_rotation.j * current_rotation.j +
   saved_rotation.k * current_rotation.k + saved_rotation.w * current_rotation.w;
  if (dot < 0.0f) weight = -0.35f;
  blended.i = current_rotation.i * weight + saved_rotation.i * 0.65f;
  blended.j = current_rotation.j * weight + saved_rotation.j * 0.65f;
  blended.k = current_rotation.k * weight + saved_rotation.k * 0.65f;
  blended.w = current_rotation.w * weight + saved_rotation.w * 0.65f;
  quaternion_unit_or_identity(&blended);
  matrix3x3_from_quaternion(&current_matrix, &blended);
  state->up = current_matrix.forward;
  state->forward = current_matrix.up;
 }
 else
 {
  state->up = *current_forward;
  state->forward = *current_up;
  state->flags &= ~2;
 }
}

// Moves the smoothed position and axes of an object closer to the true ones, once each tick. The smoothing
// ends when both have arrived or the object is attached to a parent.
// @retail 0xa9570
void simulation_object_update_smoothing(long index)
{
 s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
 if (object->smoothing_flags & 1)
 {
  if (*(long *)((byte *)object + 0x14) != NONE)
   simulation_object_clear_smoothing(index);
  else
  {
   bool changed = false;
   s_z_copy_state state;
   z_copy_state_clear(&state);
   simulation_object_get_smoothing((long *)&state, index);
   if (state.flags & 1)
   {
    simulation_object_blend_position(index, &state);
    changed = true;
   }
   if (state.flags & 2)
   {
    simulation_object_blend_orientation(index, &state);
    changed = true;
   }
   if (changed)
   {
    simulation_object_set_smoothing(index, (long *)&state);
    if (state.flags) return;
   }
   object->smoothing_flags &= ~1;
  }
 }
}

class c_simulation_world_state;
long simulation_world_add_actor(long index, c_simulation_world_state *world, long value);

// Gives a unit without a player the simulation actor slot that the host named, if that slot is free.
// @retail 0xa9500
bool simulation_unit_assign_actor_slot(long unit_index, long index)
{
 s_object_header *headers = (s_object_header *)g_object_headers->data;
 s_z_unit_mapping_view *object = (s_z_unit_mapping_view *)headers[unit_index & 0xffff].object;
 bool result = false;
 if (object->player_index == NONE)
 {
  s_z_unit_mapping_world *world = (s_z_unit_mapping_world *)g_simulation_shared_game;
  if (world->entries[index].first == NONE)
  {
   long mapping = simulation_world_add_actor(index, (c_simulation_world_state *)world, unit_index);
   object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
   object->mapping_index = mapping;
   unit_set_active(unit_index, true);
   result = true;
  }
 }
 return result;
}

// Gives the unit of a new actor a simulation actor slot and creates its entities, on the host only.
// @retail 0xa7b30
void simulation_unit_begin_actor(long index)
{
 long mode = g_current_game_options->mode;
 if (mode >= 4 && mode <= 5)
 {
  switch (mode)
  {
  case 2:
  case 4:
   break;
  default:
  {
   s_z_unit_mapping_view *object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
   object->mapping_index = simulation_world_add_actor(NONE, (c_simulation_world_state *)g_simulation_shared_game, index);
   unit_set_active(index, true);
   simulation_object_create_entities(index);
   object = (s_z_unit_mapping_view *)((s_object_header *)g_object_headers->data)[index & 0xffff].object;
   if (object->identifier != NONE)
    simulation_entity_mark_changed(object->identifier, 0x400);
   break;
  }
  }
 }
}

// Unlinks an object from its entity without ending the entity, then deletes the object.
// @retail 0xa7ab0
void simulation_object_delete_keep_entity(long index)
{
 s_object_view *object = ((s_object_header *)g_object_headers->data)[index & 0xffff].object;
 long identifier = object->network_entity_index;
 if (identifier != NONE)
 {
  object_dispatch_detach_simulation_entity(index);
  object->network_entity_index = NONE;
  object->smoothing_flags = 0;
  long state = ((s_z_state_world *)g_simulation_shared_game)->state;
  s_z_state_world *world = (s_z_state_world *)g_simulation_shared_game;
  if (state == 4 || state == 5)
  {
   s_z_entity_record *entity = &world->database->entities[identifier & 0x3ff];
   entity->active = false;
   entity->object_index = NONE;
  }
  object_request_deletion(index);
 }
}

/* The definition at an index of the scenario's list of definitions that messages can name, or NONE. */
PRIVATE inline long creation_definition_lookup(byte *globals, long index)
{
    long result = NONE;
    if (globals)
    {
        long count = *(long *)(globals + 0x3d8);
        if (count > 0 && (index < 0 ? 0 : index > count - 1 ? count - 1 : index) == index)
            result = (*(long **)(globals + 0x3dc))[index];
    }
    return result;
}

// Reads what simulation_object_write_creation wrote, and tells whether it is valid for this scenario: the
// definition is known and the map item, if there is one, exists.
// @retail 0xa6810
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream, c_object_type_definition const *definition)
{
    long definition_index = NONE;
    long index = bitstream_read_number(stream, 9) - 1;
    byte *globals = (byte *)g_scenario;
    if (index != NONE)
        definition_index = creation_definition_lookup(globals, index);
    info->definition_index = definition_index;
    if (bitstream_read_flag(stream))
        info->placement_index = bitstream_read_number(stream, 13);
    else
        info->placement_index = NONE;
    info->map_item_index = (byte)(bitstream_read_number(stream, 7) - 1);
    if (bitstream_read_flag(stream))
    {
        ((byte *)info)[0xc] = (byte)bitstream_read_number(stream, 6);
        ((byte *)info)[0xd] = (byte)bitstream_read_number(stream, 6);
        ((byte *)info)[0xe] = (byte)bitstream_read_number(stream, 4);
    }
    else
    {
        ((byte *)info)[0xc] = 0;
        ((byte *)info)[0xd] = 0;
        ((byte *)info)[0xe] = 0;
    }
    bool valid = stream->bit_position <= stream->size_in_bytes * 8 && info->definition_index != NONE;
    if (info->map_item_index != 0xff)
        valid = valid && (char)info->map_item_index >= 0 && (char)info->map_item_index < *(long *)(globals + 0x120);
    return valid;
}

bool __stdcall player_spawn_unit(long player_index);

// Puts a player in control of a unit, whose actor slot is freed first. False if the player has left the game
// or has a unit already.
// @retail 0xa9440
bool simulation_unit_set_player(long unit_index, long player_index)
{
    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
    bool result = false;
    if (!(player[2] & 2) && *(long *)(player + 0x2c) == NONE)
    {
        byte *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
        if (*(long *)(unit + 0x130) != NONE)
            simulation_unit_release_actor_slot(unit_index);
        player_set_unit(player_index, unit_index);
        player_spawn_unit(player_index);
        result = true;
    }
    return result;
}
