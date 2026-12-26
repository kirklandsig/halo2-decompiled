// @flags /O2 /arch:SSE /Gr
/* How objects are created, updated and removed over the network: the methods of the common base of the
   entity types and those of turrets, generic objects, items, projectiles, weapons and devices. Most of the
   projectile impact codecs are here too. The numbered entity methods are explained in
   unit_player_and_surface_entities.h and the event methods in event_definitions.h. */

#include "simulation_types.h"
#include "simulation_event_shots.h"
#include "tag_groups.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "projectile_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include <string.h>

#include "simulation_object_entities.h"
#include "object_dispatch_sse.h"
#include "bitstream_reading_and_writing.h"
#include "simulation_entity_object.h"
#include "simulation_relevance.h"
#include "string_format_and_virtual_memory.h"
#include "simulation_entity_identifier.h"
#include "object_deletion.h"
#include "object_creation.h"
#include "object_attachment.h"
#include "x87_round.h"
#include "simulation_position_encoding.h"
#include "simulation_player_control_encoding.h"
#include "devices.h"
#include "device_position_snap.h"
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "weapons.h"
#include "game_engine_shared_rules.h"
#include "bit_vector.h"
#include "item_and_device_entities.h"
#include "bitstream_vectors.h"
#include "flags_writer.h"
#include "simulation_event_dispatch_and_controls.h"
#include "player_datum.h"
#include "object_placement_data.h"
#include "weapon_definition.h"
#include "object_base_type.h"

enum
{
	k_turret_creation_bits = 0x74,
	k_object_pending_deletion_flag = 0x10,
	k_placed_during_game = 2,
	k_firing_player_count = 16,
	k_device_fraction_bits = 14,
	k_device_fraction_maximum = 16383,
	k_weapon_multiplayer_state_bits = 4,
	k_objective_slot_bits = 5,
	k_weapon_multiplayer_shift = 8,
	k_weapon_status_bit_9 = 0x200,
	k_weapon_status_bit_10 = 0x400,
	k_weapon_status_bit_11 = 0x800,
	k_multiplayer_bit_0 = 1,
	k_multiplayer_bit_1 = 2,
	k_multiplayer_bit_2 = 4,
	k_multiplayer_bit_3 = 8
};

#define k_device_fraction_scale 16383.0f
#define k_device_fraction_step 6.103888154029846e-05f

// The device's position follows the value of its group. A received position also stops its motion.
struct s_replicated_device
{
	byte unknown000[0x13c];
	long position_group_index;
	real position;
	real position_velocity;
};
CHECK_OFFSET(s_replicated_device, position_group_index, 0x13c);
CHECK_OFFSET(s_replicated_device, position, 0x140);
CHECK_OFFSET(s_replicated_device, position_velocity, 0x144);

// The update carries the rounds of the first magazine only.
struct s_replicated_weapon
{
	long definition_index;
	byte unknown004[0x16c - 4];
	union
	{
		word status_flags;
		struct
		{
			word : 6;
			word is_registered_objective : 1;
			word : 1;
			word multiplayer_bit_0 : 1;
			word multiplayer_bit_1 : 1;
			word multiplayer_bit_2 : 1;
			word multiplayer_bit_3 : 1;
			word : 4;
		};
	};
	byte unknown16e[0x17e - 0x16e];
	short objective_slot;
	real heat;
	union
	{
		real battery_used_fraction;
		long battery_used_fraction_bits;
	};
	byte unknown188[0x22a - 0x188];
	short reserve_round_count;
	short loaded_round_count;
};
CHECK_OFFSET(s_replicated_weapon, status_flags, 0x16c);
CHECK_OFFSET(s_replicated_weapon, objective_slot, 0x17e);
CHECK_OFFSET(s_replicated_weapon, battery_used_fraction, 0x184);
CHECK_OFFSET(s_replicated_weapon, reserve_round_count, 0x22a);
CHECK_OFFSET(s_replicated_weapon, loaded_round_count, 0x22c);

// Byte addressing preserves the compiler's reloads in the two parts of a weapon update.
#define WEAPON_TAG_BYTES(index) (*(byte **)((byte *)g_tag_instances + \
	((index) & 0xffff) * (int)sizeof(s_tag_instance) + offsetof(s_tag_instance, bytes)))

// The firing player's unit and team are read twice, for the placement and its owner, to match the original's code.
#define FIRING_PLAYER_FIELD(record, type, field) (*(type *)((record) + offsetof(s_player_datum, field)))
#define PLACEMENT_FIELD(placement, type, field) (*(type *)((placement) + offsetof(s_object_placement_data, field)))

c_turret_entity_definition g_simulation_entity_turret;

#define OBJECT_HEADER(index) (&((s_simulation_object_header *)g_object_headers->data)[(index) & 0xFFFF])
#define OBJECT(index) (OBJECT_HEADER(index)->object)

__declspec(noinline) void object_detach_simulation_entity(long object_index);

// The turret type and name identify this definition in the simulation registry.
// @retail 0x9f9d0
long c_turret_entity_definition::get_entity_type()
{
	return _simulation_entity_turret;
}

// The diagnostic name paired with the turret entity type.
// @retail 0xa3980
const char *c_turret_entity_definition::get_name()
{
	return "turret";
}

// Size of the common state kept between updates.
// @retail 0xa06a0
long c_object_type_definition::get_state_size()
{
	return sizeof(s_entity_data);
}

// Creation data ends with the model variant or the parent entity identifier.
// @retail 0x9fce0
long c_object_type_definition::get_creation_data_size()
{
	return sizeof(s_entity_state);
}

// Each common field has one presence bit in an update.
// @retail 0xa0250
long c_object_type_definition::get_update_field_count()
{
	return k_object_update_field_count;
}

// A creation can include the death flag, transform and velocities.
// @retail 0x9a9f0
long c_object_type_definition::get_creation_update_mask()
{
	return k_object_creation_update_mask;
}

// A joining machine must receive this entity before synchronization can finish if object_required_for_join says so.
// @retail 0xa59d0
bool c_object_type_definition::required_for_join(s_simulation_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		result = object_required_for_join(entity->object_index);
	}
	return result;
}

// An object index alone is insufficient until creation succeeds.
// @retail 0xa5bb0
bool c_object_type_definition::has_live_object(s_simulation_entity *entity)
{
	if (entity->object_index != NONE && entity->has_game_entity)
	{
		return true;
	}
	return false;
}

// Ordinary objects have no dependency on another entity reaching the peer first.
// @retail 0xa5750
bool c_object_type_definition::can_create_for_view(long entity, long observers)
{
	return true;
}

// Budget for the common creation data and the optional mount identifier.
// @retail 0xa3b10
void c_turret_entity_definition::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_turret_creation_bits;
}

