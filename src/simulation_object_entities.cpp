// @flags /O2 /arch:SSE /Gr
/* How objects are created, updated and removed over the network: the methods of the common base of the
   entity types and those of turrets, generic objects, items, projectiles, weapons and devices. Most of the
   events of projectile impacts are here too. What the numbered methods do is explained in
   unit_player_and_surface_entities.h. */

#include "simulation_types.h"
#include "tag_groups.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "projectile_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_objects.h"
#include "item_and_device_entities.h"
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
#include "object_baked_lighting.h"

c_turret_entity_definition g_simulation_entity_turret;

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xFFFF])
#define OBJECT(index) (OBJECT_HEADER(index)->object)

__declspec(noinline) void object_detach_simulation_entity(long object_index);
// @retail 0x9f9d0
long c_turret_entity_definition::v0()
{
	return _simulation_entity_turret;
}

// @retail 0xa3980
const char *c_turret_entity_definition::v1()
{
	return "turret";
}

// @retail 0xa06a0
long c_object_type_definition::v2()
{
	return 0x90;
}

// @retail 0x9fce0
long c_object_type_definition::v3()
{
	return 0x14;
}

// @retail 0xa0250
long c_object_type_definition::v4()
{
	return 0xa;
}

// @retail 0x9a9f0
long c_object_type_definition::v5()
{
	return 0x3f;
}

// @retail 0xa59d0
bool c_object_type_definition::v6(s_simulation_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		result = v28(entity->object_index);
	}
	return result;
}

// @retail 0xa5bb0
bool c_object_type_definition::v7(s_simulation_entity *entity)
{
	if (entity->object_index != NONE && entity->has_game_entity)
	{
		return true;
	}
	return false;
}

// @retail 0xa5750
bool c_object_type_definition::v8(long a, long b)
{
	return true;
}

// @retail 0xa3b10
void c_turret_entity_definition::v9(long a, long b, long *size)
{
	*size = 0x74;
}

// Writes the relevance of the creation as text. It is -1 for a type whose weight is fixed in
// g_network_configuration.creation_weights. The other types do the same.
// @retail 0xa3b20
void c_turret_entity_definition::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
	{
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	}
	string_format_bounded(buffer, size, "turret creation: relevance=%5.3f", relevance);
}

// @retail 0xa0ab0
void c_object_type_definition::v11(long a, long b, long c)
{
	((s_object_update_flags const *)b)->object_minimum_update_bits((long *)c, this);
}

// A bit after the common creation data tells whether the mount's entity identifier follows.
// @retail 0xa3b90
void c_turret_entity_definition::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	if (stream->size_in_bytes * 8 - stream->bit_position >= 1 && info->identifier != NONE)
	{
		stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
	}
	stream->bit_position++;
	if (info->identifier != NONE)
	{
		simulation_write_entity_identifier(info->identifier, stream);
	}
}

// Rebuilds the mount's identifier from a 10-bit index and a 4-bit salt. NONE means no mount was sent.
// @retail 0xa3c00
bool c_turret_entity_definition::v13(long a, s_entity_info *info, s_bitstream *stream)
{
	bool valid = simulation_object_read_creation(info, stream, this);
	if (bitstream_read_flag(stream))
	{
		long index = bitstream_read_number(stream, 10);
		info->identifier = ((byte)bitstream_read_number(stream, 4) << 28) | index;
	}
	else
	{
		info->identifier = NONE;
	}
	if (stream->bit_position <= stream->size_in_bytes * 8 && valid)
    {
        return true;
    }
    return false;
}

// Returns false if the ten presence bits and the reserved bits do not fit. Individual fields may be
// omitted for lack of space even on success.
// @retail 0xa3cd0
bool c_object_type_definition::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	bool result = false;
	if (simulation_object_write_update(is_creation, requested_flags & 0x3ff, written_flags, state, output_stream, v33(), reserved_bits))
	{
		result = true;
	}
	return result;
}

// @retail 0xa0960
bool c_object_type_definition::v15(long a, long b, long c, long d, s_bitstream *stream)
{
	if (simulation_object_read_update(b, d, stream, this) && stream->bit_position <= stream->size_in_bytes * 8)
	{
		return true;
	}
	return false;
}

// @retail 0xa3d10
bool c_object_type_definition::v16(long a, long b, long c)
{
	return simulation_object_states_match(a, b, this);
}

// @retail 0xa4870
bool c_object_type_definition::v17(long a, long b, long c)
{
	return true;
}

// @retail 0xa59f0
void c_object_type_definition::v18(s_simulation_entity *entity, long b, s_entity_state *state)
{
	v26(entity->object_index, b, state);
}

// @retail 0xa07b0
bool c_object_type_definition::v19(long a, long b, long c, s_entity_data *data)
{
	bool result = false;
	memset(data, 0, sizeof(s_entity_data));
	if (simulation_object_build_initial_state((s_entity_info const *)b, (s_z_initial_state *)data, this))
	{
		result = true;
	}
	return result;
}

// For an existing object, replaces the mask at index with the fields v27 selects for transmission.
// Vehicles use only the ten common object flags. Weapons can report unchanged ammunition and battery use.
// @retail 0xa5a00
bool c_object_type_definition::v20(s_simulation_entity *entity, long *index, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		long value = *index;
		if (OBJECT(entity->object_index)->type == _object_kind_vehicle)
		{
			value &= 0x3ff;
		}
		*index = v27(entity->object_index, value, c, d);
		result = true;
	}
	return result;
}

