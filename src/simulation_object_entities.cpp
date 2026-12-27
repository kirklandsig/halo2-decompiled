// @flags /O2 /arch:SSE /Gr
/* How objects are created, updated and removed over the network. The host keeps an entity for each object that the other
   machines must know. Its creation data is sent once. Later updates usually send only the fields that change. The entity's
   type tells how both are filled from the object, written, read and applied.
   The file has these methods for the common base of the types (c_object_type_definition in simulation_objects.h) and for
   turrets, generic objects, items, projectiles, weapons and devices. For creation, start at capture_creation_data on the
   host and at create_in_game on the receiving machine. A later change goes through collect_state_changes, write_update,
   read_update and apply_update.
   It also writes and reads the events of a projectile that hits something, and plays those of a hit on the world.
   event_definitions.h explains the methods of an event. */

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
#include "string_format.h"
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
#include "object_lifecycle.h"

enum
{
	k_turret_creation_bits = 0x74,
	k_firing_player_count = 16,
	k_device_fraction_bits = 14,
	k_device_fraction_maximum = 16383,
	k_weapon_multiplayer_state_bits = 4,
	k_objective_slot_bits = 5,
	k_unsigned_objective_slot_none = 0xffff,
	/* Bits 8 to 11 of the status of an objective weapon travel as bits 0 to 3 of the update. The code here does not show
	   what they mean. */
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

// The part of a device that an update reads and sets. The position follows the value of the device's group, from 0 to 1.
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

// The part of a weapon that an update reads and sets. Of the magazines it carries only the rounds of the first.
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
	((index) & k_tag_index_mask) * (int)sizeof(s_tag_instance) + offsetof(s_tag_instance, bytes)))

// The firing player's unit and team are read twice, for the placement and its owner, to match the original's code.
#define FIRING_PLAYER_FIELD(record, type, field) (*(type *)((record) + offsetof(s_player_datum, field)))
#define PLACEMENT_FIELD(placement, type, field) (*(type *)((placement) + offsetof(s_object_placement_data, field)))

c_turret_entity_definition g_simulation_entity_turret;

#define OBJECT_HEADER(index) (&((s_simulation_object_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define OBJECT(index) (OBJECT_HEADER(index)->object)

__declspec(noinline) void object_detach_simulation_entity(long object_index);

// The short methods first: types, names for reports, sizes in bytes and the fields of an update.

// @retail 0x9f9d0
long c_turret_entity_definition::get_entity_type()
{
	return _simulation_entity_turret;
}

// @retail 0xa3980
const char *c_turret_entity_definition::get_name()
{
	return "turret";
}

// Gives the size of the common state kept between updates.
// @retail 0xa06a0
long c_object_type_definition::get_state_size()
{
	return sizeof(s_entity_data);
}

// Gives the size of the creation data, which ends with the model variant or the mount's entity identifier.
// @retail 0x9fce0
long c_object_type_definition::get_creation_data_size()
{
	return sizeof(s_object_creation_data);
}

// Gives the number of common fields. Each has one presence bit in an update, which tells whether the field follows.
// @retail 0xa0250
long c_object_type_definition::get_update_field_count()
{
	return k_object_update_field_count;
}

// Gives the fields that can be sent with a creation: the death flag, transform and velocities.
// @retail 0x9a9f0
long c_object_type_definition::get_creation_update_mask()
{
	return k_object_creation_update_mask;
}

// Tells whether a joining machine must receive this entity before synchronization can finish. The type decides that from
// the object in object_required_for_join.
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

// Tells whether the entity has an object here. An object index alone is insufficient until creation succeeds.
// @retail 0xa5bb0
bool c_object_type_definition::has_live_object(s_simulation_entity *entity)
{
	if (entity->object_index != NONE && entity->has_game_entity)
	{
		return true;
	}
	return false;
}

// Returns true to let the sender send the creation data without waiting for another entity.
// A turret still needs its mount on the receiving machine when place_object looks for it.
// @retail 0xa5750
bool c_object_type_definition::can_create_for_view(long entity, long observers)
{
	return true;
}

// Estimates 116 bits for the common creation data and the optional mount identifier.
// @retail 0xa3b10
void c_turret_entity_definition::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_turret_creation_bits;
}

