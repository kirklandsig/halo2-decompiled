// @flags /O2 /arch:SSE /Gr
/* Links game objects to their simulation entities in a network game. An entity is the network's record of an
   object or of shared state. It holds the data that creates an object and the state that updates change. The host keeps
   an entity for each object it replicates. A receiving machine can have the entity before it has the object.
   This file also reads and writes the creation data and the state of objects, smooths their motion, gives units their
   players and actor slots, and creates the entities of the game engine's globals and of breakable surfaces.
   Start at simulation_object_create_entities for how the host announces an object, at
   simulation_object_write_update and simulation_object_read_update for the changes that travel afterwards, and at
   simulation_object_update_smoothing for how a machine hides the jump when a position is corrected. */

#include "items.h"
#include "simulation_types.h"
#include "tag_groups.h"
#include "object_kinds.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "scenario_object_placement.h"
#include "unit_record.h"
#include "x87_round.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include <string.h>
#include "simulation_player_control_encoding.h"
#include "map_tags_and_load_progress.h"
#include "euler_vector_conversion.h"
#include "simulation_entity_create.h"
#include "object_deletion.h"
#include "units.h"
#include "player_lifecycle.h"
#include "player_interaction.h"
#include "weapon_holder.h"
#include "biped_airborne.h"
#include "unit_object_type.h"
#include "object_dispatch_sse.h"
#include "object_transforms.h"
#include "simulation_position_encoding.h"
#include "real_math_validity.h"
#include "orthonormal_vectors.h"
#include "object_base_type.h"
#include "bitstream_reading_and_writing.h"
#include "matrix4x3.h"
#include "vector_basis_and_quaternion.h"
#include "simulation_world_and_updates.h"
#include "unit_accessors.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "game_engine_interface.h"
#include "bitstream_vectors.h"
#include "flags_writer.h"
#include "simulation_view_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "object_lifecycle.h"
#include "object_dispatch.h"
#include "object_script_values.h"
#include "game_loop.h"
#include "weapons.h"
#include "player_team_colors.h"

// The field widths in bits for creation and updates, with constants for encoding and checking the values.
enum
{
	k_scenario_placement_bits = 13,
	k_map_item_bits = 7,
	k_no_map_item = 0xff,
	k_object_scale_bits = 7,
	k_object_scale_maximum = 127,
	k_vitality_bits = 8,
	k_vitality_maximum = 254,
	k_region_count_bits = 4,
	k_region_state_bits = 3,
	k_region_state_limit = 12,
	k_joint_count_bits = 5,
	k_joint_mask_bits = 16
};

// The ranges of the numbers that an update sends as small integers. A factor turns the value above its minimum into a code.
#define k_object_scale_limit 10.0f
#define k_object_scale_factor 12.7f
#define k_body_vitality_minimum -1.0f
#define k_body_vitality_factor 127.0f
#define k_shield_vitality_limit 3.0f
#define k_shield_vitality_factor 84.666664f

// Bits of three different fields. The first is in an object's smoothing_flags, the next two are in the flags of
// s_object_smoothing_state, and the last is in a unit's state_flags.
enum
{
	k_object_smoothing_active = 1,
	k_smooth_position = 1,
	k_smooth_orientation = 2,
	k_unit_smooth_acceleration = 1 << _unit_smooth_acceleration_bit
};

// Each tick blends the saved pose with the object's current pose using the weights below.
// Position smoothing ends within the snap distance in world units. Rotation smoothing continues only when
// the current angle from the world axes exceeds the saved angle by more than the snap angle in radians.
#define k_position_snap_distance 0.05f
#define k_saved_position_weight 0.55f
#define k_current_position_weight 0.45f
#define k_orientation_snap_angle 0.0001f
#define k_current_rotation_weight 0.35f
#define k_saved_rotation_weight 0.65f

// Writes what a client needs to create an object: its definition, its placement in the scenario (13 bits),
// the index of its map item plus one (7 bits, 0 for none) and its emblem settings, which are left out when all three
// bytes are 0. A map item is an entry of g_scenario->netgame_equipment, where a multiplayer game places items and
// vehicles.
// @retail 0xa6660
void __stdcall simulation_object_write_creation(s_entity_info const *info, s_bitstream *stream, c_object_type_definition const *definition)
{
	scenario_definition_index_encode(info->definition_index, stream);
	stream_write_bit(stream, info->placement_index != NONE);
	if (info->placement_index != NONE)
		stream_write_checked(stream, info->placement_index, k_scenario_placement_bits);
	stream_write_checked(stream, (signed char)info->map_item_index + 1, k_map_item_bits);
	s_entity_info const *fields = info;
	if (!fields->emblem_foreground && !fields->emblem_background && !fields->emblem_flags)
	{
		stream_write_bit(stream, false);
		return;
	}
	stream_write_bit(stream, true);
	{
		stream_write_checked(stream, fields->emblem_foreground, k_emblem_index_bits);
		stream_write_checked(stream, fields->emblem_background, k_emblem_index_bits);
		stream_write_checked(stream, fields->emblem_flags, k_emblem_flag_bits);
	}
}

// Where the scenario places an object: the start of s_scenario_object_placement, up to its scale. The full record is
// longer, and the object type gives its size.
struct s_scenario_placement_transform
{
	short palette_index;
	short name_index;
	dword flags;
	point3f position;
	vector3f rotation;
	real scale;
};
CHECK_OFFSET(s_scenario_placement_transform, position, 8);
CHECK_OFFSET(s_scenario_placement_transform, scale, 0x20);