// Writes the relevance of the creation as text. It is -1 for a type whose weight is fixed in
// g_network_configuration.creation_weights. The other types do the same.
// @retail 0xa3b20
void c_turret_entity_definition::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
	{
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	}
	string_format_bounded(buffer, size, "turret creation: relevance=%5.3f", relevance);
}

// Estimate the cheapest pending update for this object.
// @retail 0xa0ab0
void c_object_type_definition::estimate_update_bits(long entity, long pending_update, long bits)
{
	((s_object_update_flags const *)pending_update)->object_minimum_update_bits((long *)bits, this);
}

// A bit after the common creation data tells whether the mount's entity identifier follows.
// @retail 0xa3b90
void c_turret_entity_definition::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	if (stream->size_in_bytes * k_stream_bits_per_byte - stream->bit_position >= 1 && info->identifier != NONE)
	{
		stream->data[stream->bit_position / k_stream_bits_per_byte] |=
			(byte)(1 << (stream->bit_position % k_stream_bits_per_byte));
	}
	stream->bit_position++;
	if (info->identifier != NONE)
	{
		simulation_write_entity_identifier(info->identifier, stream);
	}
}

// Rebuilds the mount's identifier from a 10-bit index and a 4-bit salt. NONE means no mount was sent.
// @retail 0xa3c00
bool c_turret_entity_definition::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = simulation_object_read_creation(info, stream, this);
	if (bitstream_read_flag(stream))
	{
		long index = bitstream_read_number(stream, k_entity_index_bits);
		info->identifier = ((byte)bitstream_read_number(stream, k_entity_salt_bits) << k_entity_salt_shift) | index;
	}
	else
	{
		info->identifier = NONE;
	}
	if (stream->bit_position <= stream->size_in_bytes * k_stream_bits_per_byte && valid)
	{
		return true;
	}
	return false;
}

// Returns false if the ten presence bits and the reserved bits do not fit. Individual fields may be
// omitted for lack of space even on success.
// @retail 0xa3cd0
bool c_object_type_definition::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	bool result = false;
	if (simulation_object_write_update(is_creation, requested_flags & k_object_update_mask, written_flags,
		state, output_stream, should_keep_position_inside_world(), reserved_bits))
	{
		result = true;
	}
	return result;
}

// Decodes the common fields and rejects a read past the end of the packet.
// Even a failed read can change the state and flags.
// @retail 0xa0960
bool c_object_type_definition::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	if (simulation_object_read_update(read_flags, state, stream, this) &&
		stream->bit_position <= stream->size_in_bytes * k_stream_bits_per_byte)
	{
		return true;
	}
	return false;
}

// Compare motion, scale and vitality at transmission precision. This clears those fields and the
// smoothing block in both states, even on failure.
// @retail 0xa3d10
bool c_object_type_definition::compare_states(long first_state, long second_state, long unused)
{
	return simulation_object_states_match(first_state, second_state, this);
}

// This slot imposes no additional condition on an object.
// @retail 0xa4870
bool c_object_type_definition::always_succeeds(long unused_first, long unused_second, long unused_third)
{
	return true;
}

// Let the object type fill the creation data from the live object.
// @retail 0xa59f0
void c_object_type_definition::capture_creation_data(s_simulation_entity *entity, long data_size, s_entity_state *state)
{
	fill_creation_data(entity->object_index, data_size, state);
}

// Start with a cleared state and apply the creation data.
// @retail 0xa07b0
bool c_object_type_definition::initialize_state(long data_size, long info, long state_size, s_entity_data *state)
{
	bool result = false;
	memset(state, 0, sizeof(s_entity_data));
	if (simulation_object_build_initial_state((s_entity_info const *)info, (s_simulation_object_state *)state, this))
	{
		result = true;
	}
	return result;
}

// Update the saved state and replace the requested flags with the fields selected for transmission.
// Vehicles use only the ten common object flags. Weapons can report unchanged ammunition and battery use.
// @retail 0xa5a00
bool c_object_type_definition::collect_state_changes(s_simulation_entity *entity, long *flags, long state_size, long state)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		long requested = *flags;
		if (OBJECT(entity->object_index)->type == _object_kind_vehicle)
		{
			requested &= k_object_update_mask;
		}
		*flags = collect_object_changes(entity->object_index, requested, state_size, state);
		result = true;
	}
	return result;
}

// Gives the object the entity's new identifier. All identifiers get their next salt at the same time (see
// c_simulation_entity_database::advance_identifiers), so that of the entity it is mounted on is moved to its next salt too.
// @retail 0xa3c70
void c_turret_entity_definition::on_identifier_changed(s_simulation_entity *entity)
{
	s_entity_info *info = entity->object_creation_data;
	if (entity->object_index != NONE)
	{
		OBJECT(entity->object_index)->network_entity_index = entity->identifier;
	}
	if (info->identifier != NONE)
	{
		long identifier = info->identifier;
		byte salt = (byte)(((long)((dword)identifier >> k_entity_salt_shift) + 1) % k_entity_salt_count);
		info->identifier = (salt << k_entity_salt_shift) | (identifier & k_entity_index_mask);
	}
}

// Creates or finds the object of an entity and links the two. place_object clears the flags of the parts of the
// state that it has used, and the rest is applied as an update.
// @retail 0xa5a60
bool c_object_type_definition::create_in_game(s_simulation_entity *entity, long data_size, s_entity_info *info, long flags, long state_size, long state)
{
	long remaining_flags = flags;
	bool result = false;
	entity->object_index = place_object(data_size, info, &remaining_flags, state_size, state);
	if (entity->object_index != NONE)
	{
		// Reload the header after creation. A pending deletion prevents attachment.
		if (!(((s_simulation_object_header *)((s_record_pool volatile *)g_object_headers)->data)
			[entity->object_index & 0xFFFF].flags & k_object_pending_deletion_flag))
		{
			object_attach_simulation_entity(entity->object_index, entity->identifier);
			result = true;
			if (remaining_flags)
			{
				apply_fields_to_object(entity->object_index, remaining_flags, state_size, state);
			}
		}
		else
		{
			entity->object_index = NONE;
		}
	}
	return result;
}

// Apply an update only while the entity still has a local object.
// @retail 0xa5b10
bool c_object_type_definition::apply_update(s_simulation_entity *entity, long flags, long state_size, long state)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		apply_fields_to_object(entity->object_index, flags, state_size, state);
		result = true;
	}
	return result;
}

// Requests deletion of the object of an entity, unless keeps_object says that it stays.
// @retail 0xa5b40
bool c_object_type_definition::remove_from_game(s_simulation_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		if (!keeps_object(entity->object_index))
		{
			object_detach_simulation_entity(entity->object_index);
			object_request_deletion(entity->object_index);
		}
		entity->object_index = NONE;
		result = true;
	}
	return result;
}