// Writes a score that tells how much the turret matters to the players on the receiving machine.
// These players are the observers. A positive fixed weight in g_network_configuration.creation_weights
// skips the distance test and gives a score of -1. The other types report relevance the same way.
// @retail 0xa3b20
void c_turret_entity_definition::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
	{
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	}
	string_format_bounded(buffer, size, "turret creation: relevance=%5.3f", relevance);
}

// Estimates the smallest pending update of this object in bits. bits is the address of the result.
// @retail 0xa0ab0
void c_object_type_definition::estimate_update_bits(long entity, long pending_update, long bits)
{
	((s_object_update_flags const *)pending_update)->object_minimum_update_bits((long *)bits, this);
}

// Writes the creation data of a turret. A bit after the common part tells whether the mount's entity identifier follows.
// The mount is the object that the turret is attached to.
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

// Reads the turret and its optional mount identifier and returns true if the common data is valid and the whole read
// fits. The 10-bit index selects an entity slot. The 4-bit salt distinguishes successive uses of that slot. NONE means
// no mount was sent.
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

// Writes the requested common fields and returns true if the ten presence bits and the reserved bits fit.
// Individual fields may be omitted for lack of space even on success.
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

// Decodes the common fields and returns true if they are valid and the whole read fits in the packet.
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

// Returns true if motion, scale and vitality agree at transmission precision.
// Clears those fields and the smoothing block in both states, even on failure.
// @retail 0xa3d10
bool c_object_type_definition::compare_states(long first_state, long second_state, long unused)
{
	return simulation_object_states_match(first_state, second_state, this);
}

// Always returns true. No type of object overrides it and nothing in the game's source calls it.
// @retail 0xa4870
bool c_object_type_definition::always_succeeds(long unused_first, long unused_second, long unused_third)
{
	return true;
}

// Fills the creation data of an entity that this machine owns from its object. The type does it in fill_creation_data.
// @retail 0xa59f0
void c_object_type_definition::capture_creation_data(s_simulation_entity *entity, long data_size, s_object_creation_data *creation_data)
{
	fill_creation_data(entity->object_index, data_size, creation_data);
}

// Builds the initial state from the creation data and returns true if the definition is an object tag.
// Every machine starts from the same state, so only changes need to be sent.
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

// Updates the saved state and returns true if the entity has an object, even if no fields change.
// On success the fields selected for transmission replace the requested flags.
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

// Gives the turret the entity's new identifier. All identifiers get their next salt at the same time (see
// c_simulation_entity_database::advance_identifiers), so that of the mount is moved to its next salt too.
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

// Creates or finds the entity's object and returns true if it links the two.
// An object pending deletion cannot be linked. place_object clears the flags of the fields it uses.
// After linking, the remaining fields are applied as an update.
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
			[entity->object_index & k_object_pool_index_mask].flags & k_object_header_pending_deletion))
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

// Applies a received update and returns true if the entity still has an object here to receive it.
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

// Clears the entity's object index and returns true if it had an object.
// Requests deletion unless keeps_object says the object stays in play.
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

// Tells whether this machine can keep the entity when it takes over as host. An entity with no object is rejected.
// Otherwise accept_object prepares the object.
// @retail 0xa5b80
bool c_object_type_definition::accept_on_host_change(s_simulation_entity *entity)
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

// Fills the creation data of a turret from its object. The mount is described by its entity, if this machine owns that.
// @retail 0xa3990
void c_turret_entity_definition::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	s_object_view *object = OBJECT(object_index);
	memset(creation_data, 0, sizeof(*creation_data));
	// The object is looked up again after the clear to match the original's code.
	s_object_view *current = OBJECT(object_index);
	creation_data->definition_index = current->definition_index;
	creation_data->placement_index = current->scenario_placement_index;
	creation_data->map_item_index = current->map_item_index;
	creation_data->emblem_settings = current->emblem_settings;
	creation_data->identifier = simulation_object_get_owned_entity(object->parent_index);
}

// Copies the requested common fields that changed from the object to the state and returns them as a mask.
// @retail 0xa3a00
long c_object_type_definition::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	return simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
}

// Tells whether a joining machine must have the object. A join can finish without a dead object created during play. All
// other objects of the base type are required.
// @retail 0xa09b0
bool c_object_type_definition::object_required_for_join(long object_index)
{
	s_object_view *object = OBJECT(object_index);
	bool result = false;
	if (object->placement_source != _placement_source_created_in_game || !TEST_FIELD_BIT(object->body_depleted))
	{
		result = true;
	}
	return result;
}