// Builds the initial state and returns true if the definition is an object tag.
// The caller clears the state first. A valid scenario placement supplies the position, axes and scale.
// Without one the object starts at the origin with scale 1.
// @retail 0xa5bd0
bool simulation_object_build_initial_state(s_entity_info const *info, s_simulation_object_state *state, c_object_type_definition const *object_definition)
{
	bool result = false;
	if (cache_tag_get_in_group(_tag_code_object, info->definition_index))
	{
		s_object_definition *definition = (s_object_definition *)g_tag_instances[info->definition_index & k_tag_index_mask].bytes;
		state->position = *g_real_math_origin3d;
		state->forward = *g_real_math_forward3d;
		state->up = *g_real_math_up3d;
		state->scale = 1.0f;
		if (info->placement_index != NONE)
		{
			s_object_type_definition *type = g_object_type_definition_table[definition->object_type];
			if (type->scenario_datums_offset != NONE && type->scenario_palette_offset != NONE)
			{
				long placement_size = g_object_type_definition_table[definition->object_type]->scenario_datum_size;
				s_scenario_block *block = (s_scenario_block *)((byte *)g_scenario +
					g_object_type_definition_table[definition->object_type]->scenario_datums_offset);
				long clamped = info->placement_index < 0 ? 0 :
					(block->count - 1 < info->placement_index ? block->count - 1 : info->placement_index);
				if (clamped == info->placement_index)
				{
					s_scenario_placement_transform *placement =
						(s_scenario_placement_transform *)(block->elements + info->placement_index * placement_size);
					state->position = placement->position;
					angles_get_forward_and_up(&placement->rotation, &state->forward, &state->up);
					state->scale = placement->scale > 0.0f ? placement->scale : 1.0f;
				}
			}
		}
		// Start with a single region. The model supplies the actual counts and vitality.
		state->region_count = 1;
		state->joint_count = 0;
		state->can_recharge_body = true;
		state->can_recharge_shield = true;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
			if (model->damage_info_count > 0)
			{
				s_damage_info *settings = model->damage_info;
				if (settings->maximum_body_vitality > 0.0f)
					state->body_vitality = 1.0f;
				if (settings->maximum_shield_vitality > 0.0f)
					state->shield_vitality = 1.0f;
				state->joint_count = settings->joint_count_byte;
			}
			if (model->region_count > 0)
				state->region_count = (byte)model->region_count;
		}
		result = true;
	}
	return result;
}

/* Returns the entity for an identifier, or null if the slot is empty or now holds another entity.
   The caller must exclude NONE because a free slot also has that identifier. */
s_simulation_entity *simulation_entity_try_get(c_simulation_entity_database *table, long entity_index)
{
	s_simulation_entity *result = 0;
	if (table->entries[entity_index & k_entity_index_mask].identifier == entity_index)
		result = &table->entries[entity_index & k_entity_index_mask];
	return result;
}

// Returns the identifier of the object's simulation entity if this machine currently owns it, or NONE.
// Ownership can move to a new host.
// @retail 0xa5930
long simulation_object_get_owned_entity(long object_index)
{
	long result = NONE;
	if (object_index != NONE)
	{
		long identifier = OBJECT_DATUM_AT(object_index)->replication_entity_index;
		if (identifier != NONE)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			if (world->distribution->entity_store.slot_table->slots[identifier & k_entity_index_mask].flags & _replication_slot_locally_owned_flag)
				result = identifier;
		}
	}
	return result;
}

// Returns the object's entity identifier if another machine owns it, or NONE.
// Declared noinline to match the original's code.
__declspec(noinline) long simulation_object_get_received_entity(long index);

// Returns the identifier of the object's simulation entity while another machine owns it, or NONE.
// @retail 0xa5980
long simulation_object_get_received_entity(long object_index)
{
	long result = NONE;
	if (object_index != NONE)
	{
		long identifier = OBJECT_DATUM_AT(object_index)->replication_entity_index;
		if (identifier != NONE)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			if (!(world->distribution->entity_store.slot_table->slots[identifier & k_entity_index_mask].flags & _replication_slot_locally_owned_flag))
				result = identifier;
		}
	}
	return result;
}

// Returns true on a client for any object linked to a simulation entity.
// @retail 0xa7670
bool simulation_object_is_client_copy(long object_index)
{
	bool result = false;
	if (g_current_game->simulation_mode == _simulation_distributed_client)
		result = OBJECT_DATUM_AT(object_index)->replication_entity_index != NONE;
	return result;
}

// Marks the selected fields of an object's simulation entity as changed if the host owns it.
// The host compares them with the live object on the next flush.
// @retail 0xa7a30
void simulation_object_mark_changed(long object_index, dword mask)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->replication_entity_index != NONE)
		simulation_entity_mark_changed(object->replication_entity_index, mask);
}

// Returns true if it copies the object's saved motion (s_object_smoothing_state) from its entity into block.
// Returns false if no saved motion is available. Both the host and the client keep this state in distributed games.
// The type methods pass it as an array of longs.
// @retail 0xa9820
bool simulation_object_get_smoothing(long *block, long object_index)
{
	bool result = false;
	if (((c_simulation_world_state *)g_simulation_shared_game)->role == _world_distributed_authority ||
		((c_simulation_world_state *)g_simulation_shared_game)->role == _world_distributed_client)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (object->replication_entity_index != NONE)
		{
			s_simulation_entity *entity = &((c_simulation_world_state *)g_simulation_shared_game)->distribution->
				entity_store.entries[object->replication_entity_index & k_entity_index_mask];
			if (entity->has_game_entity)
			{
				long type = entity->entity_type;
				s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
				if (definitions->definitions[type]->get_smoothing(entity->state_size, entity->object_state, block))
					result = true;
			}
		}
	}
	return result;
}

// Stores the smoothed motion with the entity of an object.
// @retail 0xa99f0
void simulation_object_set_smoothing(long object_index, long *block)
{
	if (((c_simulation_world_state *)g_simulation_shared_game)->role == _world_distributed_authority ||
		((c_simulation_world_state *)g_simulation_shared_game)->role == _world_distributed_client)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (object->replication_entity_index != NONE)
		{
			s_simulation_entity *entity = &((c_simulation_world_state *)g_simulation_shared_game)->distribution->
				entity_store.entries[object->replication_entity_index & k_entity_index_mask];
			if (entity->has_game_entity)
			{
				long type = entity->entity_type;
				s_entity_definitions *definitions = (s_entity_definitions *)g_simulation_definition_registry;
				definitions->definitions[type]->set_smoothing(entity->state_size, entity->object_state, block);
			}
		}
	}
}