// Gives the object the entity's new identifier. All identifiers get their next salt at the same time (see
// c_simulation_entity_database::advance_identifiers), so that of the entity it is mounted on is moved to its next salt too.
// @retail 0xa3c70
void c_turret_entity_definition::v21(s_simulation_entity *entity)
{
	s_entity_info *info = entity->object_creation_data;
	if (entity->object_index != NONE)
	{
		OBJECT(entity->object_index)->network_entity_index = entity->identifier;
	}
	if (info->identifier != NONE)
	{
		long identifier = info->identifier;
		byte salt = (byte)(((long)((dword)identifier >> 28) + 1) % 16);
		info->identifier = (salt << 28) | (identifier & 0x3ff);
	}
}

// Creates or finds the object of an entity and links the two. v29 clears the flags of the parts of the state
// that it has used, and the rest is applied as an update.
// @retail 0xa5a60
bool c_object_type_definition::v22(s_simulation_entity *entity, long b, s_entity_info *info, long d, long e, long f)
{
    long value = d;
    bool result = false;
    entity->object_index = v29(b, info, &value, e, f);
    if (entity->object_index != NONE)
    {
        // Flag 0x10 marks an object that is being deleted. The volatile read matches the original's code.
        if (!(((s_object_header *)((s_record_pool volatile *)g_object_headers)->data)[entity->object_index & 0xFFFF].flags & 0x10))
        {
            extern void object_attach_simulation_entity(long object_index, long value);
            object_attach_simulation_entity(entity->object_index, entity->identifier);
            result = true;
            if (value)
            {
                v31(entity->object_index, value, e, f);
            }
        }
        else
        {
            entity->object_index = NONE;
        }
    }
    return result;
}

// @retail 0xa5b10
bool c_object_type_definition::v23(s_simulation_entity *entity, long b, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		v31(entity->object_index, b, c, d);
		result = true;
	}
	return result;
}

// Deletes the object of an entity, unless v30 keeps it.
// @retail 0xa5b40
bool c_object_type_definition::v24(s_simulation_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		if (!v30(entity->object_index))
		{
			object_detach_simulation_entity(entity->object_index);
			object_request_deletion(entity->object_index);
		}
		entity->object_index = NONE;
		result = true;
	}
	return result;
}

// @retail 0xa5b80
bool c_object_type_definition::v25(s_simulation_entity *entity)
{
	long index = entity->object_index;
	bool result = false;
	if (index != NONE)
	{
		// The volatile read matches the original's code.
		result = v32(*(long volatile *)&entity->object_index);
	}
	return result;
}

// The turret is described by the entity of the object it is mounted on, if this machine made that entity.
// @retail 0xa3990
void c_turret_entity_definition::v26(long index, long b, s_entity_state *state)
{
	s_object_view *object = OBJECT(index);
	memset(state, 0, sizeof(*state));
	s_object_view *current = OBJECT(index);
	state->definition_index = current->definition_index;
	state->placement_index = current->scenario_placement_index;
	state->map_item_index = current->map_item_index;
	state->emblem_settings = current->emblem_settings;
	state->variant_or_parent_index = simulation_object_get_owned_entity(object->parent_index);
}

// @retail 0xa3a00
long c_object_type_definition::v27(long a, long b, long c, long d)
{
	return simulation_object_collect_changes(a, b & 0x3ff, d, this);
}

// For a machine without observers, the base type excludes only dead objects created during play.
// @retail 0xa09b0
bool c_object_type_definition::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->placement_source != 2 || !TEST_FIELD_BIT(object->body_depleted))
	{
		result = true;
	}
	return result;
}

// Finds the turret among the children of the object it is mounted on: the first one with the right
// definition and without an entity.
// @retail 0xa3a20
long c_turret_entity_definition::v29(long a, s_entity_info *info, long *c, long d, long e)
{
	long result = NONE;
	long found = simulation_entity_get_object(info->identifier);
	if (found != NONE)
	{
		long child = OBJECT(found)->first_child;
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
bool c_turret_entity_definition::v30(long index)
{
	bool result = false;
	s_object_view *object = OBJECT(index);
	long field14 = object->parent_index;
	if (field14 != NONE)
	{
		object_dispatch_detach_simulation_entity(index);
		object->network_entity_index = NONE;
		object->smoothing_flags = 0;
		result = true;
	}
	return result;
}

// Applies the common parts of an update.
// @retail 0xa3ae0
void c_object_type_definition::v31(long a, long b, long c, long d)
{
	long index = b & 0x3ff;
	if (index)
	{
		simulation_object_state_take_over(this, index, a, d);
	}
}

// @retail 0x9bed0
bool c_object_type_definition::v33()
{
	return false;
}

// @retail 0xa0410
bool c_object_type_definition::v34(long a, s_entity_data *source, long *block)
{
	memcpy(block, source->block, sizeof(source->block));
	return true;
}

// @retail 0x9dcd0
void c_object_type_definition::v35(long a, s_entity_data *data, long *block)
{
	memcpy(data->block, block, sizeof(data->block));
}

#include "item_and_device_entities.h"

/* Objects without a type of their own: crates, and scenery whose model has damage regions or joints. The
   creation data and the state are those of the base. */
class c_generic_type : public c_object_type_definition
{
public:
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual bool v28(long index);
	virtual long v0() { return _simulation_entity_generic; }
	virtual void v36(long a, long b, long c, long d) {}
};
c_generic_type g_simulation_entity_generic;

// @retail 0xa0690
const char *c_generic_type::v1()
{
	return "generic";
}

// For a machine without observers, generic objects with placement_source 2 qualify only if they are
// live vehicles. All other placement sources qualify.
// @retail 0xa06b0
bool c_generic_type::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->placement_source != 2 || (((1 << object->type) & k_object_vehicle_flag) && !TEST_FIELD_BIT(object->body_depleted)))
		result = true;
	return result;
}