// Finds the turret among the children of the object it is mounted on: the first one with the right
// definition and without an entity. Returns the child's object index or NONE if no child qualifies.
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

// Tells whether the turret stays in the game when its entity goes. One that is mounted on something only loses its entity.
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

// Returns true if the position writer should look for a nearby point inside the world after creation
// when rounding moves a position outside it. At creation the writer always tries this.
// The base type returns false, so the search stops after creation.
// @retail 0x9bed0
bool c_object_type_definition::should_keep_position_inside_world()
{
	return false;
}

// Copies the smoothed motion out of the state and always returns true.
// This is the motion the machine shows while it hides a correction.
// @retail 0xa0410
bool c_object_type_definition::get_smoothing(long state_size, s_entity_data *source, long *block)
{
	memcpy(block, source->smoothing, sizeof(source->smoothing));
	return true;
}

// Copies the smoothed motion into the entity's state. Each smoothing step can replace the saved pose.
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

// Returns the name used in reports for crates and scenery.
// @retail 0xa0690
const char *c_generic_type::get_name()
{
	return "generic";
}

// Tells whether a joining machine must have the object, which it must if the object was placed before play. The exception
// for live vehicles created during play does not apply to the crates and scenery selected by
// simulation_entity_type_from_definition.
// @retail 0xa06b0
bool c_generic_type::object_required_for_join(long object_index)
{
	s_object_view *object = OBJECT(object_index);
	bool result = false;
	if (object->placement_source != _placement_source_created_in_game ||
		(((1 << object->type) & k_object_vehicle_flag) && !TEST_FIELD_BIT(object->body_depleted)))
		result = true;
	return result;
}

// Writes the relevance of an item creation as text. See c_turret_entity_definition::describe_creation.
// @retail 0xa0440
void c_item_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "item creation: relevance=%5.3f", relevance);
}

// Writes the relevance of a generic creation as text. See c_turret_entity_definition::describe_creation.
// @retail 0xa0890
void c_generic_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "generic creation: relevance=%5.3f", relevance);
}

// Writes the relevance of a projectile creation as text. See c_turret_entity_definition::describe_creation.
// @retail 0xa0ee0
void c_projectile_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "projectile creation: relevance=%5.3f", relevance);
}

// Writes the relevance of a weapon creation as text. See c_turret_entity_definition::describe_creation.
// @retail 0xa2310
void c_weapon_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "weapon creation: relevance=%5.3f", relevance);
}

// Writes the relevance of a device creation as text. See c_turret_entity_definition::describe_creation.
// @retail 0xa40a0
void c_device_type::describe_creation(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "device creation: relevance=%5.3f", relevance);
}

// Collects changes to the requested item fields and returns them as a mask. A change in the rest state is reported
// independently of changes to the motion.
// @retail 0xa02e0
long c_item_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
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

// Returns a mask of changes to the requested projectile fields. Like an item, a projectile reports
// changes in its rest state separately from changes in motion.
// @retail 0xa0be0
long c_projectile_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_item_state *update = (s_simulation_item_state *)state;
	long result = simulation_object_collect_changes(object_index, requested_flags & k_object_update_mask, state, this);
	if (requested_flags & k_item_rest_flag)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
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

// Tells whether the creation can be sent to the receiving machine now. A projectile with a target entity waits until that
// machine knows the target.
// @retail 0xa0e50
bool c_projectile_type::can_create_for_view(long entity, long observers)
{
	bool result = true;
	s_projectile_creation_data const *creation = ((s_simulation_entity *)entity)->projectile_creation_data;
	if (creation->projectile.target_entity_index != NONE)
	{
		if (!replication_entity_is_known_to_peer(OBSERVERS_ENTITY_CHANNEL(observers), creation->projectile.target_entity_index))
			result = false;
	}
	return result;
}

// Returns a mask of changes to the requested device fields. Reports the device's position and its position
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
			byte *group = g_device_groups.groups->data + (group_index & k_record_pool_index_mask) * (int)sizeof(s_device_group);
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

// Reads a scale of 0 to 1 that write_seven_bit_fraction wrote. The code 126 means 1, and so does the spare code 127.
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

// Returns the projectile's definition index from the scenario's list.
// Reads the nine bits written by scenario_definition_index_encode. Zero or a position
// outside the list gives NONE.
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