/* The motion that an object is shown with while a correction is smoothed out. Bit 0 of the flags is set while
   the position is smoothed and bit 1 while the axes are smoothed. */
struct s_object_smoothing_state
{
	dword flags;
	vector3f position;
	vector3f up;
	vector3f forward;
};
CHECK_SIZE(s_object_smoothing_state, 0x28);

// Clears the flags, the position and the axes.
PRIVATE inline void object_smoothing_state_clear(s_object_smoothing_state *state)
{
	state->flags = 0;
	memset(&state->position, 0, sizeof(*state) - sizeof(state->flags));
}

// Stops smoothing the motion of an object, so that it is shown where it is. Smoothing shows an object that the network has
// moved on its way from the old place to the new one, while the game itself uses the new place at once.
// @retail 0xa9640
void simulation_object_clear_smoothing(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->smoothing_flags & k_object_smoothing_active)
	{
		s_object_smoothing_state state;
		object_smoothing_state_clear(&state);
		simulation_object_get_smoothing((long *)&state, object_index);
		object->smoothing_flags &= ~(long)k_object_smoothing_active;
		state.flags = 0;
		simulation_object_set_smoothing(object_index, (long *)&state);
	}
}

// Starts smoothing the movement of an object from the given position.
// @retail 0xa96d0
void simulation_object_smooth_from_position(long object_index, vector3f const *position)
{
	s_object_smoothing_state state;
	object_smoothing_state_clear(&state);
	if (simulation_object_get_smoothing((long *)&state, object_index))
	{
		byte *flags = &OBJECT_DATUM_AT(object_index)->smoothing_flags;
		*flags |= (long)k_object_smoothing_active;
		state.flags |= k_smooth_position;
		state.position = *position;
		simulation_object_set_smoothing(object_index, (long *)&state);
	}
}

// Starts smoothing the turn of an object from the given axes.
// @retail 0xa9770
void simulation_object_smooth_from_orientation(long object_index, vector3f const *forward, vector3f const *up)
{
	s_object_smoothing_state state;
	object_smoothing_state_clear(&state);
	if (simulation_object_get_smoothing((long *)&state, object_index))
	{
		byte *flags = &OBJECT_DATUM_AT(object_index)->smoothing_flags;
		*flags |= (long)k_object_smoothing_active;
		state.flags |= k_smooth_orientation;
		state.forward = *forward;
		state.up = *up;
		simulation_object_set_smoothing(object_index, (long *)&state);
	}
}

// Returns true if it supplies the smoothed position to use when displaying the object.
// On false use the object's own position. Objects with a parent always use their own position.
// @retail 0xa98b0
bool simulation_object_get_smoothed_position(long object_index, vector3f *position)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool result = false;
	if (object->parent_index == NONE && (object->smoothing_flags & k_object_smoothing_active))
	{
		s_object_smoothing_state state;
		object_smoothing_state_clear(&state);
		if (simulation_object_get_smoothing((long *)&state, object_index) && (state.flags & k_smooth_position))
		{
			*position = state.position;
			result = true;
		}
	}
	return result;
}

// Returns true if it supplies the smoothed axes to use when displaying the object.
// On false use the object's own axes. Objects with a parent always use their own axes.
// @retail 0xa9940
bool simulation_object_get_smoothed_orientation(long object_index, vector3f *forward, vector3f *up)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool result = false;
	if (object->parent_index == NONE && (object->smoothing_flags & k_object_smoothing_active))
	{
		s_object_smoothing_state state;
		object_smoothing_state_clear(&state);
		if (simulation_object_get_smoothing((long *)&state, object_index) && (state.flags & k_smooth_orientation))
		{
			*forward = state.forward;
			*up = state.up;
			result = true;
		}
	}
	return result;
}

// Frees the simulation actor slot of a unit and asks to deactivate the unit. An actor slot is one of the 16 entries of
// world->actors. It holds the unit that a computer-controlled character moves and the last controls for that unit.
// The host marks the change for sending.
// @retail 0xa7bc0
void simulation_unit_release_actor_slot(long unit_index)
{
	s_unit_record *object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
	if (object->actor_slot_index != NONE)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		s_simulation_world_actor *entry = &world->actors[object->actor_slot_index];
		entry->actor_slot_index = NONE;
		entry->unit_index = NONE;
		entry->world = 0;
		object->actor_slot_index = NONE;
		unit_set_active(unit_index, false);
		object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
		if (object->replication_entity_index != NONE)
			simulation_entity_mark_changed(object->replication_entity_index, k_unit_control_flag);
	}
}

// Takes the player off a unit, keeps the unit as the player's previous one and updates who counts as dead.
// @retail 0xa94b0
void simulation_unit_remove_player(long unit_index)
{
	s_unit_record *object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
	long player_index = object->controlling_player;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	player->previous_unit_index = player->unit_index;
	player_set_unit(player_index, NONE);
	players_update_dead_flags();
}

// Marks the round counts and battery use of a carried weapon as changed. They belong to the entity of the unit that carries
// it. Only the host (_simulation_distributed_authority) gets past the tests, which are written this way to match the
// original's code.
// @retail 0xa7cd0
void simulation_weapon_mark_ammunition_changed(long weapon_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		switch (mode)
		{
		case _simulation_synchronous_client:
		case _simulation_distributed_client:
			break;
		default:
		{
			s_weapon_firing_view *object = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
			long parent = NONE;
			if (object->item_flags & k_item_carried_flag)
				parent = object->unit_index;
			long slot = weapon_get_inventory_slot(weapon_index);
			if (parent != NONE && slot >= 0 && slot < k_unit_weapon_slot_count)
				simulation_object_mark_changed(parent, 1 << (slot + (long)k_unit_first_weapon_state_field));
			break;
		}
		}
	}
}