// @retail 0xa0440
void c_item_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "item creation: relevance=%5.3f", relevance);
}

// @retail 0xa0890
void c_generic_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "generic creation: relevance=%5.3f", relevance);
}

// @retail 0xa0ee0
void c_projectile_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "projectile creation: relevance=%5.3f", relevance);
}

// @retail 0xa2310
void c_weapon_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "weapon creation: relevance=%5.3f", relevance);
}

// @retail 0xa40a0
void c_device_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "device creation: relevance=%5.3f", relevance);
}

/* What the types add to the common state of an object, from +0x90 on, with the update flags of each part:
   items, projectiles, weapons   +0x90 whether it is at rest (0x400)
   devices                       +0x90 the position (0x400), +0x94 the value of the position group (0x800)
   weapons                       +0x94 four flags (0x800), +0x96 the team or place of an objective, or NONE
                                 (0x1000), +0x98 the loaded rounds, +0x9a the rounds in reserve and +0x9c the
                                 battery use (0x2000)
   The flags below 0x400 are those of s_object_state in simulation_object_changes.cpp. */

// Checks the requested item fields and adds bit 10 if the physics rest state changed.
// @retail 0xa02e0
long c_item_type::v27(long a, long b, long c, long d)
{
 s_simulation_item_state *update = (s_simulation_item_state *)d;
 byte *object = (byte *)OBJECT(a);
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != update->at_rest)
  {
   update->at_rest = flag;
   result |= 0x400;
  }
 }
 return result;
}

// Like an item, a projectile reports a change in its rest state under bit 10.
// @retail 0xa0be0
long c_projectile_type::v27(long a, long b, long c, long d)
{
 s_simulation_item_state *update = (s_simulation_item_state *)d;
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  byte *object = (byte *)OBJECT(a);
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != update->at_rest)
  {
   update->at_rest = flag;
   result |= 0x400;
  }
 }
 return result;
}

class c_replication_entity_channel;
__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle);

// A projectile with a target waits until the other machine knows the entity of the target.
// @retail 0xa0e50
bool c_projectile_type::v8(long a, long b)
{
 bool result = true;
 s_projectile_state const *state = (s_projectile_state const *)((s_simulation_entity *)a)->data;
 if (state->projectile.target_entity_index != NONE)
 {
  byte *table = *(byte **)(*(long *)(*(long *)b + 4) + 8);
  if (!replication_entity_is_known_to_peer((c_replication_entity_channel *)(table + 0x30), state->projectile.target_entity_index)) result = false;
 }
 return result;
}

// Adds the device's position (+0x140) and the value of its position group (index at +0x13c), if it has one.
// @retail 0xa3df0
long c_device_type::v27(long a, long b, long c, long d)
{
 s_simulation_device_state *update = (s_simulation_device_state *)d;
 byte *object = (byte *)OBJECT(a);
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if ((b & 0x400) && update->position_value != *(real *)(object + 0x140))
 {
  update->position_value = *(real *)(object + 0x140);
  result |= 0x400;
 }
 if (b & 0x800)
 {
  long index = *(long const *)(object + 0x13c);
  if (index != NONE)
  {
   byte *entry = g_device_groups.groups->data + (index & 0xffff) * 12;
   if (update->group_position != *(real *)(entry + 4))
   {
    update->group_position = *(real *)(entry + 4);
    result |= 0x800;
   }
  }
 }
 return result;
}

#include "bitstream_vectors.h"
#include "slot_handler.h"

/* A projectile that hits something. object_name is the projectile's definition, and the scales of its
   effects are 0 to 1. has_stopped and node_index, the node that was hit, are only used when it hits an
   object. */
struct s_z_impact_payload
{
 long object_name;
 real scale_a;
 real scale_b;
 vector3f direction;
 vector3f position;
 vector3f normal;
 word material_index;
 byte unknown32[2];
 bool has_stopped;
 dword node_index;
};

// Writes a scale of 0 to 1 in 7 bits.
PRIVATE inline void z_write_impact_scale(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 126.0f), 7);
}

// Reads a scale back; 0 and 1 come out exact.
PRIVATE inline real z_read_impact_scale(s_bitstream *stream)
{
 long value = bitstream_read_number(stream, 7);
 real result;
 if (value == 0) result = 0.0f;
 else if (value >= 126) result = 1.0f;
 else result = ((126 - value) * 0.0f + value * 1.0f) * (1.0f / 126.0f);
 return result;
}

/* The scenario keeps a sorted list of definitions that a message can name. */
struct s_z_impact_scenario
{
 byte unknown000[0x3d8];
 long count;
 long *names;
};

// Reads a definition that scenario_object_name_encode wrote: its place in the scenario's list plus one, in 9
// bits. The result is NONE for 0 and for a place that the list does not have.
PRIVATE __forceinline long z_impact_read_name(s_bitstream *stream)
{
 long result = NONE;
 long index = bitstream_read_number(stream, 9) - 1;
 if (index != NONE)
 {
  s_z_impact_scenario *scenario = (s_z_impact_scenario *)g_scenario;
  result = NONE;
  if (scenario && scenario->count > 0)
   if ((index < 0 ? 0 : (index > scenario->count - 1 ? scenario->count - 1 : index)) == index)
    result = scenario->names[index];
 }
 return result;
}