// Writes a projectile hit on the world. The first nine bits give the projectile definition's index
// in the scenario list plus one. Zero means the definition is absent or missing from the list.
// The effect scale and the target's remaining vitality follow, then the direction, impact point,
// surface normal and material.
// @retail 0xa18c0
void c_projectile_impact_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	scenario_definition_index_encode(event->definition_index, stream);
	write_seven_bit_fraction(stream, event->effect_scale);
	write_seven_bit_fraction(stream, event->remaining_target_vitality);
	bitstream_write_direction(stream, &event->direction);
	simulation_write_position(stream, event->position.n, k_impact_position_bits, true);
	bitstream_write_direction(stream, &event->normal);
	bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
}

// Writes a hit on an object: the same as for a hit on the world, then the struck node and the attached effect flag.
// @retail 0xa1ba0
void c_projectile_object_impact_effect_event::encode(long data_size, void const *payload, s_bitstream *stream)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	scenario_definition_index_encode(event->definition_index, stream);
	write_seven_bit_fraction(stream, event->effect_scale);
	write_seven_bit_fraction(stream, event->remaining_target_vitality);
	bitstream_write_direction(stream, &event->direction);
	simulation_write_position(stream, event->position.n, k_impact_position_bits, true);
	bitstream_write_direction(stream, &event->normal);
	bitstream_write_buffer(stream, &event->material_index, k_impact_material_bits);
	stream_write_checked(stream, event->node_index, k_impact_node_bits);
	stream_write_bit(stream, event->use_attached_effect);
}

// Reads a hit on the world and always returns true. apply checks the definition and scales.
// @retail 0xa1960
bool c_projectile_impact_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_impact_payload *event = (s_projectile_impact_payload *)payload;
	event->definition_index = read_impact_definition(stream);
	event->effect_scale = read_impact_scale(stream);
	event->remaining_target_vitality = read_impact_scale(stream);
	long packed_direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_direction, &event->direction);
	simulation_read_position(stream, event->position.n, k_impact_position_bits);
	long packed_normal = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_normal, &event->normal);
	bitstream_read_buffer(stream, &event->material_index, k_impact_material_bits);
	return true;
}

// Reads a hit on an object and always returns true.
// The common impact fields come first, then the node and whether to use the attached effect if available.
// @retail 0xa1cc0
bool c_projectile_object_impact_effect_event::decode(long data_size, void *payload, s_bitstream *stream)
{
	s_projectile_impact_payload *event = (s_projectile_impact_payload *)payload;
	event->definition_index = read_impact_definition(stream);
	event->effect_scale = read_impact_scale(stream);
	event->remaining_target_vitality = read_impact_scale(stream);
	long packed_direction = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_direction, &event->direction);
	simulation_read_position(stream, event->position.n, k_impact_position_bits);
	long packed_normal = bitstream_read_number(stream, k_direction_bits);
	direction_unpack_unit_vector(packed_normal, &event->normal);
	bitstream_read_buffer(stream, &event->material_index, k_impact_material_bits);
	event->node_index = bitstream_read_number(stream, k_impact_node_bits);
	event->use_attached_effect = bitstream_read_flag(stream);
	return true;
}

// Applies a received device position and group target. A position stops the device and sets its group value. A group target
// either snaps the devices into place or asks the group to start moving. Values outside 0 to 1 are ignored.
// @retail 0xa3fd0
void device_apply_network_values(long device_index, bool immediate, bool set_position, real position, bool set_group_target, real group_target)
{
	s_replicated_device *object = (s_replicated_device *)OBJECT(device_index);
	if (set_position && !(position < 0.0f || position > 1.0f))
	{
		object->position = position;
		object->position_velocity = 0.0f;
		device_mark_moved(device_index);
		long group = object->position_group_index;
		if (group != NONE)
			((s_device_group *)g_device_groups.groups->data)[group & k_record_pool_index_mask].value = position;
	}
	if (set_group_target && !(group_target < 0.0f || group_target > 1.0f))
	{
		long group = object->position_group_index;
		if (group != NONE)
		{
			if (immediate)
				device_snap_position(device_index, group_target);
			else
				device_group_request_value(group, group_target);
		}
	}
}