// Moves the smoothed position 45 percent of the way to the true one. Within 0.05 world units it takes the
// true position and ends. The repeated and volatile reads match the original's code.
// @retail 0xa9a70
void simulation_object_blend_position(long object_index, s_object_smoothing_state *state)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	struct
	{
		vector3f difference;
	} geometry;
	// The inlined blend uses byte addressing for these loads to match the original's code.
	vector3f const *position = (vector3f const *)((byte *)object + (long)offsetof(s_object_common_datum, position));
	vector3f *saved = &state->position;
	vector3f &difference = geometry.difference;
	difference.i = object->position.x - state->position.i;
	difference.j = position->j - saved->j;
	difference.k = position->k - saved->k;
	if (sqrt(difference.i * difference.i + (difference.j * difference.j + difference.k * difference.k)) > k_position_snap_distance)
	{
		saved->i = ((real volatile *)saved)[0] * k_saved_position_weight + ((real const volatile *)position)[0] * k_current_position_weight;
		real const *component = &saved->j;
		saved->j = *component * k_saved_position_weight + position->j * k_current_position_weight;
		saved->k = saved->k * k_saved_position_weight + position->k * k_current_position_weight;
	}
	else
	{
		*saved = *position;
		state->flags &= ~k_smooth_position;
	}
}

// Returns true if it finds a player controlling the unit in a distributed game.
// If the unit has no player of its own, it tries the driver or gunner as requested.
// If supplied, player_out receives the player index on success or NONE on failure.
// @retail 0xa7700
bool simulation_unit_get_controlling_player(long unit_index, long fallback_seat, long *player_out)
{
	long player = NONE;
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		s_unit_record *object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
		if ((1 << object->object_type) & k_object_unit_mask)
		{
			player = object->controlling_player;
			switch (fallback_seat)
			{
			case _control_fallback_driver:
				if (player == NONE && object->driver_index != NONE)
				{
					s_unit_record *occupant = (s_unit_record *)OBJECT_DATUM_AT(object->driver_index);
					player = occupant->controlling_player;
				}
				break;
			case _control_fallback_gunner:
				if (player == NONE && object->gunner_index != NONE)
				{
					s_unit_record *occupant = (s_unit_record *)OBJECT_DATUM_AT(object->gunner_index);
					player = occupant->controlling_player;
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

// Returns true if a local player controls the unit on this distributed client.
// Declared noinline to match the original's code.
__declspec(noinline) bool simulation_unit_is_local_on_client(long object_index, long fallback_seat);

// Tells whether this machine is a distributed client and one of its own players controls the unit. fallback_seat is as in
// simulation_unit_get_controlling_player.
// @retail 0xa76b0
bool simulation_unit_is_local_on_client(long object_index, long fallback_seat)
{
	bool result = false;
	// Non-units fail the lookup. On success the player index replaces the unit index.
	if (g_current_game->simulation_mode == _simulation_distributed_client &&
		simulation_unit_get_controlling_player(object_index, fallback_seat, &object_index))
	{
		s_player_datum *player = PLAYER_DATUM_AT(object_index);
		result = player->user_index != NONE;
	}
	return result;
}

// Tells whether a motion correction must skip steering a biped. Steering corrects an object through its velocities
// instead of moving it at once. A death animation or a hit on a lethal
// region rules out steering. Body depletion alone rules it out only when biped_is_airborne returns false.
// @retail 0xaa970
bool biped_skips_steering(long object_index)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	bool result = false;
	if (header->type == _object_kind_biped)
	{
		s_object_common_datum *object = header->object;
		if ((TEST_FIELD_BIT(object->body_depleted) && !biped_is_airborne(object_index)) || unit_is_playing_death_animation(object_index) ||
			(bool)((((s_unit_record *)object)->state_flags >> (long)_unit_hit_lethal_region_bit) & 1))
			result = true;
	}
	return result;
}

// Adjusts the saved ride positions of a vehicle and its riders for a network correction that is about to be applied.
// unit_update_ride_acceleration measures acceleration from these positions, and too much of it can throw riders out of
// their seats.
// Adds the incoming velocity minus the current velocity, times one tick, to each rider's saved ride position.
// This offsets one tick of the velocity change in the next sample. The change can still affect the following sample.
// Adds the current position minus the incoming position to the vehicle's own saved ride position. This is opposite to
// the move, so the vehicle's next sample counts the move twice. The riders' saved positions do not take in the move.
// Gives each rider's next sample less weight in the smoothed acceleration, which the animations use.
// @retail 0xaa9e0
void vehicle_discount_correction(long vehicle_index, point3f const *incoming_position, vector3f const *velocity)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[vehicle_index & k_object_pool_index_mask];
	if (header->type == _object_kind_vehicle)
	{
		s_record_pool *objects = g_object_headers;
		s_object_common_datum *object = header->object;
		real elapsed = g_game_time_globals->seconds_per_tick;
		vector3f velocity_change;
		s_object_child_iterator iterator;

		if (incoming_position)
		{
			vector3f displacement;

			vector3d_from_points3d(incoming_position, &object->position, &displacement);
			/* The place is written once as a pointer and once in full to match the original's code. */
			vector3f *accumulated = (vector3f *)&((s_unit_record *)object)->previous_ride_position;
			vector3f_add(accumulated, &displacement, (vector3f *)&((s_unit_record *)object)->previous_ride_position);
		}
		if (velocity)
		{
			velocity_change.i = velocity->i - object->linear_velocity.i;
			velocity_change.j = velocity->j - object->linear_velocity.j;
			velocity_change.k = velocity->k - object->linear_velocity.k;
			velocity_change.i *= elapsed;
			velocity_change.j *= elapsed;
			velocity_change.k *= elapsed;
		}
		unit_rider_iterator_begin(&iterator, vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			s_unit_record *child = (s_unit_record *)((s_object_header_datum *)objects->data)[iterator.child_index & k_object_pool_index_mask].object;

			if (velocity)
			{
				vector3f *accumulated = (vector3f *)&child->previous_ride_position;

				vector3f_add(accumulated, &velocity_change, (vector3f *)&child->previous_ride_position);
			}
			child->state_flags |= k_unit_smooth_acceleration;
		}
	}
}

// Tells whether this machine may create the object itself. A missing tag rules out creation.
// A distributed client leaves replicated kinds to the host.
// Declared noinline to match the original's code.
__declspec(noinline)
// @retail 0xa7640
bool simulation_object_can_create_here(s_object_placement_data *placement)
{
	long tag_index = placement->tag_index;
	if (tag_index == NONE)
		return false;
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		if (simulation_entity_type_from_definition(tag_index, true) == NONE)
			return true;
		return false;
	}
	return true;
}

// Detaches an object from its simulation entity and clears its smoothing flags. Only a locally owned
// entity outside a chain or at its head queues deletion. At the head, deletion covers the whole chain.
// A chain is the entities of an object and its variant children, which are created and deleted together.
// @retail 0xa7a60
void simulation_object_release_entity(long object_index)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	long identifier = header->object->replication_entity_index;
	if (identifier != NONE)
	{
		simulation_entity_delete(identifier, object_index);
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		object_dispatch_detach_simulation_entity(object_index);
		object->replication_entity_index = NONE;
		object->smoothing_flags = 0;
	}
}