// @retail 0xa18c0
void c_projectile_impact_effect_event::v9(long a, void const *data, s_bitstream *stream)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 scenario_object_name_encode(event->object_name, stream);
 z_write_impact_scale(stream, event->scale_a);
 z_write_impact_scale(stream, event->scale_b);
 bitstream_write_direction(stream, &event->direction);
 simulation_write_position(stream, (real const *)&event->position, 12, true);
 bitstream_write_direction(stream, &event->normal);
 bitstream_write_buffer(stream, &event->material_index, 16);
}

// @retail 0xa1ba0
void c_projectile_object_impact_effect_event::v9(long a, void const *data, s_bitstream *stream)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 scenario_object_name_encode(event->object_name, stream);
 z_write_impact_scale(stream, event->scale_a);
 z_write_impact_scale(stream, event->scale_b);
 bitstream_write_direction(stream, &event->direction);
 simulation_write_position(stream, (real const *)&event->position, 12, true);
 bitstream_write_direction(stream, &event->normal);
 bitstream_write_buffer(stream, &event->material_index, 16);
 stream_write_checked(stream, event->node_index, 8);
 stream_write_bit(stream, event->has_stopped);
}

// @retail 0xa1960
bool c_projectile_impact_effect_event::v10(long a, void *data, s_bitstream *stream)
{
 s_z_impact_payload *event = (s_z_impact_payload *)data;
 event->object_name = z_impact_read_name(stream);
 event->scale_a = z_read_impact_scale(stream);
 event->scale_b = z_read_impact_scale(stream);
 long packed_direction_1 = bitstream_read_number(stream, 17);
 direction_unpack_unit_vector(packed_direction_1, &event->direction);
 simulation_read_position(stream, (real *)&event->position, 12);
 long packed_direction_2 = bitstream_read_number(stream, 17);
 direction_unpack_unit_vector(packed_direction_2, &event->normal);
 bitstream_read_buffer(stream, &event->material_index, 16);
 return true;
}

// Reads the common fields of an impact, then the node and whether the projectile has stopped.
// @retail 0xa1cc0
bool c_projectile_object_impact_effect_event::v10(long a, void *data, s_bitstream *stream)
{
 s_z_impact_payload *event = (s_z_impact_payload *)data;
 event->object_name = z_impact_read_name(stream);
 event->scale_a = z_read_impact_scale(stream);
 event->scale_b = z_read_impact_scale(stream);
 long packed_direction_3 = bitstream_read_number(stream, 17);
 direction_unpack_unit_vector(packed_direction_3, &event->direction);
 simulation_read_position(stream, (real *)&event->position, 12);
 long packed_direction_4 = bitstream_read_number(stream, 17);
 direction_unpack_unit_vector(packed_direction_4, &event->normal);
 bitstream_read_buffer(stream, &event->material_index, 16);
 event->node_index = bitstream_read_number(stream, 8);
 event->has_stopped = bitstream_read_flag(stream);
 return true;
}

// Position stops the device and sets both its position and its position group value. The power argument
// requests a target for that same group. The group can reject a request unless immediate is set, in which
// case all devices in the group snap to the target. Each value is optional and must be in the range 0 to 1.
// @retail 0xa3fd0
void device_apply_network_values(long index, bool immediate, bool set_position, real position, bool set_power, real power)
{
 byte *object = (byte *)OBJECT(index);
 if (set_position && !(position < 0.0f || position > 1.0f))
 {
  *(real *)(object + 0x140) = position;
  *(real *)(object + 0x144) = 0.0f;
  device_mark_moved(index);
  long group = *(long *)(object + 0x13c);
  if (group != NONE)
   *(real *)(g_device_groups.groups->data + (group & 0xffff) * 12 + 4) = position;
 }
 if (set_power && !(power < 0.0f || power > 1.0f))
 {
  long group = *(long *)(object + 0x13c);
  if (group != NONE)
  {
   if (immediate)
    device_snap_position(index, power);
   else
    device_group_request_value(group, power);
  }
 }
}

// Plays the effects of a projectile that hits the world. An event with a definition that is not a projectile
// (group tag 0x70726f6a) or a scale outside 0 to 1 is ignored. Always returns true.
// @retail 0xa1a80
bool c_projectile_impact_effect_event::v11(long a, long const *entities, long c, void const *data)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 if (event->object_name != NONE && cache_tag_get_in_group(_tag_code_projectile, event->object_name) &&
  !(event->scale_a < 0.0f || event->scale_a > 1.0f || event->scale_b < 0.0f || event->scale_b > 1.0f))
 {
  projectile_play_impact_effects(event->object_name, event->scale_a, event->scale_b, &event->direction,
   (point3f const *)&event->position, &event->normal, event->material_index, false, NONE, NONE, false);
 }
 return true;
}