// When this machine takes ownership, reject an entity with no object. Otherwise let accept_object prepare
// the existing object for the new host.
// @retail 0xa5b80
bool c_object_type_definition::is_valid(s_simulation_entity *entity)
{
	long index = entity->object_index;
	bool result = false;
	if (index != NONE)
	{
		// The volatile read reloads the object index for accept_object to match the original's code.
		result = accept_object(*(long volatile *)&entity->object_index);
	}
	return result;
}

// The turret is described by the entity of the object it is mounted on, if this machine owns that entity.
// @retail 0xa3990
void c_turret_entity_definition::fill_creation_data(long object_index, long data_size, s_entity_state *state)
{
	s_object_view *object = OBJECT(object_index);
	memset(state, 0, sizeof(*state));
	s_object_view *current = OBJECT(object_index);
	state->definition_index = current->definition_index;
	state->placement_index = current->scenario_placement_index;
	state->map_item_index = current->map_item_index;
	state->emblem_settings = current->emblem_settings;
	state->identifier = simulation_object_get_owned_entity(object->parent_index);
}

// Collect only the fields that belong to the common object state.
// @retail 0xa3a00
long c_object_type_definition::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	return simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
}

// A join can finish without a dead object created during play. All other objects of the base type are required.
// @retail 0xa09b0
bool c_object_type_definition::object_required_for_join(long object_index)
{
	s_object_view *object = OBJECT(object_index);
	bool result = false;
	if (object->placement_source != k_placed_during_game || !TEST_FIELD_BIT(object->body_depleted))
	{
		result = true;
	}
	return result;
}

// Finds the turret among the children of the object it is mounted on: the first one with the right
// definition and without an entity.
// @retail 0xa3a20
long c_turret_entity_definition::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	long result = NONE;
	long mount_index = simulation_entity_get_object(info->identifier);
	if (mount_index != NONE)
	{
		long child = OBJECT(mount_index)->first_child;
		if (child != NONE)
		{
			long definition_index = info->definition_index;
			do
			{
				s_object_view *object = OBJECT(child);
				if (object->definition_index == definition_index && object->network_entity_index == NONE && result == NONE)
				{
					result = child;
				}
				child = object->next_sibling;
			}
			while (child != NONE);
		}
	}
	return result;
}

// A turret that is mounted on something only loses its entity. Its object is kept.
// @retail 0xa3a90
bool c_turret_entity_definition::keeps_object(long object_index)
{
	bool result = false;
	s_object_view *object = OBJECT(object_index);
	long parent_index = object->parent_index;
	if (parent_index != NONE)
	{
		object_dispatch_detach_simulation_entity(object_index);
		object->network_entity_index = NONE;
		object->smoothing_flags = 0;
		result = true;
	}
	return result;
}

// Applies the common parts of an update.
// @retail 0xa3ae0
void c_object_type_definition::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	long common_flags = flags & k_object_update_mask;
	if (common_flags)
	{
		simulation_object_state_take_over(this, common_flags, object_index, state);
	}
}

// After creation the base type skips the search for a nearby interior point when rounding
// a position moves it outside the world.
// @retail 0x9bed0
bool c_object_type_definition::should_keep_position_inside_world()
{
	return false;
}

// Read the smoothed motion from the state.
// @retail 0xa0410
bool c_object_type_definition::get_smoothing(long state_size, s_entity_data *source, long *block)
{
	memcpy(block, source->smoothing, sizeof(source->smoothing));
	return true;
}

// Remember the smoothed motion for the next update.
// @retail 0x9dcd0
void c_object_type_definition::set_smoothing(long state_size, s_entity_data *state, long *block)
{
	memcpy(state->smoothing, block, sizeof(state->smoothing));
}

/* Objects without a type of their own: crates, and scenery whose model has damage regions or joints. The
   creation data and the state are those of the base. */
class c_generic_type : public c_object_type_definition
{
public:
	virtual const char *get_name();
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
	virtual bool object_required_for_join(long object_index);
	virtual long get_entity_type()
	{
		return _simulation_entity_generic;
	}
	virtual void empty_method(long, long, long, long)
	{
	}
};
c_generic_type g_simulation_entity_generic;

// The simulation uses one name for crates and replicated scenery.
// @retail 0xa0690
const char *c_generic_type::get_name()
{
	return "generic";
}

// A join requires generic objects placed before play. The exception for live vehicles created
// during play does not apply to the crates and scenery selected by simulation_entity_type_from_definition.
// @retail 0xa06b0
bool c_generic_type::object_required_for_join(long object_index)
{
	s_object_view *object = OBJECT(object_index);
	bool result = false;
	if (object->placement_source != k_placed_during_game ||
		(((1 << object->type) & k_object_vehicle_flag) && !TEST_FIELD_BIT(object->body_depleted)))
		result = true;
	return result;
}

// Describe the relevance of an item creation to the receiving machine.
// @retail 0xa0440
void c_item_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "item creation: relevance=%5.3f", relevance);
}

// Describe the relevance of a generic creation to the receiving machine.
// @retail 0xa0890
void c_generic_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "generic creation: relevance=%5.3f", relevance);
}

// Describe the relevance of a projectile creation to the receiving machine.
// @retail 0xa0ee0
void c_projectile_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "projectile creation: relevance=%5.3f", relevance);
}

// Describe the relevance of a weapon creation to the receiving machine.
// @retail 0xa2310
void c_weapon_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "weapon creation: relevance=%5.3f", relevance);
}

// Describe the relevance of a device creation to the receiving machine.
// @retail 0xa40a0
void c_device_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "device creation: relevance=%5.3f", relevance);
}

// Items report a change in rest state independently of changes to their motion.
// @retail 0xa02e0
long c_item_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	s_object_common_datum *object = (s_object_common_datum *)OBJECT(object_index);
	long result = simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
	if (requested_flags & k_item_rest_flag)
	{
		bool at_rest = (object->motion_state_flags & k_motion_at_rest) != 0;
		if (at_rest != update->at_rest)
		{
			update->at_rest = at_rest;
			result |= k_item_rest_flag;
		}
	}
	return result;
}

// Collects changes to the requested projectile fields. Like an item, a projectile reports
// changes in its rest state separately from changes in motion.
// @retail 0xa0be0
long c_projectile_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	long result = simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
	if (requested_flags & k_item_rest_flag)
	{
		s_object_common_datum *object = (s_object_common_datum *)OBJECT(object_index);
		bool at_rest = (object->motion_state_flags & k_motion_at_rest) != 0;
		if (at_rest != update->at_rest)
		{
			update->at_rest = at_rest;
			result |= k_item_rest_flag;
		}
	}
	return result;
}

class c_replication_entity_channel;
__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle);