// Lists an object and its variant children, up to maximum objects, with the type of entity that each needs. Variant children
// are the objects that the model variant attaches to it, such as a turret. is_root is false for them. Only an object added
// to the list leads to a search of its children. Objects marked for deletion or already linked to entities are skipped.
// @retail 0xa7970
void __stdcall simulation_object_gather_entity_types(long object_index, bool is_root, long maximum, long *count, long *types, long *objects)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object_common_datum *object = header->object;
	if (!(header->flags & k_object_header_pending_deletion) && object->replication_entity_index == NONE)
	{
		long type = simulation_entity_type_from_definition(object->definition_index, is_root);
		if (type != NONE && *count < maximum)
		{
			types[*count] = type;
			objects[*count] = object_index;
			++*count;
			for (long child = object->first_child_index; child != NONE; child = object->next_sibling_index)
			{
				object = OBJECT_DATUM_AT(child);
				if ((bool)((object->object_flags >> (long)_object_variant_child_bit) & 1))
					simulation_object_gather_entity_types(child, false, maximum, count, types, objects);
			}
		}
	}
}

// Creates and announces the simulation entity for the globals of the current game engine.
// @retail 0xa77c0
void game_engine_globals_create_entity()
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	if (engine)
	{
		long type = engine->get_simulation_entity_type();
		if (type != NONE)
		{
			long identifier = simulation_entity_new(type, NONE);
			if (identifier != NONE)
			{
				c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
				c_simulation_entity_database *table = &world->distribution->entity_store;
				g_multiplayer_match_state->globals_entity_index = identifier;
				table->capture_from_game(identifier);
			}
		}
	}
}

// Creates the simulation entity for a group of breakable surfaces on the host and announces it.
// @retail 0xa8e90
void breakable_surface_group_create_entity(long group_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority &&
		mode != _simulation_distributed_client)
	{
		long identifier = simulation_entity_new(_simulation_entity_breakable_surface_group, group_index);
		if (identifier != NONE)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			world->distribution->entity_store.capture_from_game(identifier);
			if (group_index >= 0 && group_index < (long)NUMBEROF(g_breakable_surface_slot_tables.group_identifiers))
				g_breakable_surface_slot_tables.group_identifiers[group_index] = identifier;
		}
	}
}

// Returns true if it fills the new object's placement from the received data and clears the flags it uses.
// For a scenario placement it returns false and leaves both outputs unchanged.
// state_address points to an s_simulation_object_state. The flags are those of simulation_object_write_update.
// @retail 0xa5d90
bool simulation_object_fill_placement(void *placement, s_entity_info *info, long *flags, long state_address, c_object_type_definition const *definition)
{
	bool result = false;
	s_simulation_object_state const *state = (s_simulation_object_state const *)state_address;
	s_object_placement_data *creation = (s_object_placement_data *)placement;
	if (info->placement_index == NONE)
	{
		object_placement_set_defaults(placement, info->definition_index, NONE, 0);
		creation->flags |= k_placement_prevent_inactive_deletion_flag | k_placement_skip_adjustment_flag;
		creation->emblem_settings = info->emblem_settings;
		if (*flags & k_object_position_flag)
		{
			creation->position = state->position;
			*flags &= ~k_object_position_flag;
		}
		if (*flags & k_object_orientation_flag)
		{
			creation->forward = state->forward;
			creation->up = state->up;
			*flags &= ~k_object_orientation_flag;
		}
		if (*flags & k_object_scale_flag)
		{
			creation->scale = state->scale;
			*flags &= ~k_object_scale_flag;
		}
		if (*flags & k_object_linear_velocity_flag)
		{
			creation->linear_velocity = state->linear_velocity;
			*flags &= ~k_object_linear_velocity_flag;
		}
		if (*flags & k_object_angular_velocity_flag)
		{
			creation->angular_velocity = state->angular_velocity;
			*flags &= ~k_object_angular_velocity_flag;
		}
		result = true;
	}
	return result;
}

// Reads a number of the given width in bits and maps 0 to maximum evenly to lo to hi. Zero gives exactly lo. maximum and any
// higher code give exactly hi.
PRIVATE inline real read_object_scalar(s_bitstream *stream, long bits, long maximum, real lo, real hi)
{
	long value = bitstream_read_number(stream, bits);
	real result;
	if (!value)
		result = lo;
	else if (value >= maximum)
		result = hi;
	else
		result = ((maximum - value) * lo + value * hi) * (1.0f / maximum);
	return result;
}

// Tells whether a number is neither infinite nor NaN, which both have every exponent bit set.
PRIVATE inline bool object_scalar_is_finite(real value)
{
	return (*(long *)&value & k_real_math_exponent_mask) != k_real_math_exponent_mask;
}