// Only objective weapons (nonzero kind at +0x290) report bits 8 to 11 at +0x16c and the objective slot.
// When 0x2000 is requested, battery use of at least 1 forces an update even if nothing changed. So does an
// empty first magazine with positive capacity and no reserve.
// @retail 0xa1f70
long c_weapon_type::v27(long a, long b, long c, long d)
{
 s_simulation_weapon_state *update = (s_simulation_weapon_state *)d;
 long object_offset = (a & 0xffff) * 12;
 s_object_common_datum *object = (s_object_common_datum *)(*(byte **)(object_offset + g_object_headers->data + 8));
 long result = ((c_item_type *)this)->c_item_type::v27(a, b & 0x7ff, 0x94, d);
 dword requested = b;
 s_object_view *updated_object = OBJECT(a);
 byte *definition = g_tag_instances[updated_object->definition_index & 0xffff].bytes;
 if (*(short *)(definition + 0x290))
 {
  if (requested & 0x800)
  {
   dword source_flags = *(word *)((byte *)object + 0x16c);
   byte flags = (byte)((source_flags >> 8) & 1);
   if (source_flags & 0x200) flags |= 2; else flags &= ~2;
   if (source_flags & 0x400) flags |= 4; else flags &= ~4;
   if (source_flags & 0x800) flags |= 8; else flags &= ~8;
   if (update->weapon_flags != flags)
   {
    *(byte *)(d + 0x94) = flags;
    result |= 0x800;
   }
  }
  if ((requested & 0x1000) && update->objective_slot != *(short *)((byte *)object + 0x17e))
  {
   update->objective_slot = *(short *)((byte *)object + 0x17e);
   result |= 0x1000;
  }
 }
 if (requested & 0x2000)
 {
  definition = g_tag_instances[object->definition_index & 0xffff].bytes;
  bool changed = false;
  bool force = !weapon_has_ammunition(a);
  if (update->battery_used_fraction != *(real *)((byte *)object + 0x184) || force)
  {
   update->battery_used_fraction = *(real *)((byte *)object + 0x184);
   result |= 0x2000;
   changed = true;
  }
  if (*(long *)(definition + 0x2c0) > 0 &&
   (update->loaded_round_count != *(short *)((byte *)object + 0x22c) ||
    update->reserve_round_count != *(short *)((byte *)object + 0x22a) || changed || force))
  {
   update->battery_used_fraction = *(real *)((byte *)object + 0x184);
   update->loaded_round_count = *(short *)((byte *)object + 0x22c);
   update->reserve_round_count = *(short *)((byte *)object + 0x22a);
   result |= 0x2000;
  }
 }
 return result;
}

// Declared this way to match the original's code.
__declspec(noinline) bool item_type_read_update(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream);

// Reads the update of an item: the common parts of an object, then whether it is at rest. a is not used.
// @retail 0xa0640
bool item_type_read_update(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream)
{
 s_simulation_item_state *update = (s_simulation_item_state *)state;
 long const *a_reference = &a;
 (void)*a_reference;
 bool result = simulation_object_read_update((long)flags, state, stream, definition);
 if (bitstream_read_flag(stream))
 {
  update->at_rest = bitstream_read_flag(stream);
  *flags |= 0x400;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// @retail 0xa0520
bool c_item_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 return item_type_read_update(this, a, (long *)b, d, stream);
}

// @retail 0xa1350
bool c_projectile_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 s_simulation_item_state *update = (s_simulation_item_state *)d;
 bool result = simulation_object_read_update(b, d, stream, this);
 if (bitstream_read_flag(stream))
 {
  update->at_rest = bitstream_read_flag(stream);
  *(long *)b |= 0x400;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// Reads a fraction of 0 to 1, for which maximum stands for 1. The ends come out exact.
PRIVATE inline real z_read_object_fraction(s_bitstream *stream, long bits, long maximum)
{
 long value = bitstream_read_number(stream, bits);
 real result;
 if (!value) result = 0.0f;
 else if (value >= maximum) result = 1.0f;
 else result = ((maximum - value) * 0.0f + value * 1.0f) * (1.0f / maximum);
 return result;
}

// Reads the device position and group target independently as 14-bit fractions after the common fields.
// @retail 0xa4320
bool c_device_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 s_simulation_device_state *update = (s_simulation_device_state *)d;
 bool result = simulation_object_read_update(b, d, stream, this);
 if (bitstream_read_flag(stream))
 {
  update->position_value = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x400;
 }
 if (bitstream_read_flag(stream))
 {
  update->group_position = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x800;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// Reads the item update and any weapon flags, objective slot, round counts and battery use that follow.
// The slot is sent as its value plus one and must decode to NONE or 0 to 8.
// @retail 0xa26d0
bool c_weapon_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 s_simulation_weapon_state *update = (s_simulation_weapon_state *)d;
 bool result = item_type_read_update(this, a, (long *)b, d, stream) != false;
 if (bitstream_read_flag(stream))
 {
  update->weapon_flags = (byte)bitstream_read_number(stream, 4);
  *(long *)b |= 0x800;
 }
 if (bitstream_read_flag(stream))
 {
  update->objective_slot = (short)(bitstream_read_number(stream, 5) - 1);
  *(long *)b |= 0x1000;
  if (update->objective_slot != NONE)
   result = result && update->objective_slot >= 0 && update->objective_slot < 9;
 }
 if (bitstream_read_flag(stream))
 {
  update->unsigned_loaded_round_count = (word)bitstream_read_number(stream, 8);
  update->unsigned_reserve_round_count = (word)bitstream_read_number(stream, 11);
  update->battery_used_fraction = z_read_object_fraction(stream, 7, 126);
  *(long *)b |= 0x2000;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

#include "flags_writer.h"

// Writes the update of an item: the common parts of an object, then whether it is at rest. The common parts
// leave one bit more than reserve free, for the bit that tells whether the last part follows.
// @retail 0xa0540
bool item_type_write_update(c_object_type_definition *definition, long a, long requested, long *written, long state, s_bitstream *stream, long reserve)
{
 s_simulation_item_state const *update = (s_simulation_item_state const *)state;
 bool result = false;
 long const *reserve_reference = &reserve;
 long total_reserve = reserve + 1;
 if (simulation_object_write_update(a, requested & 0x3ff, (long)written, state, (long)stream, definition->v33(), total_reserve))
 {
  s_flags_writer writer;
  flags_writer_initialize(&writer, stream, 10, 1, requested & 0x400, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "at-rest-exists"))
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
bool c_projectile_type::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
 s_simulation_item_state const *update = (s_simulation_item_state const *)state;
 bool result = false;
 long const *reserve_reference = &reserved_bits;
 long reserve = reserved_bits + 1;
 if (simulation_object_write_update(is_creation, requested_flags & 0x3ff, written_flags, state, output_stream, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)output_stream;
  flags_writer_initialize(&writer, stream, 10, 1, requested_flags & 0x400, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "at-rest-exists"))
    bitstream_write_flag(stream, update->at_rest);
   flags_writer_end(&writer);
   *(long *)written_flags |= writer.written;
   result = true;
  }
 }
 return result;
}

// Writes a fraction of 0 to 1 in 14 bits.
PRIVATE inline void z_write_device_fraction(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 16383.0f), 14);
}