// A projectile with a target entity waits until the other machine knows that entity.
// @retail 0xa0e50
bool c_projectile_type::can_create_for_view(long entity, long observers)
{
	bool result = true;
	s_projectile_creation_data const *state = (s_projectile_creation_data const *)((s_simulation_entity *)entity)->creation_data;
	if (state->projectile.target_entity_index != NONE)
	{
		if (!replication_entity_is_known_to_peer(OBSERVERS_ENTITY_CHANNEL(observers), state->projectile.target_entity_index))
			result = false;
	}
	return result;
}

// Collects changes to the requested device fields. Reports the device's position and its position
// group's value separately because the device may still be moving toward the group target.
// @retail 0xa3df0
long c_device_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_device_state *update = (s_simulation_device_state *)state;
	s_replicated_device *object = (s_replicated_device *)OBJECT(object_index);
	long result = simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
	if ((requested_flags & k_device_position_flag) && update->position_value != object->position)
	{
		update->position_value = object->position;
		result |= k_device_position_flag;
	}
	if (requested_flags & k_device_group_flag)
	{
		long group_index = object->position_group_index;
		if (group_index != NONE)
		{
			// Byte addressing preserves both reads of the group value to match the original's code.
			byte *group = g_device_groups.groups->data + (group_index & 0xffff) * (int)sizeof(s_device_group);
			if (update->group_position != *(real *)(group + offsetof(s_device_group, value)))
			{
				update->group_position = *(real *)(group + offsetof(s_device_group, value));
				result |= k_device_group_flag;
			}
		}
	}
	return result;
}

// Writes a scale of 0 to 1 in 7 bits.
PRIVATE inline void write_seven_bit_fraction(s_bitstream *stream, real fraction)
{
	bitstream_write_number(stream, real_to_long(fraction * k_seven_bit_fraction_scale), k_seven_bit_fraction_bits);
}

// Both of the highest codes represent full scale.
PRIVATE inline real read_impact_scale(s_bitstream *stream)
{
	long value = bitstream_read_number(stream, k_seven_bit_fraction_bits);
	real result;
	if (value == 0)
		result = 0.0f;
	else if (value >= k_seven_bit_fraction_maximum)
		result = 1.0f;
	else
		result = ((k_seven_bit_fraction_maximum - value) * 0.0f + value * 1.0f) * (1.0f / k_seven_bit_fraction_scale);
	return result;
}

// Reads the nine bits written by scenario_definition_index_encode. Zero or a position
// outside the scenario's list gives NONE.
PRIVATE __forceinline long read_impact_definition(s_bitstream *stream)
{
	long result = NONE;
	long index = bitstream_read_number(stream, k_scenario_definition_index_bits) - 1;
	if (index != NONE)
	{
		s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
		result = NONE;
		if (scenario && scenario->definition_count > 0)
			if ((index < 0 ? 0 : (index > scenario->definition_count - 1 ? scenario->definition_count - 1 : index)) == index)
				result = scenario->definition_indices[index];
	}
	return result;
}

// Write the projectile impact in world space.
// @retail 0xa18c0
void c_projectile_impact_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	scenario_definition_index_encode(event->definition_index, stream);
	write_seven_bit_fraction(stream, event->first_scale);
	write_seven_bit_fraction(stream, event->second_scale);
	bitstream_write_direction(stream, &event->direction);
	simulation_write_position(stream, (real const *)&event->position, k_impact_position_bits, true);
	bitstream_write_direction(stream, &event->normal);
	bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
}

// Append the struck node and attached effect flag to the world impact.
// @retail 0xa1ba0
void c_projectile_object_impact_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	scenario_definition_index_encode(event->definition_index, stream);
	write_seven_bit_fraction(stream, event->first_scale);
	write_seven_bit_fraction(stream, event->second_scale);
	bitstream_write_direction(stream, &event->direction);
	simulation_write_position(stream, (real const *)&event->position, k_impact_position_bits, true);
	bitstream_write_direction(stream, &event->normal);
	bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
	stream_write_checked(stream, event->node_index, k_impact_node_bits);
	stream_write_bit(stream, event->use_attached_effect);
}

// Read a world impact. Playback checks the definition and scales.
// @retail 0xa1960
bool c_projectile_impact_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_impact_payload *event = (s_projectile_impact_payload *)payload;
	event->definition_index = read_impact_definition(stream);
	event->first_scale = read_impact_scale(stream);
	event->second_scale = read_impact_scale(stream);
	long packed_direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_direction, &event->direction);
	simulation_read_position(stream, (real *)&event->position, k_impact_position_bits);
	long packed_normal = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_normal, &event->normal);
	bitstream_read_buffer(stream, &event->material_index, k_impact_material_bits);
	return true;
}

// Reads the common fields of an impact, then the node and whether to use the attached effect if available.
// @retail 0xa1cc0
bool c_projectile_object_impact_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_impact_payload *event = (s_projectile_impact_payload *)payload;
	event->definition_index = read_impact_definition(stream);
	event->first_scale = read_impact_scale(stream);
	event->second_scale = read_impact_scale(stream);
	long packed_direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_direction, &event->direction);
	simulation_read_position(stream, (real *)&event->position, k_impact_position_bits);
	long packed_normal = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_normal, &event->normal);
	bitstream_read_buffer(stream, &event->material_index, k_impact_material_bits);
	event->node_index = bitstream_read_number(stream, k_impact_node_bits);
	event->use_attached_effect = bitstream_read_flag(stream);
	return true;
}

// Receiving a position stops the device and sets its group value. A group target either snaps the
// devices into place or asks the group to start moving. Ignore out-of-range values.
// @retail 0xa3fd0
void device_apply_network_values(long index, bool immediate, bool set_position, real position, bool set_group_target, real group_target)
{
	s_replicated_device *object = (s_replicated_device *)OBJECT(index);
	if (set_position && !(position < 0.0f || position > 1.0f))
	{
		object->position = position;
		object->position_velocity = 0.0f;
		device_mark_moved(index);
		long group = object->position_group_index;
		if (group != NONE)
			((s_device_group *)g_device_groups.groups->data)[group & 0xffff].value = position;
	}
	if (set_group_target && !(group_target < 0.0f || group_target > 1.0f))
	{
		long group = object->position_group_index;
		if (group != NONE)
		{
			if (immediate)
				device_snap_position(index, group_target);
			else
				device_group_request_value(group, group_target);
		}
	}
}

// Plays the effects of a projectile hitting the world. Ignores invalid projectile tags and
// out-of-range scales, but still returns true.
// @retail 0xa1a80
bool c_projectile_impact_effect_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	if (event->definition_index != NONE && cache_tag_get_in_group(_tag_code_projectile, event->definition_index) &&
		!(event->first_scale < 0.0f || event->first_scale > 1.0f || event->second_scale < 0.0f || event->second_scale > 1.0f))
	{
		projectile_play_impact_effects(event->definition_index, event->first_scale, event->second_scale, &event->direction,
			(point3f const *)&event->position, &event->normal, event->material_index, false, NONE, NONE, false);
	}
	return true;
}