// Reads an object update and returns true if the values pass their checks and the read fits in the stream.
// Each field follows its presence bit in simulation_object_write_update order. The reader adds the flags of
// present fields to read_flags. On failure earlier writes to the state and flags stand.
// The joint count comes from the stream once and is reloaded from the state for each of the two joint masks to match the
// original's code.
// @retail 0xa6d50
bool simulation_object_read_update(dword *read_flags, long state_address, s_bitstream *stream, c_object_type_definition const *definition)
{
	bool result = true;
	dword *flags = read_flags;
	s_simulation_object_state *state = (s_simulation_object_state *)state_address;

	if (bitstream_read_flag(stream))
	{
		state->dead = bitstream_read_flag(stream);
		*flags |= k_object_dead_flag;
	}
	if (bitstream_read_flag(stream))
	{
		simulation_read_position(stream, state->position.n, k_motion_position_bits);
		*flags |= k_object_position_flag;
		// The vector check tests the same three coordinates for infinities and NaNs.
		result = vector3f_is_finite((vector3f *)&state->position) != false;
	}

	// The axes must be orthonormal: each of length one and at right angles.
	if (bitstream_read_flag(stream))
	{
		bitstream_read_forward_and_up(stream, &state->forward, &state->up);
		*flags |= k_object_orientation_flag;
		if (result && (vectors_are_orthonormal(&state->forward, &state->up)))
			result = true;
		else
			result = false;
	}
	if (bitstream_read_flag(stream))
	{
		state->scale = read_object_scalar(stream, k_object_scale_bits, k_object_scale_maximum, 0.0f, k_object_scale_limit);
		*flags |= k_object_scale_flag;
		if (result && (object_scalar_is_finite(state->scale)))
			result = true;
		else
			result = false;
	}

	// Linear and angular speeds use different ranges.
	if (bitstream_read_flag(stream))
	{
		bitstream_read_direction_and_length(stream, &state->linear_velocity,
			k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
		*flags |= k_object_linear_velocity_flag;
		if (result && (vector3f_is_finite(&state->linear_velocity)))
			result = true;
		else
			result = false;
	}
	if (bitstream_read_flag(stream))
	{
		bitstream_read_direction_and_length(stream, &state->angular_velocity,
			k_motion_minimum_speed, k_motion_maximum_angular_speed, k_angular_speed_bits);
		*flags |= k_object_angular_velocity_flag;
		if (result && (vector3f_is_finite(&state->angular_velocity)))
			result = true;
		else
			result = false;
	}

	// Each vitality fraction travels with its recharge switch.
	if (bitstream_read_flag(stream))
	{
		state->body_vitality = read_object_scalar(stream, k_vitality_bits, k_vitality_maximum, k_body_vitality_minimum, 1.0f);
		state->can_recharge_body = bitstream_read_flag(stream);
		*flags |= k_object_body_vitality_flag;
		if (result && (object_scalar_is_finite(state->body_vitality)))
			result = true;
		else
			result = false;
	}
	if (bitstream_read_flag(stream))
	{
		state->shield_vitality = read_object_scalar(stream, k_vitality_bits, k_vitality_maximum, 0.0f, k_shield_vitality_limit);
		state->can_recharge_shield = bitstream_read_flag(stream);
		*flags |= k_object_shield_vitality_flag;
		if (result && (object_scalar_is_finite(state->shield_vitality)))
			result = true;
		else
			result = false;
	}

	// The stream carries every region slot even when the model uses fewer.
	if (bitstream_read_flag(stream))
	{
		state->region_count = (byte)bitstream_read_number(stream, k_region_count_bits);
		if (result && (state->region_count <= (long)NUMBEROF(state->region_states)))
			result = true;
		else
			result = false;
		for (long i = 0; i < (long)NUMBEROF(state->region_states); ++i)
		{
			state->region_states[i] = (byte)bitstream_read_number(stream, k_region_state_bits);
			if (result && (state->region_states[i] < k_region_state_limit))
				result = true;
			else
				result = false;
		}
		*flags |= k_object_regions_flag;
	}

	// Each joint contributes one bit to each constraint mask.
	if (stream_read_bit(stream))
	{
		state->joint_count = (byte)bitstream_read_number(stream, k_joint_count_bits);
		if (result && (state->joint_count <= k_joint_mask_bits))
			result = true;
		else
			result = false;
		if (state->joint_count > 0)
		{
			long broken_mask_bits = state->joint_count;
			state->broken_constraint_mask = (word)bitstream_read_number(stream, broken_mask_bits);
			long loosened_mask_bits = state->joint_count;
			state->loosened_constraint_mask = (word)bitstream_read_number(stream, loosened_mask_bits);
		}
		*flags |= k_object_constraints_flag;
	}
	if (result && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Creates the entities of an object and its variant children, up to four together, and announces them to the clients. Only
// the distributed host gets past the tests of the mode.
// @retail 0xa7870
void __stdcall simulation_object_create_entities(long object_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		switch (mode)
		{
		case _simulation_synchronous_client:
		case _simulation_distributed_client:
			break;
		default:
			{
				long count = 0;
				long objects[k_entity_chain_limit], types[k_entity_chain_limit], identifiers[k_entity_chain_limit];
				simulation_object_gather_entity_types(object_index, true, (long)NUMBEROF(objects), &count, types, objects);
				if (count == 1)
				{
					long identifier = simulation_entity_new(types[0], objects[0]);
					if (identifier != NONE)
					{
						c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
						c_simulation_entity_database *table = &world->distribution->entity_store;
						object_attach_simulation_entity(objects[0], identifier);
						table->capture_from_game(identifier);
					}
				}
				else if (count > 1 && simulation_entities_new(identifiers, count, types, objects))
				{
					c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
					c_simulation_entity_database *table = &world->distribution->entity_store;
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

// Writes a number as a code of the given width: its distance from minimum times multiplier, rounded.
PRIVATE inline void write_object_scalar(s_bitstream *stream, real value, real minimum, real multiplier, long bits)
{
	bitstream_write_number(stream, real_to_long((value - minimum) * multiplier), bits);
}

// Writes an object update and returns true if all presence bits fit with reserved_bits left free.
// Even on success it skips requested fields that do not fit. It adds only the flags of fields it writes
// to written_flags.
// @retail 0xa69a0
bool simulation_object_write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_address, long stream_address, bool keep_inside_world, long reserved_bits)
{
	bool result = false;
	// Taking the address keeps the requested mask on the stack.
	long const *requested_reference = &requested_flags;
	s_bitstream *stream = (s_bitstream *)stream_address;
	s_simulation_object_state const *state = (s_simulation_object_state const *)state_address;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, k_object_dead_field, k_object_update_field_count, *requested_reference, reserved_bits);
	// Each field can be rolled back independently if it would use the reserved bits.
	if (writer.space)
	{
		if (flags_writer_begin(&writer, k_object_dead_field, "dead-exists"))
			bitstream_write_flag(stream, state->dead);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_position_field, "position-exists"))
		{
			bool try_keep_inside_world = (byte)is_creation != 0 || keep_inside_world;
			simulation_write_position(stream, state->position.n, k_motion_position_bits, try_keep_inside_world);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_orientation_field, "forward-and-up-exists"))
			bitstream_write_forward_and_up(stream, &state->forward, &state->up);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_scale_field, "scale-exists"))
			write_object_scalar(stream, state->scale, 0.0f, k_object_scale_factor, k_object_scale_bits);
		flags_writer_end(&writer);

		// Send the directions separately from the speed magnitudes.
		if (flags_writer_begin(&writer, k_object_linear_velocity_field, "translational-velocity-exists"))
			bitstream_write_direction_and_length(stream, &state->linear_velocity,
				k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_angular_velocity_field, "angular-velocity-exists"))
			bitstream_write_direction_and_length(stream, &state->angular_velocity,
				k_motion_minimum_speed, k_motion_maximum_angular_speed, k_angular_speed_bits);
		flags_writer_end(&writer);

		// Body and shield share a bit count but use different scales.
		if (flags_writer_begin(&writer, k_object_body_vitality_field, "body-vitality-exists"))
		{
			write_object_scalar(stream, state->body_vitality, k_body_vitality_minimum, k_body_vitality_factor, k_vitality_bits);
			bitstream_write_flag(stream, state->can_recharge_body);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_shield_vitality_field, "shield-vitality-exists"))
		{
			write_object_scalar(stream, state->shield_vitality, 0.0f, k_shield_vitality_factor, k_vitality_bits);
			bitstream_write_flag(stream, state->can_recharge_shield);
		}
		flags_writer_end(&writer);

		// Regions occupy a fixed array. The joint count sets the length of both masks.
		if (flags_writer_begin(&writer, k_object_regions_field, "region-state-exists"))
		{
			stream_write_checked(stream, state->region_count, k_region_count_bits);
			for (long i = 0; i < (long)NUMBEROF(state->region_states); ++i)
				stream_write_checked(stream, state->region_states[i], k_region_state_bits);
		}
		flags_writer_end(&writer);
		if (flags_writer_begin(&writer, k_object_constraints_field, "constraint-state-exists"))
		{
			stream_write_checked(stream, state->joint_count, k_joint_count_bits);
			if (state->joint_count > 0)
			{
				bitstream_write_number_checked(stream, state->broken_constraint_mask, state->joint_count);
				bitstream_write_number_checked(stream, state->loosened_constraint_mask, state->joint_count);
			}
		}
		flags_writer_end(&writer);
		*written_flags |= writer.written;
		result = true;
	}
	return result;
}