// Reserves two presence bits so the device position and group target can be sent independently.
// @retail 0xa41b0
bool c_device_type::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
 s_simulation_device_state const *update = (s_simulation_device_state const *)state;
 bool result = false;
 long const *reserve_reference = &reserved_bits;
 long reserve = reserved_bits + 2;
 if (simulation_object_write_update(is_creation, requested_flags & 0x3ff, written_flags, state, output_stream, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)output_stream;
  flags_writer_initialize(&writer, stream, 10, 2, requested_flags & 0xc00, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "position-exists"))
    z_write_device_fraction(stream, update->position_value);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 11, "position-group-position-exists"))
    z_write_device_fraction(stream, update->group_position);
   flags_writer_end(&writer);
   *(long *)written_flags |= writer.written;
   result = true;
  }
 }
 return result;
}

// @retail 0xa4170
bool c_item_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
 bool valid = simulation_object_read_creation(info, stream, this);
 if (stream->bit_position <= (stream->size_in_bytes << 3) && valid)
  return true;
 return false;
}

// The stream is tested twice to match the original's code.
// @retail 0xa23a0
bool c_weapon_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
 bool valid = simulation_object_read_creation(info, stream, this);
 valid = stream->bit_position <= (stream->size_in_bytes << 3) && valid;
 if (stream->bit_position <= (stream->size_in_bytes << 3) && valid)
  return true;
 return false;
}

// @retail 0xa04f0
bool c_item_type::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
 return item_type_write_update(this, is_creation, requested_flags, (long *)written_flags, state, (s_bitstream *)output_stream, reserved_bits);
}

// Writes a fraction of 0 to 1 in 7 bits.
PRIVATE inline void z_write_weapon_fraction(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 126.0f), 7);
}

// Reserves three presence bits after the item update. The two round counts and battery use travel together.
// @retail 0xa2470
bool c_weapon_type::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
 s_simulation_weapon_state const *update = (s_simulation_weapon_state const *)state;
 bool result = false;
 long const *reserve_reference = &reserved_bits;
 long reserve = reserved_bits + 3;
 s_bitstream *stream = (s_bitstream *)output_stream;
 if (item_type_write_update(this, is_creation, requested_flags & 0x7ff, (long *)written_flags, state, stream, reserve))
 {
  s_flags_writer writer;
  flags_writer_initialize(&writer, stream, 11, 3, requested_flags & 0x3800, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 11, "multiplayer-state-exists"))
    stream_write_checked(stream, update->weapon_flags, 4);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 12, "multiplayer-team-exists"))
    stream_write_checked(stream, update->objective_slot + 1, 5);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 13, "weapon-ammo-exists"))
   {
    stream_write_checked(stream, update->loaded_round_count, 8);
    stream_write_checked(stream, update->reserve_round_count, 11);
    z_write_weapon_fraction(stream, update->battery_used_fraction);
   }
   flags_writer_end(&writer);
   *(long *)written_flags |= writer.written;
   result = true;
  }
 }
 return result;
}

// @retail 0xa03d0
void c_item_type::v31(long a, long b, long c, long d)
{
 s_simulation_item_state const *update = (s_simulation_item_state const *)d;
 if (b & 0x400)
  object_set_physics_at_rest(a, update->at_rest);
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
}

// @retail 0xa0e10
void c_projectile_type::v31(long a, long b, long c, long d)
{
 s_simulation_item_state const *update = (s_simulation_item_state const *)d;
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
 if (b & 0x400)
  object_set_physics_at_rest(a, update->at_rest);
}

// Compares the battery use as well, which must differ by less than one step of 1/126, and clears it.
// @retail 0xa27f0
bool c_weapon_type::v16(long a, long b, long c)
{
 s_simulation_weapon_state *second = (s_simulation_weapon_state *)b;
 bool result = simulation_object_states_match(a, b, this) &&
  fabs(*(real const *)(b + 0x9c) - *(real const *)(a + 0x9c)) < 0.007936508394777775f;
 second->battery_used_fraction = 0.0f;
 *(real *)(a + 0x9c) = 0.0f;
 return result;
}

// @retail 0xa3f70
void c_device_type::v31(long a, long b, long c, long d)
{
 s_simulation_device_state const *update = (s_simulation_device_state const *)d;
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
 if (b & 0xc00)
  device_apply_network_values(a, false, (bool)(((dword)b >> 10) & 1), update->position_value,
   (bool)(((dword)b >> 11) & 1), update->group_position);
}

// Compares the position and the group's value as well, which must differ by less than one step of 1/16383,
// and clears them.
// @retail 0xa4410
bool c_device_type::v16(long a, long b, long c)
{
 s_simulation_device_state *first = (s_simulation_device_state *)a;
 s_simulation_device_state *second = (s_simulation_device_state *)b;
 bool result = simulation_object_states_match(a, b, this) &&
  fabs(second->position_value - first->position_value) < 6.103888154029846e-05f;
 second->position_value = 0.0f;
 first->position_value = 0.0f;
 result = result &&
  fabs(second->group_position - first->group_position) < 6.103888154029846e-05f;
 second->group_position = 0.0f;
 first->group_position = 0.0f;
 return result;
}