// Collects the requested changes to a weapon's state. Objective weapons also report their multiplayer
// flags and slot. Empty weapons repeat their ammunition update even when the counts and battery use are unchanged.
// @retail 0xa1f70
long c_weapon_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_weapon_state *update = (s_simulation_weapon_state *)state;
	long object_offset = (object_index & 0xffff) * (int)sizeof(s_simulation_object_header);
	s_replicated_weapon *object =
		(s_replicated_weapon *)((s_simulation_object_header *)(object_offset + g_object_headers->data))->object;
	long result = ((c_item_type *)this)->c_item_type::collect_object_changes(object_index, requested_flags & k_item_update_mask,
		sizeof(s_simulation_item_state), state);
	dword requested_fields = requested_flags;
	// The weapon tag is read after the item changes.
	s_object_view *updated_object = OBJECT(object_index);
	byte *definition = g_tag_instances[updated_object->definition_index & 0xffff].bytes;
	if (((s_weapon_definition *)definition)->objective_type)
	{
		// The high byte of the weapon status supplies four multiplayer bits.
		if (requested_fields & k_weapon_multiplayer_state_flag)
		{
			dword source_flags = object->status_flags;
			byte flags = (byte)((source_flags >> k_weapon_multiplayer_shift) & k_multiplayer_bit_0);
			if (source_flags & k_weapon_status_bit_9)
				flags |= k_multiplayer_bit_1;
			else
				flags &= ~k_multiplayer_bit_1;
			if (source_flags & k_weapon_status_bit_10)
				flags |= k_multiplayer_bit_2;
			else
				flags &= ~k_multiplayer_bit_2;
			if (source_flags & k_weapon_status_bit_11)
				flags |= k_multiplayer_bit_3;
			else
				flags &= ~k_multiplayer_bit_3;
			if (update->weapon_flags != flags)
			{
				// This byte store uses the original state address to match the original's code.
				*(byte *)(state + offsetof(s_simulation_weapon_state, weapon_flags)) = flags;
				result |= k_weapon_multiplayer_state_flag;
			}
		}
		if ((requested_fields & k_weapon_objective_slot_flag) && update->objective_slot != object->objective_slot)
		{
			update->objective_slot = object->objective_slot;
			result |= k_weapon_objective_slot_flag;
		}
	}
	// Battery use and both round counts travel together.
	if (requested_fields & k_weapon_ammo_flag)
	{
		definition = g_tag_instances[object->definition_index & 0xffff].bytes;
		bool battery_updated = false;
		bool force_ammo_update = !weapon_has_ammunition(object_index);
		if (update->battery_used_fraction != object->battery_used_fraction || force_ammo_update)
		{
			update->battery_used_fraction = object->battery_used_fraction;
			result |= k_weapon_ammo_flag;
			battery_updated = true;
		}
		if (((s_weapon_definition *)definition)->magazine_count > 0 &&
			(update->loaded_round_count != object->loaded_round_count ||
				update->reserve_round_count != object->reserve_round_count || battery_updated || force_ammo_update))
		{
			update->battery_used_fraction = object->battery_used_fraction;
			update->loaded_round_count = object->loaded_round_count;
			update->reserve_round_count = object->reserve_round_count;
			result |= k_weapon_ammo_flag;
		}
	}
	return result;
}

// Weapons call the item reader out of line before reading their own fields to match the original's code.
__declspec(noinline) bool item_type_read_update(c_object_type_definition *definition, long is_creation, dword *flags, long state, s_bitstream *stream);

// Reads an item update from the stream, first the common object fields and then the optional rest state.
// @retail 0xa0640
bool item_type_read_update(c_object_type_definition *definition, long is_creation, dword *flags, long state, s_bitstream *stream)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	// Taking the address keeps the unused creation argument on the stack.
	long const *creation_reference = &is_creation;
	(void)*creation_reference;
	bool result = simulation_object_read_update(flags, state, stream, definition);
	if (bitstream_read_flag(stream))
	{
		update->at_rest = bitstream_read_flag(stream);
		*flags |= k_item_rest_flag;
	}
	if (result && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Reads the common fields and the optional rest state.
// @retail 0xa0520
bool c_item_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	return item_type_read_update(this, is_creation, read_flags, state, stream);
}

// Projectiles use the item rest bit after the common fields.
// @retail 0xa1350
bool c_projectile_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	bool result = simulation_object_read_update(read_flags, state, stream, this);
	if (bitstream_read_flag(stream))
	{
		update->at_rest = bitstream_read_flag(stream);
		*read_flags |= k_item_rest_flag;
	}
	if (result && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Reads a fraction of 0 to 1, for which maximum stands for 1. The ends come out exact.
PRIVATE inline real read_object_fraction(s_bitstream *stream, long bits, long maximum)
{
	long value = bitstream_read_number(stream, bits);
	real result;
	if (!value)
		result = 0.0f;
	else if (value >= maximum)
		result = 1.0f;
	else
		result = ((maximum - value) * 0.0f + value * 1.0f) * (1.0f / maximum);
	return result;
}

// Reads the device position and group target independently as 14-bit fractions after the common fields.
// @retail 0xa4320
bool c_device_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	s_simulation_device_state *update = (s_simulation_device_state *)state;
	bool result = simulation_object_read_update(read_flags, state, stream, this);
	if (bitstream_read_flag(stream))
	{
		update->position_value = read_object_fraction(stream, k_device_fraction_bits, k_device_fraction_maximum);
		*read_flags |= k_device_position_flag;
	}
	if (bitstream_read_flag(stream))
	{
		update->group_position = read_object_fraction(stream, k_device_fraction_bits, k_device_fraction_maximum);
		*read_flags |= k_device_group_flag;
	}
	if (result && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Reads the item update and any weapon flags, objective slot, round counts and battery use that follow.
// The slot is sent as its value plus one and must decode to NONE or 0 to 8.
// @retail 0xa26d0
bool c_weapon_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	s_simulation_weapon_state *update = (s_simulation_weapon_state *)state;
	bool result = item_type_read_update(this, is_creation, read_flags, state, stream) != false;
	if (bitstream_read_flag(stream))
	{
		update->weapon_flags = (byte)bitstream_read_number(stream, k_weapon_multiplayer_state_bits);
		*read_flags |= k_weapon_multiplayer_state_flag;
	}
	if (bitstream_read_flag(stream))
	{
		update->objective_slot = (short)(bitstream_read_number(stream, k_objective_slot_bits) - 1);
		*read_flags |= k_weapon_objective_slot_flag;
		if (update->objective_slot != NONE)
			result = result && update->objective_slot >= 0 && update->objective_slot < k_objective_slot_count;
	}
	if (bitstream_read_flag(stream))
	{
		update->unsigned_loaded_round_count = (word)bitstream_read_number(stream, k_loaded_round_bits);
		update->unsigned_reserve_round_count = (word)bitstream_read_number(stream, k_reserve_round_bits);
		update->battery_used_fraction = read_object_fraction(stream, k_seven_bit_fraction_bits, k_seven_bit_fraction_maximum);
		*read_flags |= k_weapon_ammo_flag;
	}
	if (result && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Writes the update of an item: the common parts of an object, then whether it is at rest. The common parts
// leave one bit more than reserve free, for the bit that tells whether the last part follows.
// @retail 0xa0540
bool item_type_write_update(c_object_type_definition *definition, long is_creation, long requested, dword *written,
	long state, s_bitstream *stream, long reserve)
{
	s_simulation_item_state const *update = (s_simulation_item_state const *)state;
	bool result = false;
	// The outer writer still needs the original reserve after the item bit.
	long const *reserve_reference = &reserve;
	long total_reserve = reserve + k_item_extra_field_count;
	if (simulation_object_write_update(is_creation, requested & k_object_update_mask, written,
		state, (long)stream, definition->should_keep_position_inside_world(), total_reserve))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, k_item_rest_field, k_item_extra_field_count,
			requested & k_item_rest_flag, *reserve_reference);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, k_item_rest_field, "at-rest-exists"))
				bitstream_write_flag(stream, update->at_rest);
			flags_writer_end(&writer);
			*written |= writer.written;
			result = true;
		}
	}
	return result;
}