// Builds a rotation matrix from the two axes. The third, left, is the cross product of up and forward.
PRIVATE inline void object_orientation_matrix(vector3f const *forward, vector3f const *up, matrix3x3 *matrix)
{
	vector3f *left = &matrix->left;
	matrix->forward = *forward;
	left->i = up->j * forward->k - forward->j * up->k;
	left->j = forward->i * up->k - forward->k * up->i;
	left->k = up->i * forward->j - forward->i * up->j;
	matrix->up = *up;
}

// Turns the displayed axes toward the object's current axes by blending two rotations.
// The blend gives the current quaternion a weight of 35 percent and the saved one 65 percent.
// It reverses the sign of the current quaternion if their dot product is negative, then normalizes the sum.
// The test compares each rotation's angle from the world axes. Smoothing ends unless the current angle
// exceeds the saved angle by more than 0.0001 radians.
// @retail 0xa9b40
void simulation_object_blend_orientation(long object_index, s_object_smoothing_state *state)
{
	byte *object = (byte *)OBJECT_DATUM_AT(object_index);
	real saved_angle = 0.0f;
	real current_angle = 0.0f;
	matrix3x3 saved_matrix, current_matrix;
	quaternionf saved_rotation, current_rotation, blended;
	vector3f saved_axis, current_axis;
	object_orientation_matrix(&state->forward, &state->up, &saved_matrix);
	// Byte addressing preserves the order of the axis loads.
	vector3f const *current_up = (vector3f const *)(object + (long)offsetof(s_object_common_datum, up));
	object_orientation_matrix((vector3f const *)(object + (long)offsetof(s_object_common_datum, forward)),
		current_up, &current_matrix);
	vector3f const *current_forward = (vector3f const *)(object + (long)offsetof(s_object_common_datum, forward));
	quaternion_from_matrix3x3(&saved_matrix, &saved_rotation);
	quaternion_from_matrix3x3(&current_matrix, &current_rotation);
	quaternion_get_angle_and_axis(&saved_rotation, &saved_angle, &saved_axis);
	quaternion_get_angle_and_axis(&current_rotation, &current_angle, &current_axis);
	if (current_angle - saved_angle > k_orientation_snap_angle)
	{
		real weight = k_current_rotation_weight;
		real dot = saved_rotation.i * current_rotation.i + saved_rotation.j * current_rotation.j +
			saved_rotation.k * current_rotation.k + saved_rotation.w * current_rotation.w;
		if (dot < 0.0f)
			weight = -k_current_rotation_weight;
		blended.i = current_rotation.i * weight + saved_rotation.i * k_saved_rotation_weight;
		blended.j = current_rotation.j * weight + saved_rotation.j * k_saved_rotation_weight;
		blended.k = current_rotation.k * weight + saved_rotation.k * k_saved_rotation_weight;
		blended.w = current_rotation.w * weight + saved_rotation.w * k_saved_rotation_weight;
		quaternion_unit_or_identity(&blended);
		matrix3x3_from_quaternion(&current_matrix, &blended);
		state->forward = current_matrix.forward;
		state->up = current_matrix.up;
	}
	else
	{
		state->forward = *current_forward;
		state->up = *current_up;
		state->flags &= ~k_smooth_orientation;
	}
}