/* The two round counts in a weapon update belong to the first magazine. */
struct s_z_weapon_update_object
{
 long definition_index;
 byte unknown004[0x16c - 4];
 word flag0 : 1;
 word is_overheated : 1;
 word has_started_overheat_recovery : 1;
 word flag3 : 1;
 word flag4 : 1;
 word flag5 : 1;
 word is_registered_objective : 1;
 word flag7 : 1;
 word flag8 : 1;
 word flag9 : 1;
 word flag10 : 1;
 word flag11 : 1;
 word flag12 : 1;
 word flag13 : 1;
 word flag14 : 1;
 word flag15 : 1;
 byte unknown16e[0x17e - 0x16e];
 short objective_slot;
 byte unknown180[4];
 long battery_used_fraction;
 byte unknown188[0x22a - 0x188];
 short reserve_round_count;
 short loaded_round_count;
};

// For objective weapons, changing slots removes the old registration. NONE leaves the weapon unregistered.
// An ammunition update always sets battery use, but sets both round counts only if the first magazine exists
// and neither count exceeds its limit.
// @retail 0xa2140
void c_weapon_type::v31(long a, long b, long c, long d)
{
 s_simulation_weapon_state const *update = (s_simulation_weapon_state const *)d;
 s_z_weapon_update_object *object = (s_z_weapon_update_object *)OBJECT(a);
 word mask = b & 0x7ff;
 if (mask)
 {
  if (mask & 0x400)
   object_set_physics_at_rest(a, update->at_rest);
  long low_mask = mask & 0x3ff;
  if (low_mask)
   simulation_object_state_take_over(this, low_mask, a, d);
 }
 long state_mask = b & 0x800;
 if (state_mask || (b & 0x1000))
 {
  byte *tag = *(byte **)((byte *)g_tag_instances + (OBJECT(a)->definition_index & 0xffff) * 16 + 8);
  if (*(short const *)(tag + 0x290))
  {
   if (state_mask)
   {
    if (update->weapon_flags & 1) object->flag8 = true;
    else object->flag8 = false;
    if (update->weapon_flags & 2) object->flag9 = true;
    else object->flag9 = false;
    if (update->weapon_flags & 4) object->flag10 = true;
    else object->flag10 = false;
    if (update->weapon_flags & 8) object->flag11 = true;
    else object->flag11 = false;
   }
   if ((b & 0x1000) && object->objective_slot != update->objective_slot)
   {
    if (TEST_FIELD_BIT(object->is_registered_objective))
     game_engine_unregister_objective(a);
    word value = update->unsigned_objective_slot;
    if (value != 0xffff)
     game_engine_register_objective(a, value);
   }
  }
 }
 if (b & 0x2000)
 {
  byte *tag = *(byte **)((byte *)g_tag_instances + (object->definition_index & 0xffff) * 16 + 8);
  object->battery_used_fraction = update->battery_used_fraction_bits;
  if (*(long const *)(tag + 0x2c0) > 0)
  {
   byte *entry = *(byte **)(tag + 0x2c4);
   short first = update->loaded_round_count;
   short second = update->reserve_round_count;
   if (first <= *(short const *)(entry + 0xa) && second <= *(short const *)(entry + 0xc))
   {
    object->loaded_round_count = first;
    object->reserve_round_count = update->reserve_round_count;
   }
  }
 }
}

// Reads the optional firing player (0 to 15) and target entity after the common creation data.
// A target may include a node index. The tracer and speed override flags always follow.
// @retail 0xa1120
bool c_projectile_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
    bool valid = (unsigned char)simulation_object_read_creation(info, stream, this) != 0;
    s_projectile_creation_fields *fields = (s_projectile_creation_fields *)info->subtype_data;
    if (bitstream_read_flag(stream))
    {
        fields->firing_player_index = bitstream_read_number(stream, 4);
        valid = valid && fields->firing_player_index >= 0 && fields->firing_player_index < 16;
    }
    else
        fields->firing_player_index = NONE;
    if (bitstream_read_flag(stream))
    {
        long index = bitstream_read_number(stream, 10);
        byte salt = (byte)bitstream_read_number(stream, 4);
        fields->target_entity_index = index | ((dword)salt << 28);
        if (bitstream_read_flag(stream))
            fields->target_node_index = bitstream_read_number(stream, 5);
        else
            fields->target_node_index = NONE;
    }
    else
    {
        fields->target_entity_index = NONE;
        fields->target_node_index = NONE;
    }
    fields->is_tracer = bitstream_read_flag(stream);
    fields->has_speed_override = bitstream_read_flag(stream);
    if (valid && stream->bit_position <= (stream->size_in_bytes << 3))
        return true;
    return false;
}

// @retail 0xa3db0
bool c_device_type::v19(long a, long info, long c, s_entity_data *data)
{
    memset(data, 0, 0x98);
    bool result = false;
    if (simulation_object_build_initial_state((s_entity_info *)info, (s_z_initial_state *)data, this)) result = true;
    return result;
}

// @retail 0xa02a0
bool c_item_type::v19(long a, long info, long c, s_entity_data *data)
{
    s_simulation_item_state *update = (s_simulation_item_state *)data;
    memset(data, 0, 0x94);
    bool result = false;
    if (simulation_object_build_initial_state((s_entity_info *)info, (s_z_initial_state *)data, this))
    {
        update->at_rest_byte = 0;
        result = true;
    }
    return result;
}