// Plays the effects of a projectile hitting the world and always returns true.
// Invalid projectile tags and out-of-range scales suppress the effects.
// @retail 0xa1a80
bool c_projectile_impact_effect_event::apply(long entity_count, long const *entities, long data_size, void const *payload)
{
	s_projectile_impact_payload const *event = (s_projectile_impact_payload const *)payload;
	if (event->definition_index != NONE && cache_tag_get_in_group(_tag_code_projectile, event->definition_index) &&
		!(event->effect_scale < 0.0f || event->effect_scale > 1.0f ||
		event->remaining_target_vitality < 0.0f || event->remaining_target_vitality > 1.0f))
	{
		projectile_play_impact_effects(event->definition_index, event->effect_scale, event->remaining_target_vitality,
			&event->direction, &event->position.xyz, &event->normal, event->material_index, false, NONE, NONE, false);
	}
	return true;
}

// Updates the saved weapon state and returns a mask of the requested fields to send.
// Objective weapons also report their multiplayer flags and slot. The slot identifies the objective
// in the current game mode. For flags and bombs, slots 0 through 7 belong to teams and slot 8 is neutral.
// In Oddball the slot identifies the ball.
// Empty weapons repeat their ammunition update even when the counts and battery use are unchanged.
// @retail 0xa1f70
long c_weapon_type::collect_object_changes(long object_index, long requested_flags, long state_size, long state)
{
	s_simulation_weapon_state *update = (s_simulation_weapon_state *)state;
	long header_offset = (object_index & k_object_pool_index_mask) * (int)sizeof(s_simulation_object_header);
	s_replicated_weapon *object =
		(s_replicated_weapon *)((s_simulation_object_header *)(header_offset + g_object_headers->data))->object;
	long result = c_item_type::collect_object_changes(object_index, requested_flags & k_item_update_mask,
		sizeof(s_simulation_item_state), state);
	dword requested_fields = requested_flags;
	// The weapon tag is read after the item changes.
	s_object_view *updated_object = OBJECT(object_index);
	byte *definition = g_tag_instances[updated_object->definition_index & k_tag_index_mask].bytes;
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
		definition = g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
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

// Reads an item update and returns true if the common fields are valid and the whole read fits.
// Weapons call the item reader out of line before reading their own fields to match the original's code.
__declspec(noinline) bool item_type_read_update(c_object_type_definition *definition, long is_creation, dword *flags, long state, s_bitstream *stream);

// Reads an item update and returns true if the common fields are valid and the whole read fits.
// The optional rest state follows the common object fields.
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

// Reads the common fields and optional rest state and returns true if the common fields are valid and the whole read
// fits.
// @retail 0xa0520
bool c_item_type::read_update(long is_creation, dword *read_flags, long state_size, long state, s_bitstream *stream)
{
	return item_type_read_update(this, is_creation, read_flags, state, stream);
}

// Reads a projectile update and returns true if the common fields are valid and the whole read fits.
// The optional rest state follows the common fields, as for an item.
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

// Reads a device update and returns true if the common fields are valid and the whole read fits.
// The device position and group target follow the common fields. Each is an optional 14-bit fraction.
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

// Reads a weapon update and returns true if the item update and slot are valid and the whole read fits.
// The item update may be followed by weapon flags, an objective slot, round counts and battery use.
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

// Writes an item update and returns true if all presence bits and the reserve fit.
// The common fields leave one extra bit free to say whether the rest state follows.
// A requested field can be omitted even on success.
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

// Writes a projectile update and returns true if all presence bits and reserved_bits fit.
// The common fields leave one extra bit free to say whether the rest state follows.
// A requested field can be omitted even on success.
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

// Writes a device update and returns true if all presence bits and reserved_bits fit.
// The device position and group target follow the common fields. Each has its own presence bit,
// so they can be sent independently. A requested field can be omitted even on success.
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

// Reads an item's common creation fields and returns true if they are valid and the read fits.
// @retail 0xa4170
bool c_item_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = simulation_object_read_creation(info, stream, this);
	if (stream->bit_position <= (stream->size_in_bytes << k_bits_per_byte_shift) && valid)
		return true;
	return false;
}

// Reads a weapon's common creation fields and returns true if they are valid and the read fits.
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

// Writes an item update and returns true if all presence bits fit with reserved_bits left free for the rest of the
// packet. A requested field can be omitted even on success.
// @retail 0xa04f0
bool c_item_type::write_update(long is_creation, long requested_flags, dword *written_flags,
	long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	return item_type_write_update(this, is_creation, requested_flags, written_flags,
		state, (s_bitstream *)output_stream, reserved_bits);
}