// Blends the displayed position and axes toward the object's current ones.
// In distributed games, awake objects with smoothing enabled do this before physics unless they were attached this
// tick. Smoothing stops when both blends finish, the saved state is unavailable or the object has a parent.
// @retail 0xa9570
void simulation_object_update_smoothing(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->smoothing_flags & k_object_smoothing_active)
	{
		if (object->parent_index != NONE)
			simulation_object_clear_smoothing(object_index);
		else
		{
			bool changed = false;
			s_object_smoothing_state state;
			object_smoothing_state_clear(&state);
			simulation_object_get_smoothing((long *)&state, object_index);
			if (state.flags & k_smooth_position)
			{
				simulation_object_blend_position(object_index, &state);
				changed = true;
			}
			if (state.flags & k_smooth_orientation)
			{
				simulation_object_blend_orientation(object_index, &state);
				changed = true;
			}
			if (changed)
			{
				simulation_object_set_smoothing(object_index, (long *)&state);
				if (state.flags)
					return;
			}
			object->smoothing_flags &= ~(long)k_object_smoothing_active;
		}
	}
}

// Returns true if it assigns the actor slot named by the host, even if the unit stays inactive.
// The unit must have no player and the slot must be free. After assignment it asks to activate the unit.
// @retail 0xa9500
bool simulation_unit_assign_actor_slot(long unit_index, long actor_slot_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_unit_record *object = (s_unit_record *)headers[unit_index & k_object_pool_index_mask].object;
	bool result = false;
	if (object->controlling_player == NONE)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		if (world->actors[actor_slot_index].actor_slot_index == NONE)
		{
			long assigned_slot = simulation_world_add_actor(actor_slot_index, world, unit_index);
			object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
			object->actor_slot_index = assigned_slot;
			unit_set_active(unit_index, true);
			result = true;
		}
	}
	return result;
}

// Gives a new actor's unit the first free simulation actor slot on the host. Even if all slots are
// taken, the host asks to activate the unit and tries to create its entities. A unit with a depleted body stays inactive.
// @retail 0xa7b30
void simulation_unit_begin_actor(long unit_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		switch (mode)
		{
		case _simulation_synchronous_client:
		case _simulation_distributed_client:
			break;
		default:
		{
			s_unit_record *object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
			object->actor_slot_index = simulation_world_add_actor(NONE, (c_simulation_world_state *)g_simulation_shared_game, unit_index);
			unit_set_active(unit_index, true);
			simulation_object_create_entities(unit_index);
			object = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
			if (object->replication_entity_index != NONE)
				simulation_entity_mark_changed(object->replication_entity_index, k_unit_control_flag);
			break;
		}
		}
	}
}

// Requests deletion of an object but keeps its entity, for when a client creates the object anew as the host describes it. In
// a replicated world the entity is marked as having no object. Does nothing for an object without an entity.
// @retail 0xa7ab0
void simulation_object_delete_keep_entity(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long identifier = object->replication_entity_index;
	if (identifier != NONE)
	{
		object_dispatch_detach_simulation_entity(object_index);
		object->replication_entity_index = NONE;
		object->smoothing_flags = 0;
		long role = ((c_simulation_world_state *)g_simulation_shared_game)->role;
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		if (role == _world_distributed_authority || role == _world_distributed_client)
		{
			s_simulation_entity *entity = &world->distribution->entity_store.entries[identifier & k_entity_index_mask];
			entity->has_game_entity = false;
			entity->object_index = NONE;
		}
		object_request_deletion(object_index);
	}
}

/* Gives the definition at an index of the scenario's list of definitions that messages can name, or NONE. */
PRIVATE inline long creation_definition_lookup(s_scenario_definition_list *scenario, long index)
{
	long result = NONE;
	if (scenario)
	{
		long count = scenario->definition_count;
		if (count > 0 && (index < 0 ? 0 : index > count - 1 ? count - 1 : index) == index)
			result = scenario->definition_indices[index];
	}
	return result;
}

// Reads the common creation fields and returns true if the read fits, the definition is known and any map item
// is in the scenario list. Zero on the wire becomes 0xff for no map item. The placement index is unchecked.
// @retail 0xa6810
bool simulation_object_read_creation(s_entity_info *info, s_bitstream *stream, c_object_type_definition const *definition)
{
	long definition_index = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	s_loaded_scenario *scenario = g_scenario;
	if (index != NONE)
		definition_index = creation_definition_lookup((s_scenario_definition_list *)scenario, index);
	info->definition_index = definition_index;
	if (bitstream_read_flag(stream))
		info->placement_index = bitstream_read_number(stream, k_scenario_placement_bits);
	else
		info->placement_index = NONE;
	info->map_item_index = (byte)(bitstream_read_number(stream, k_map_item_bits) - 1);
	if (bitstream_read_flag(stream))
	{
		info->emblem_foreground = (byte)bitstream_read_number(stream, k_emblem_index_bits);
		info->emblem_background = (byte)bitstream_read_number(stream, k_emblem_index_bits);
		info->emblem_flags = (byte)bitstream_read_number(stream, k_emblem_flag_bits);
	}
	else
	{
		info->emblem_foreground = 0;
		info->emblem_background = 0;
		info->emblem_flags = 0;
	}
	bool valid = stream->bit_position <= stream->size_in_bytes * k_stream_bits_per_byte && info->definition_index != NONE;
	if (info->map_item_index != k_no_map_item)
		valid = valid && (char)info->map_item_index >= 0 && (char)info->map_item_index < scenario->netgame_equipment_count;
	return valid;
}

// Returns true if it puts the player in control of the unit and runs the player's spawn routine.
// It frees the unit's actor slot before handing over control. It returns false if the player has left
// the game or already has a unit.
// @retail 0xa9440
bool simulation_unit_set_player(long unit_index, long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	bool result = false;
	if (!(player->flags & k_player_has_left_flag) && player->unit_index == NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (unit->actor_slot_index != NONE)
			simulation_unit_release_actor_slot(unit_index);
		player_set_unit(player_index, unit_index);
		player_spawn_unit(player_index);
		result = true;
	}
	return result;
}