// Reserves one bit after the common fields to say whether the projectile rest state follows.
// @retail 0xa1250
bool c_projectile_type::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_simulation_item_state const *update = (s_simulation_item_state const *)state;
	bool result = false;
	long const *reserve_reference = &reserved_bits;
	long reserve = reserved_bits + k_item_extra_field_count;
	if (simulation_object_write_update(is_creation, requested_flags & k_object_update_mask, written_flags,
		state, output_stream, should_keep_position_inside_world(), reserve))
	{
		s_flags_writer writer;
		s_bitstream *stream = (s_bitstream *)output_stream;
		flags_writer_initialize(&writer, stream, k_item_rest_field, k_item_extra_field_count,
			requested_flags & k_item_rest_flag, *reserve_reference);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, k_item_rest_field, "at-rest-exists"))
				bitstream_write_flag(stream, update->at_rest);
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Writes a fraction of 0 to 1 in 14 bits.
PRIVATE inline void write_device_fraction(s_bitstream *stream, real position)
{
	bitstream_write_number(stream, real_to_long(position * k_device_fraction_scale), k_device_fraction_bits);
}

// Reserves two presence bits so the device position and group target can be sent independently.
// @retail 0xa41b0
bool c_device_type::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_simulation_device_state const *update = (s_simulation_device_state const *)state;
	bool result = false;
	long const *reserve_reference = &reserved_bits;
	long reserve = reserved_bits + k_device_extra_field_count;
	if (simulation_object_write_update(is_creation, requested_flags & k_object_update_mask, written_flags,
		state, output_stream, should_keep_position_inside_world(), reserve))
	{
		s_flags_writer writer;
		s_bitstream *stream = (s_bitstream *)output_stream;
		flags_writer_initialize(&writer, stream, k_device_position_field, k_device_extra_field_count,
			requested_flags & k_device_position_fields_mask, *reserve_reference);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, k_device_position_field, "position-exists"))
				write_device_fraction(stream, update->position_value);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, k_device_group_field, "position-group-position-exists"))
				write_device_fraction(stream, update->group_position);
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Items add no creation fields beyond the common ones.
// @retail 0xa4170
bool c_item_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = simulation_object_read_creation(info, stream, this);
	if (stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift) && valid)
		return true;
	return false;
}

// Reads the common object creation data for a weapon.
// The item and weapon bounds checks are separate to match the original's code.
// @retail 0xa23a0
bool c_weapon_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = simulation_object_read_creation(info, stream, this);
	valid = stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift) && valid;
	if (stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift) && valid)
		return true;
	return false;
}

// Writes the item state while reserving room for any subtype fields.
// @retail 0xa04f0
bool c_item_type::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	return item_type_write_update(this, is_creation, requested_flags, written_flags,
		state, (s_bitstream *)output_stream, reserved_bits);
}

// Reserves three presence bits after the item update. The two round counts and battery use travel together.
// @retail 0xa2470
bool c_weapon_type::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_simulation_weapon_state const *update = (s_simulation_weapon_state const *)state;
	bool result = false;
	long const *reserve_reference = &reserved_bits;
	long reserve = reserved_bits + k_weapon_extra_field_count;
	s_bitstream *stream = (s_bitstream *)output_stream;
	if (item_type_write_update(this, is_creation, requested_flags & k_item_update_mask, written_flags,
		state, stream, reserve))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, k_weapon_multiplayer_state_field, k_weapon_extra_field_count,
			requested_flags & k_weapon_extra_fields_mask, *reserve_reference);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, k_weapon_multiplayer_state_field, "multiplayer-state-exists"))
				stream_write_checked(stream, update->weapon_flags, k_weapon_multiplayer_state_bits);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, k_weapon_objective_slot_field, "multiplayer-team-exists"))
				stream_write_checked(stream, update->objective_slot + 1, k_objective_slot_bits);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, k_weapon_ammo_field, "weapon-ammo-exists"))
			{
				stream_write_checked(stream, update->loaded_round_count, k_loaded_round_bits);
				stream_write_checked(stream, update->reserve_round_count, k_reserve_round_bits);
				write_seven_bit_fraction(stream, update->battery_used_fraction);
			}
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Set the rest state before applying the common motion update.
// @retail 0xa03d0
void c_item_type::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	s_simulation_item_state const *update = (s_simulation_item_state const *)state;
	if (flags & k_item_rest_flag)
		object_set_physics_at_rest(object_index, update->at_rest);
	long mask = flags & k_object_update_mask;
	if (mask)
		simulation_object_state_take_over(this, mask, object_index, state);
}

// Projectiles apply motion first, then the rest state.
// @retail 0xa0e10
void c_projectile_type::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	s_simulation_item_state const *update = (s_simulation_item_state const *)state;
	long mask = flags & k_object_update_mask;
	if (mask)
		simulation_object_state_take_over(this, mask, object_index, state);
	if (flags & k_item_rest_flag)
		object_set_physics_at_rest(object_index, update->at_rest);
}

// Compares motion, scale, vitality and battery use of two weapon states at transmission precision.
// Clears the compared fields and smoothing in both states even on failure.
// @retail 0xa27f0
bool c_weapon_type::compare_states(long first_state, long second_state, long unused)
{
	s_simulation_weapon_state *second = (s_simulation_weapon_state *)second_state;
	bool result = simulation_object_states_match(first_state, second_state, this) &&
		fabs(second->battery_used_fraction -
			((s_simulation_weapon_state const *)first_state)->battery_used_fraction) < k_battery_fraction_step;
	second->battery_used_fraction = 0.0f;
	((s_simulation_weapon_state *)first_state)->battery_used_fraction = 0.0f;
	return result;
}