// Writes a weapon update and returns true if all presence bits and reserved_bits fit.
// The multiplayer flags, objective slot and ammunition follow the item's fields. Each has its own presence bit,
// so each can be sent alone. The two round counts and battery use travel together.
// A requested field can be omitted even on success.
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

// Applies a received update to an item: the rest state first, then the common fields.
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

// Applies a received update to a projectile: the common fields first, then the rest state.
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

// Returns true if two weapon states agree on motion, scale, vitality and battery use at transmission precision.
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

// Applies a received update to a device: the common fields, then its position and any new group target.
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

// Returns true if motion, scale, vitality, device position and group value agree at transmission precision.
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

// Applies a received update to a weapon: the item's fields, then the objective state, then the ammunition.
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
				// The slot is read as a word, in which NONE is 0xffff.
				if (new_slot != k_unsigned_objective_slot_none)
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

// Reads a projectile's creation data and returns true if the common data and firing player are valid and the read fits.
// The optional firing player (0 to 15) and target entity follow the common data.
// A target may include a guidance marker index. The tracer and speed override flags always follow.
// @retail 0xa1120
bool c_projectile_type::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool valid = (unsigned char)simulation_object_read_creation(info, stream, this) != 0;
	s_projectile_creation_fields *fields = &((s_projectile_creation_data *)info)->projectile;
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

// Builds the initial device state and returns true if the definition is an object tag.
// Both device positions start at zero.
// @retail 0xa3db0
bool c_device_type::initialize_state(long data_size, long info, long state_size, s_entity_data *state)
{
	memset(state, 0, sizeof(s_simulation_device_state));
	bool result = false;
	if (simulation_object_build_initial_state((s_entity_info *)info, (s_simulation_object_state *)state, this))
		result = true;
	return result;
}

// Builds the initial item state and returns true if the definition is an object tag.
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

// Builds the initial weapon state and returns true if the definition is an object tag.
// Clears the item state separately after clearing the whole weapon state.
// On success the weapon starts with no objective slot.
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

// Writes the creation data of an item, which has only the common fields.
// @retail 0xa2380
void c_item_type::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
}

// Writes the creation data of a projectile: the common fields, the optional firing player and target entity, and the
// guidance marker if the target has one. The tracer and speed override bits always follow.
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

// Creates an item from its scenario placement or from the creation data and state, and clears the flags of the fields that
// it used. Returns the object index or NONE. A scenario placement can lose its old replicated object even on failure.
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

// Creates a device and applies the position and group target immediately. Clears their flags so that the move is not
// repeated. Returns the object index or NONE. A scenario placement can lose its old replicated object even on failure.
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
		// This is OBJECT(index)->map_item_index. The store through a byte pointer stands to match the original's code.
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

// Creates a projectile from the received data and returns its object index or NONE.
// A known firing player supplies the owner, unit and team. If the target entity has no local object,
// the projectile is still created without that target. Creation from a scenario placement fails for
// projectile definitions.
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
		long header_offset = (projectile_index & k_object_pool_index_mask) * (int)sizeof(s_simulation_object_header);
		s_object_view *object = ((s_simulation_object_header *)(g_object_headers->data + header_offset))->object;
		// This is object->map_item_index. The store through a byte pointer stands to match the original's code.
		((byte *)object)[offsetof(s_object_view, map_item_index)] = info->map_item_index;
		if (fields->projectile.has_speed_override)
		{
			object = ((s_simulation_object_header *)(g_object_headers->data + header_offset))->object;
			dword_flag_set(&((s_projectile *)object)->projectile.flags, _projectile_speed_override_bit, true);
		}
		// The target needs a local object. projectile_get_target_point uses the marker index
		// to select a target on its model, or the body marker for NONE.
		long target_entity = fields->projectile.target_entity_index;
		if (target_entity != NONE)
		{
			s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
			s_simulation_entity *entity = simulation_entity_try_get(&world->distribution->table, target_entity);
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
			object = ((s_simulation_object_header *)(g_object_headers->data + header_offset))->object;
			dword_flag_set(&((s_projectile *)object)->projectile.flags, _projectile_tracer_bit, false);
		}
	}
	return projectile_index;
}

// Creates a weapon through the item creation routine, passing the item sizes.
// Returns the object index or NONE. A scenario placement can lose its old replicated object even on failure.
// @retail 0xa2120
long c_weapon_type::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	return c_item_type::place_object(sizeof(s_item_creation_data),
		info, flags, sizeof(s_simulation_item_state), state);
}