// The second clear matches the original's code.
// @retail 0xa1f10
bool c_weapon_type::v19(long a, long info, long c, s_entity_data *data)
{
    s_simulation_weapon_state *update = (s_simulation_weapon_state *)data;
    memset(data, 0, 0xa0);
    memset(data, 0, 0x94);
    bool result = false;
    if (simulation_object_build_initial_state((s_entity_info *)info, (s_z_initial_state *)data, this))
    {
        update->at_rest_byte = 0;
        update->weapon_flags = 0;
        update->objective_slot = NONE;
        result = true;
    }
    return result;
}

// @retail 0xa2380
void c_item_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    simulation_object_write_creation(info, stream, this);
}

// Writes the firing player and target when known. Only a target can have a node. The tracer and
// speed override bits always follow.
// @retail 0xa0f50
void c_projectile_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    simulation_object_write_creation(info, stream, this);
    s_projectile_state const *data = (s_projectile_state const *)info;
    stream_write_bit(stream, data->projectile.firing_player_index != NONE);
    long first = data->projectile.firing_player_index;
    if (first != NONE) stream_write_checked(stream, first, 4);
    stream_write_bit(stream, data->projectile.target_entity_index != NONE);
    if (data->projectile.target_entity_index != NONE)
    {
        simulation_write_entity_identifier(data->projectile.target_entity_index, stream);
        stream_write_bit(stream, data->projectile.target_node_index != NONE);
        long third = data->projectile.target_node_index;
        if (third != NONE) stream_write_checked(stream, third, 5);
    }
    stream_write_bit(stream, data->projectile.is_tracer != 0);
    stream_write_bit(stream, data->projectile.has_speed_override != 0);
}

// Creates an item from its placement in the scenario, or without one from the creation data and the state.
// flags loses the parts of the state that were used.
// @retail 0xa0350
long c_item_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    byte creation[0xc4];
    simulation_object_fill_placement(creation, info, flags, state, this);
    long index;
    if (info->placement_index != NONE) index = simulation_object_create_from_scenario(info);
    else index = object_new_from_placement(creation);
    if (index != NONE) ((byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object)[0xaf] = info->map_item_index;
    return index;
}

// Creates the device and applies any supplied position and group target immediately. Clearing their
// flags keeps the later update from requesting the same movement again.
// @retail 0xa3eb0
long c_device_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    s_simulation_device_state const *update = (s_simulation_device_state const *)state;
    byte creation[0xc4];
    simulation_object_fill_placement(creation, info, flags, state, this);
    long index;
    if (info->placement_index != NONE) index = simulation_object_create_from_scenario(info);
    else index = object_new_from_placement(creation);
    if (index != NONE)
    {
        ((byte *)((s_object_header *)g_object_headers->data)[index & 0xffff].object)[0xaf] = info->map_item_index;
        if (*flags & 0xc00)
        {
            device_apply_network_values(index, true, (*flags & 0x400) != 0, update->position_value,
                (*flags & 0x800) != 0, update->group_position);
            *flags &= ~0xc00;
        }
    }
    return index;
}

// For a projectile without a scenario placement, a known firing player supplies the owner, unit and team.
// The projectile gets a target only if the target entity has an object here.
// @retail 0xa0c50
long c_projectile_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    byte creation[0xc4];
    simulation_object_fill_placement(creation, info, flags, state, this);
    s_projectile_state const *fields = (s_projectile_state const *)info;
    if (fields->projectile.firing_player_index != NONE)
    {
        byte *record = datum_get_absolute_inlined(g_player_records, fields->projectile.firing_player_index);
        if (record)
        {
            long player_index = data_datum_index(g_player_records, fields->projectile.firing_player_index);
            *(long *)(creation + 0x60) = *(long *)(record + 0x2c);
            *(long *)(creation + 0x5c) = player_index;
            *(long *)(creation + 0x64) = (signed char)record[0xc0];
            *(long *)(creation + 0x6c) = *(long *)(record + 0x2c);
            *(long *)(creation + 0x68) = player_index;
            *(short *)(creation + 0x70) = (signed char)record[0xc0];
        }
    }
    long index;
    if (info->placement_index != NONE) index = simulation_object_create_from_scenario(info);
    else index = object_new_from_placement(creation);
    if (index != NONE)
    {
        long offset = (index & 0xffff) * 12;
        byte *object = *(byte **)(g_object_headers->data + offset + 8);
        object[0xaf] = info->map_item_index;
        if (fields->projectile.has_speed_override)
        {
            object = *(byte **)(g_object_headers->data + offset + 8);
            dword_flag_set((dword *)(object + 0x12c), 8, true);
        }
        long target = fields->projectile.target_entity_index;
        if (target != NONE)
        {
            s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
            s_simulation_entity *entity = simulation_entity_try_get(&world->database->table, target);
            if (entity && entity->object_index != NONE)
            {
                s_projectile_target request;
                request.object_index = entity->object_index;
                request.node_index = fields->projectile.target_node_index_low;
                projectile_set_target(index, &request);
            }
        }
        if (!fields->projectile.is_tracer)
        {
            object = *(byte **)(g_object_headers->data + offset + 8);
            dword_flag_set((dword *)(object + 0x12c), 1, false);
        }
    }
    return index;
}

// The sizes passed on are those of an item's creation data and state.
// @retail 0xa2120
long c_weapon_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    return ((c_item_type *)this)->c_item_type::v29(0x10, info, flags, 0x94, state);
}