// Apply the received position and request any new group target.
// @retail 0xa3f70
void c_device_type::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	s_simulation_device_state const *update = (s_simulation_device_state const *)state;
	long mask = flags & k_object_update_mask;
	if (mask)
		simulation_object_state_take_over(this, mask, object_index, state);
	if (flags & k_device_position_fields_mask)
		device_apply_network_values(object_index, false,
			(bool)(((dword)flags >> k_device_position_field) & 1), update->position_value,
			(bool)(((dword)flags >> k_device_group_field) & 1), update->group_position);
}

// Compares motion, scale, vitality, device position and group value of two device states at transmission precision.
// Clears the compared fields and smoothing in both states even on failure.
// @retail 0xa4410
bool c_device_type::compare_states(long first_state, long second_state, long unused)
{
	s_simulation_device_state *first = (s_simulation_device_state *)first_state;
	s_simulation_device_state *second = (s_simulation_device_state *)second_state;
	bool result = simulation_object_states_match(first_state, second_state, this) &&
		fabs(second->position_value - first->position_value) < k_device_fraction_step;
	second->position_value = 0.0f;
	first->position_value = 0.0f;
	result = result &&
		fabs(second->group_position - first->group_position) < k_device_fraction_step;
	second->group_position = 0.0f;
	first->group_position = 0.0f;
	return result;
}

// For objective weapons, changing slots removes the old registration. NONE leaves the weapon unregistered.
// An ammunition update always sets battery use, but sets both round counts only if the first magazine exists
// and neither count exceeds its limit.
// @retail 0xa2140
void c_weapon_type::apply_fields_to_object(long object_index, long flags, long state_size, long state)
{
	s_simulation_weapon_state const *update = (s_simulation_weapon_state const *)state;
	s_replicated_weapon *object = (s_replicated_weapon *)OBJECT(object_index);
	// Apply the shared item state before updating objective registration.
	word mask = flags & k_item_update_mask;
	if (mask)
	{
		if (mask & k_item_rest_flag)
			object_set_physics_at_rest(object_index, update->at_rest);
		long low_mask = mask & k_object_update_mask;
		if (low_mask)
			simulation_object_state_take_over(this, low_mask, object_index, state);
	}
	// Restore the multiplayer flags only for weapons defined as objectives.
	long state_mask = flags & k_weapon_multiplayer_state_flag;
	if (state_mask || (flags & k_weapon_objective_slot_flag))
	{
		byte *tag = WEAPON_TAG_BYTES(OBJECT(object_index)->definition_index);
		if (((s_weapon_definition const *)tag)->objective_type)
		{
			if (state_mask)
			{
				if (update->weapon_flags & k_multiplayer_bit_0)
					object->multiplayer_bit_0 = true;
				else
					object->multiplayer_bit_0 = false;
				if (update->weapon_flags & k_multiplayer_bit_1)
					object->multiplayer_bit_1 = true;
				else
					object->multiplayer_bit_1 = false;
				if (update->weapon_flags & k_multiplayer_bit_2)
					object->multiplayer_bit_2 = true;
				else
					object->multiplayer_bit_2 = false;
				if (update->weapon_flags & k_multiplayer_bit_3)
					object->multiplayer_bit_3 = true;
				else
					object->multiplayer_bit_3 = false;
			}
			if ((flags & k_weapon_objective_slot_flag) && object->objective_slot != update->objective_slot)
			{
				if (TEST_FIELD_BIT(object->is_registered_objective))
					game_engine_unregister_objective(object_index);
				word new_slot = update->unsigned_objective_slot;
				if (new_slot != 0xffff)
					game_engine_register_objective(object_index, new_slot);
			}
		}
	}
	// A battery update is valid even when the round counts fail the capacity check.
	if (flags & k_weapon_ammo_flag)
	{
		byte *tag = WEAPON_TAG_BYTES(object->definition_index);
		object->battery_used_fraction_bits = update->battery_used_fraction_bits;
		if (((s_weapon_definition const *)tag)->magazine_count > 0)
		{
			s_weapon_magazine_definition const *limits = ((s_weapon_definition const *)tag)->magazines;
			short loaded = update->loaded_round_count;
			short reserve = update->reserve_round_count;
			if (loaded <= limits->rounds_loaded_maximum && reserve <= limits->rounds_unloaded_maximum)
			{
				object->loaded_round_count = loaded;
				object->reserve_round_count = update->reserve_round_count;
			}
		}
	}
}

// Reads the optional firing player (0 to 15) and target entity after the common creation data.
// A target may include a guidance marker index. The tracer and speed override flags always follow.
// @retail 0xa1120
bool c_projectile_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = (unsigned char)simulation_object_read_creation(info, stream, this) != 0;
	s_projectile_creation_fields *fields = (s_projectile_creation_fields *)info->subtype_data;
	if (bitstream_read_flag(stream))
	{
		fields->firing_player_index = bitstream_read_number(stream, k_firing_player_bits);
		valid = valid && fields->firing_player_index >= 0 && fields->firing_player_index < k_firing_player_count;
	}
	else
		fields->firing_player_index = NONE;
	if (bitstream_read_flag(stream))
	{
		long index = bitstream_read_number(stream, k_entity_index_bits);
		byte salt = (byte)bitstream_read_number(stream, k_entity_salt_bits);
		fields->target_entity_index = index | ((dword)salt << k_entity_salt_shift);
		if (bitstream_read_flag(stream))
			fields->target_marker_index = bitstream_read_number(stream, k_projectile_target_marker_bits);
		else
			fields->target_marker_index = NONE;
	}
	else
	{
		fields->target_entity_index = NONE;
		fields->target_marker_index = NONE;
	}
	fields->is_tracer = bitstream_read_flag(stream);
	fields->has_speed_override = bitstream_read_flag(stream);
	if (valid && stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift))
		return true;
	return false;
}

// Start both device positions at zero before building the common state.
// @retail 0xa3db0
bool c_device_type::initialize_state(long data_size, long info, long state_size, s_entity_data *state)
{
	memset(state, 0, sizeof(s_simulation_device_state));
	bool result = false;
	if (simulation_object_build_initial_state((s_entity_info *)info, (s_simulation_object_state *)state, this))
		result = true;
	return result;
}

// New items start with the rest flag clear.
// @retail 0xa02a0
bool c_item_type::initialize_state(long data_size, long info, long state_size, s_entity_data *state)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	memset(state, 0, sizeof(s_simulation_item_state));
	bool result = false;
	if (simulation_object_build_initial_state((s_entity_info *)info, (s_simulation_object_state *)state, this))
	{
		update->at_rest_byte = 0;
		result = true;
	}
	return result;
}

// Builds the initial state of a weapon with no objective slot.
// Clears its item state separately after clearing the whole weapon state.
// @retail 0xa1f10
bool c_weapon_type::initialize_state(long data_size, long info, long state_size, s_entity_data *state)
{
	s_simulation_weapon_state *update = (s_simulation_weapon_state *)state;
	memset(state, 0, sizeof(s_simulation_weapon_state));
	memset(state, 0, sizeof(s_simulation_item_state));
	bool result = false;
	if (simulation_object_build_initial_state((s_entity_info *)info, (s_simulation_object_state *)state, this))
	{
		update->at_rest_byte = 0;
		update->weapon_flags = 0;
		update->objective_slot = NONE;
		result = true;
	}
	return result;
}

// Items send the common creation fields alone.
// @retail 0xa2380
void c_item_type::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
}

// Write the optional firing player and target entity, then the guidance marker if the target has one.
// The tracer and speed override bits always follow.
// @retail 0xa0f50
void c_projectile_type::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	s_projectile_creation_data const *creation = (s_projectile_creation_data const *)info;
	stream_write_bit(stream, creation->projectile.firing_player_index != NONE);
	long firing_player = creation->projectile.firing_player_index;
	if (firing_player != NONE)
		stream_write_checked(stream, firing_player, k_firing_player_bits);
	stream_write_bit(stream, creation->projectile.target_entity_index != NONE);
	if (creation->projectile.target_entity_index != NONE)
	{
		simulation_write_entity_identifier(creation->projectile.target_entity_index, stream);
		stream_write_bit(stream, creation->projectile.target_marker_index != NONE);
		long target_marker = creation->projectile.target_marker_index;
		if (target_marker != NONE)
			stream_write_checked(stream, target_marker, k_projectile_target_marker_bits);
	}
	stream_write_bit(stream, creation->projectile.is_tracer != 0);
	stream_write_bit(stream, creation->projectile.has_speed_override != 0);
}

// Creates an item from its scenario placement or the creation data and state. Clear the flags of fields
// consumed during creation. A scenario placement can lose its old replicated object even on failure.
// @retail 0xa0350
long c_item_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	byte creation[sizeof(s_object_placement_data)];
	simulation_object_fill_placement(creation, info, flags, state, this);
	long index;
	if (info->placement_index != NONE)
		index = simulation_object_create_from_scenario(info);
	else
		index = object_new_from_placement(creation);
	if (index != NONE)
		OBJECT(index)->map_item_index = info->map_item_index;
	return index;
}

// Creates the device and applies the position and group target immediately. Clear their flags to avoid
// repeating the move. A scenario placement can lose its old replicated object even on failure.
// @retail 0xa3eb0
long c_device_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	s_simulation_device_state const *update = (s_simulation_device_state const *)state;
	byte creation[sizeof(s_object_placement_data)];
	simulation_object_fill_placement(creation, info, flags, state, this);
	long index;
	if (info->placement_index != NONE)
		index = simulation_object_create_from_scenario(info);
	else
		index = object_new_from_placement(creation);
	if (index != NONE)
	{
		((byte *)OBJECT(index))[offsetof(s_object_view, map_item_index)] = info->map_item_index;
		if (*flags & k_device_position_fields_mask)
		{
			device_apply_network_values(index, true, (*flags & k_device_position_flag) != 0, update->position_value,
				(*flags & k_device_group_flag) != 0, update->group_position);
			*flags &= ~k_device_position_fields_mask;
		}
	}
	return index;
}

// Creates a projectile from the received data. A known firing player supplies the owner, unit and team.
// A target needs a local object. Creation from a scenario placement fails for projectile definitions.
// @retail 0xa0c50
long c_projectile_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	byte creation[sizeof(s_object_placement_data)];
	simulation_object_fill_placement(creation, info, flags, state, this);
	s_projectile_creation_data const *fields = (s_projectile_creation_data const *)info;
	// The firing player supplies both the placement and the effect owner.
	if (fields->projectile.firing_player_index != NONE)
	{
		byte *player = datum_get_absolute_inlined(g_player_records, fields->projectile.firing_player_index);
		if (player)
		{
			long player_index = data_datum_index(g_player_records, fields->projectile.firing_player_index);
			PLACEMENT_FIELD(creation, long, object_index) = FIRING_PLAYER_FIELD(player, long, unit_index);
			PLACEMENT_FIELD(creation, long, player_index) = player_index;
			PLACEMENT_FIELD(creation, long, team) = (signed char)FIRING_PLAYER_FIELD(player, byte, team_byte);
			PLACEMENT_FIELD(creation, long, owner.object_index) = FIRING_PLAYER_FIELD(player, long, unit_index);
			PLACEMENT_FIELD(creation, long, owner.player_index) = player_index;
			PLACEMENT_FIELD(creation, short, owner.team) = (signed char)FIRING_PLAYER_FIELD(player, byte, team_byte);
		}
	}
	long projectile_index;
	if (info->placement_index != NONE)
		projectile_index = simulation_object_create_from_scenario(info);
	else
		projectile_index = object_new_from_placement(creation);
	if (projectile_index != NONE)
	{
		long offset = (projectile_index & 0xffff) * (int)sizeof(s_simulation_object_header);
		s_object_view *object = ((s_simulation_object_header *)(g_object_headers->data + offset))->object;
		((byte *)object)[offsetof(s_object_view, map_item_index)] = info->map_item_index;
		if (fields->projectile.has_speed_override)
		{
			object = ((s_simulation_object_header *)(g_object_headers->data + offset))->object;
			dword_flag_set(&((s_projectile *)object)->projectile.flags, _projectile_speed_override_bit, true);
		}
		// The target needs a local object. projectile_get_target_point uses the marker index
		// to select a target on its model, or the body marker for NONE.
		long target_entity = fields->projectile.target_entity_index;
		if (target_entity != NONE)
		{
			s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
			s_simulation_entity *entity = simulation_entity_try_get(&world->database->table, target_entity);
			if (entity && entity->object_index != NONE)
			{
				s_projectile_target request;
				request.object_index = entity->object_index;
				request.marker_index = fields->projectile.target_marker_index_low;
				projectile_set_target(projectile_index, &request);
			}
		}
		// Creation can set the tracer bit even when the sender left it clear.
		if (!fields->projectile.is_tracer)
		{
			object = ((s_simulation_object_header *)(g_object_headers->data + offset))->object;
			dword_flag_set(&((s_projectile *)object)->projectile.flags, _projectile_tracer_bit, false);
		}
	}
	return projectile_index;
}

// Creates a weapon through the item creation routine, passing the item sizes.
// A scenario placement can lose its old replicated object even on failure.
// @retail 0xa2120
long c_weapon_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	return ((c_item_type *)this)->c_item_type::place_object(sizeof(s_item_creation_data),
		info, flags, sizeof(s_simulation_item_state), state);
}
