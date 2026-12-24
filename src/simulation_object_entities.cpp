// @flags /O2 /arch:SSE /Gr
/* SIMULATION_OBJECT_ENTITIES.CPP: the turret simulation entity definition (vtable at
   0x452788) */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_types_21_2.h"
#include "simulation_world_entities.h"
#include <string.h>

c_turret_entity_definition g_simulation_entity_turret;

#define OBJECT_HEADER(index) (&((s_object_header *)g_object_headers->data)[(index) & 0xFFFF])
#define OBJECT(index) (OBJECT_HEADER(index)->object)

void object_dispatch_attach_simulation_entity(long object_index);
void object_dispatch_detach_simulation_entity(long object_index);
__declspec(noinline) void object_detach_simulation_entity(long object_index);
// @retail 0x9f9d0
long c_turret_entity_definition::v0()
{
	return 0xf;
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
bool c_object_type_definition::v6(s_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		result = v28(entity->object_index);
	}
	return result;
}

// @retail 0xa5bb0
bool c_object_type_definition::v7(s_entity *entity)
{
	if (entity->object_index != NONE && entity->has_live_object)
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

// @retail 0xa3cd0
bool c_object_type_definition::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
	bool result = false;
	if (simulation_object_write_update(a1, a2 & 0x3ff, a3, a5, a7, v33(), a8))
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
void c_object_type_definition::v18(s_entity *entity, long b, s_entity_state *state)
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

// @retail 0xa5a00
bool c_object_type_definition::v20(s_entity *entity, long *index, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		long value = *index;
		if (OBJECT(entity->object_index)->type == 1)
		{
			value &= 0x3ff;
		}
		*index = v27(entity->object_index, value, c, d);
		result = true;
	}
	return result;
}

// @retail 0xa3c70
void c_turret_entity_definition::v21(s_entity *entity)
{
	s_entity_info *info = entity->info;
	if (entity->object_index != NONE)
	{
		OBJECT(entity->object_index)->network_entity_index = entity->entity_index;
	}
	if (info->identifier != NONE)
	{
		long identifier = info->identifier;
		byte salt = (byte)(((long)((dword)identifier >> 28) + 1) % 16);
		info->identifier = (salt << 28) | (identifier & 0x3ff);
	}
}
// @retail 0xa5a60
bool c_object_type_definition::v22(s_entity *entity, long b, s_entity_info *info, long d, long e, long f)
{
    long value = d;
    bool result = false;
    entity->object_index = v29(b, info, &value, e, f);
    if (entity->object_index != NONE)
    {
        // Retail reloads the pool's data pointer after the header flag check.
        // This volatile read prevents the compiler from reusing the first load.
        if (!(((s_object_header *)((s_record_pool volatile *)g_object_headers)->data)[entity->object_index & 0xFFFF].flags & 0x10))
        {
            extern void object_attach_simulation_entity(long object_index, long value);
            object_attach_simulation_entity(entity->object_index, entity->entity_index);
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
bool c_object_type_definition::v23(s_entity *entity, long b, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		v31(entity->object_index, b, c, d);
		result = true;
	}
	return result;
}

// @retail 0xa5b40
bool c_object_type_definition::v24(s_entity *entity)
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
bool c_object_type_definition::v25(s_entity *entity)
{
	long index = entity->object_index;
	bool result = false;
	if (index != NONE)
	{
		// Retail reloads the object index for the virtual call.
		result = v32(*(long volatile *)&entity->object_index);
	}
	return result;
}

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

// @retail 0xa09b0
bool c_object_type_definition::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->placement_source != 2 || !TEST_FIELD_BIT(object->is_body_depleted))
	{
		result = true;
	}
	return result;
}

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

#include "object_types_21_2.h"

class c_generic_type : public c_object_type_definition
{
public:
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual bool v28(long index);
	virtual long v0() { return 11; }
	virtual void v36(long a, long b, long c, long d) {}
};
c_generic_type g_simulation_entity_generic;

// @retail 0xa0690
const char *c_generic_type::v1()
{
	return "generic";
}

// @retail 0xa06b0
bool c_generic_type::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->placement_source != 2 || (((1 << object->type) & 2) && !TEST_FIELD_BIT(object->is_body_depleted)))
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


// @retail 0xa02e0
long c_item_type::v27(long a, long b, long c, long d)
{
 byte *object = (byte *)OBJECT(a);
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != *(bool *)(d + 0x90))
  {
   *(bool *)(d + 0x90) = flag;
   result |= 0x400;
  }
 }
 return result;
}

// @retail 0xa0be0
long c_projectile_type::v27(long a, long b, long c, long d)
{
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  byte *object = (byte *)OBJECT(a);
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != *(bool *)(d + 0x90))
  {
   *(bool *)(d + 0x90) = flag;
   result |= 0x400;
  }
 }
 return result;
}

class c_replication_entity_channel;
__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle);

// @retail 0xa0e50
bool c_projectile_type::v8(long a, long b)
{
 bool result = true;
 byte const *state = *(byte const **)(a + 0x14);
 if (*(long const *)(state + 0x14) != NONE)
 {
  byte *table = *(byte **)(*(long *)(*(long *)b + 4) + 8);
  if (!replication_entity_is_known_to_peer((c_replication_entity_channel *)(table + 0x30), *(long const *)(state + 0x14))) result = false;
 }
 return result;
}

/* the device type's part of an object update: the base update, then the power value (bit 10) and the
   value of the power group (bit 11). The base update takes the definition last and never reads it:
   retail stores `this` to a stack slot of its own ahead of each of its five calls */
// @retail 0xa3df0
long c_device_type::v27(long a, long b, long c, long d)
{
 byte *object = (byte *)OBJECT(a);
 long result = simulation_object_collect_changes(a, b & 0x3ff, d, this);
 if ((b & 0x400) && *(real *)(d + 0x90) != *(real *)(object + 0x140))
 {
  *(real *)(d + 0x90) = *(real *)(object + 0x140);
  result |= 0x400;
 }
 if (b & 0x800)
 {
  long index = *(long const *)(object + 0x13c);
  if (index != NONE)
  {
   byte *entry = g_device_groups.groups->data + (index & 0xffff) * 12;
   if (*(real *)(d + 0x94) != *(real *)(entry + 4))
   {
    *(real *)(d + 0x94) = *(real *)(entry + 4);
    result |= 0x800;
   }
  }
 }
 return result;
}

#include "bitstream_vectors.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside);
void simulation_read_position(s_bitstream *stream, real *position, long bits);
void scenario_object_name_encode(long object_name, s_bitstream *stream);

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

PRIVATE inline void z_write_impact_scale(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 126.0f), 7);
}

PRIVATE inline real z_read_impact_scale(s_bitstream *stream)
{
 long value = bitstream_read_number(stream, 7);
 real result;
 if (value == 0) result = 0.0f;
 else if (value >= 126) result = 1.0f;
 else result = ((126 - value) * 0.0f + value * 1.0f) * (1.0f / 126.0f);
 return result;
}

struct s_z_impact_scenario
{
 byte unknown000[0x3d8];
 long count;
 long *names;
};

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

void __stdcall device_mark_moved(long object_index);
void device_snap_position(long device_index, real value);
bool __stdcall device_group_request_value(long group_index, real value);

// Sets the value of a device and of its group, each if asked and within 0 to 1, at once or gradually.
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

__declspec(noinline) void *cache_tag_get_in_group(long group_tag, long tag_index);
void projectile_play_impact_effects(long definition_index, real scale_a, real scale_b, vector3f const *direction,
 point3f const *point, vector3f const *normal, word index, bool attached, long object_index,
 long node_index, bool alternate);

// @retail 0xa1a80
bool c_projectile_impact_effect_event::v11(long a, long const *entities, long c, void const *data)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 if (event->object_name != NONE && cache_tag_get_in_group(0x70726f6a, event->object_name) &&
  !(event->scale_a < 0.0f || event->scale_a > 1.0f || event->scale_b < 0.0f || event->scale_b > 1.0f))
 {
  projectile_play_impact_effects(event->object_name, event->scale_a, event->scale_b, &event->direction,
   (point3f const *)&event->position, &event->normal, event->material_index, false, NONE, NONE, false);
 }
 return true;
}


bool weapon_has_ammunition(long weapon_index);

/* Copies the weapon's flag bits, counters and timer into the update record
   for each requested field that changed, after the item fields. */
// @retail 0xa1f70
long c_weapon_type::v27(long a, long b, long c, long d)
{
 long object_offset = (a & 0xffff) * 12;
 byte *object = *(byte **)(object_offset + g_object_headers->data + 8);
 long result = ((c_item_type *)this)->c_item_type::v27(a, b & 0x7ff, 0x94, d);
 dword requested = b;
 s_object_view *updated_object = OBJECT(a);
 byte *definition = g_tag_instances[updated_object->definition_index & 0xffff].bytes;
 if (*(short *)(definition + 0x290))
 {
  if (requested & 0x800)
  {
   dword source_flags = *(word *)(object + 0x16c);
   byte flags = (byte)((source_flags >> 8) & 1);
   if (source_flags & 0x200) flags |= 2; else flags &= ~2;
   if (source_flags & 0x400) flags |= 4; else flags &= ~4;
   if (source_flags & 0x800) flags |= 8; else flags &= ~8;
   if (*(byte *)(d + 0x94) != flags)
   {
    *(byte *)(d + 0x94) = flags;
    result |= 0x800;
   }
  }
  if ((requested & 0x1000) && *(short *)(d + 0x96) != *(short *)(object + 0x17e))
  {
   *(short *)(d + 0x96) = *(short *)(object + 0x17e);
   result |= 0x1000;
  }
 }
 if (requested & 0x2000)
 {
  definition = g_tag_instances[*(long *)object & 0xffff].bytes;
  bool changed = false;
  bool force = !weapon_has_ammunition(a);
  if (*(real *)(d + 0x9c) != *(real *)(object + 0x184) || force)
  {
   *(real *)(d + 0x9c) = *(real *)(object + 0x184);
   result |= 0x2000;
   changed = true;
  }
  if (*(long *)(definition + 0x2c0) > 0 &&
   (*(short *)(d + 0x98) != *(short *)(object + 0x22c) ||
    *(short *)(d + 0x9a) != *(short *)(object + 0x22a) || changed || force))
  {
   *(real *)(d + 0x9c) = *(real *)(object + 0x184);
   *(short *)(d + 0x98) = *(short *)(object + 0x22c);
   *(short *)(d + 0x9a) = *(short *)(object + 0x22a);
   result |= 0x2000;
  }
 }
 return result;
}


// Retail calls this decoder out of line and still passes its two unused inputs.
__declspec(noinline) bool item_type_read_update(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream);

// Reads the update of an item: the common object fields, then whether it is at rest.
// @retail 0xa0640
bool item_type_read_update(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream)
{
 long const *a_reference = &a;
 (void)*a_reference;
 bool result = simulation_object_read_update((long)flags, state, stream, definition);
 if (bitstream_read_flag(stream))
 {
  *(bool *)(state + 0x90) = bitstream_read_flag(stream);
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
 bool result = simulation_object_read_update(b, d, stream, this);
 if (bitstream_read_flag(stream))
 {
  *(bool *)(d + 0x90) = bitstream_read_flag(stream);
  *(long *)b |= 0x400;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

PRIVATE inline real z_read_object_fraction(s_bitstream *stream, long bits, long maximum)
{
 long value = bitstream_read_number(stream, bits);
 real result;
 if (!value) result = 0.0f;
 else if (value >= maximum) result = 1.0f;
 else result = ((maximum - value) * 0.0f + value * 1.0f) * (1.0f / maximum);
 return result;
}

// @retail 0xa4320
bool c_device_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 bool result = simulation_object_read_update(b, d, stream, this);
 if (bitstream_read_flag(stream))
 {
  *(real *)(d + 0x90) = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x400;
 }
 if (bitstream_read_flag(stream))
 {
  *(real *)(d + 0x94) = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x800;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// @retail 0xa26d0
bool c_weapon_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 bool result = item_type_read_update(this, a, (long *)b, d, stream) != false;
 if (bitstream_read_flag(stream))
 {
  *(byte *)(d + 0x94) = (byte)bitstream_read_number(stream, 4);
  *(long *)b |= 0x800;
 }
 if (bitstream_read_flag(stream))
 {
  *(short *)(d + 0x96) = (short)(bitstream_read_number(stream, 5) - 1);
  *(long *)b |= 0x1000;
  if (*(short *)(d + 0x96) != NONE)
   result = result && *(short *)(d + 0x96) >= 0 && *(short *)(d + 0x96) < 9;
 }
 if (bitstream_read_flag(stream))
 {
  *(word *)(d + 0x98) = (word)bitstream_read_number(stream, 8);
  *(word *)(d + 0x9a) = (word)bitstream_read_number(stream, 11);
  *(real *)(d + 0x9c) = z_read_object_fraction(stream, 7, 126);
  *(long *)b |= 0x2000;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}


#include "flags_writer.h"
void bitstream_write_flag(s_bitstream *stream, bool value);

// Writes the update of an item: the common object fields, then whether it is at rest.
// @retail 0xa0540
bool item_type_write_update(c_object_type_definition *definition, long a, long requested, long *written, long state, s_bitstream *stream, long reserve)
{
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
    bitstream_write_flag(stream, *(bool const *)(state + 0x90));
   flags_writer_end(&writer);
   *written |= writer.written;
   result = true;
  }
 }
 return result;
}

// @retail 0xa1250
bool c_projectile_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 1;
 if (simulation_object_write_update(a1, a2 & 0x3ff, a3, a5, a7, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)a7;
  flags_writer_initialize(&writer, stream, 10, 1, a2 & 0x400, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "at-rest-exists"))
    bitstream_write_flag(stream, *(bool const *)(a5 + 0x90));
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}

PRIVATE inline void z_write_device_fraction(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 16383.0f), 14);
}

// @retail 0xa41b0
bool c_device_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 2;
 if (simulation_object_write_update(a1, a2 & 0x3ff, a3, a5, a7, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)a7;
  flags_writer_initialize(&writer, stream, 10, 2, a2 & 0xc00, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "position-exists"))
    z_write_device_fraction(stream, *(real const *)(a5 + 0x90));
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 11, "position-group-position-exists"))
    z_write_device_fraction(stream, *(real const *)(a5 + 0x94));
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}

/* by address this sits among the device type's functions (0xa40a0-0xa4410); retail's item, weapon,
   projectile and device tables all hold it, so it is the item type's and the other three inherit it */
// @retail 0xa4170
bool c_item_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
 bool valid = simulation_object_read_creation(info, stream, this);
 if (stream->bit_position <= (stream->size_in_bytes << 3) && valid)
  return true;
 return false;
}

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
bool c_item_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 return item_type_write_update(this, a1, a2, (long *)a3, a5, (s_bitstream *)a7, a8);
}

PRIVATE inline void z_write_weapon_fraction(s_bitstream *stream, real value)
{
 bitstream_write_number(stream, real_to_long(value * 126.0f), 7);
}

// @retail 0xa2470
bool c_weapon_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 3;
 s_bitstream *stream = (s_bitstream *)a7;
 if (item_type_write_update(this, a1, a2 & 0x7ff, (long *)a3, a5, stream, reserve))
 {
  s_flags_writer writer;
  flags_writer_initialize(&writer, stream, 11, 3, a2 & 0x3800, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 11, "multiplayer-state-exists"))
    stream_write_checked(stream, *(byte const *)(a5 + 0x94), 4);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 12, "multiplayer-team-exists"))
    stream_write_checked(stream, *(short const *)(a5 + 0x96) + 1, 5);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 13, "weapon-ammo-exists"))
   {
    stream_write_checked(stream, *(short const *)(a5 + 0x98), 8);
    stream_write_checked(stream, *(short const *)(a5 + 0x9a), 11);
    z_write_weapon_fraction(stream, *(real const *)(a5 + 0x9c));
   }
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}


// @retail 0xa03d0
void c_item_type::v31(long a, long b, long c, long d)
{
 if (b & 0x400)
  object_set_physics_at_rest(a, *(bool const *)(d + 0x90));
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
}

// @retail 0xa0e10
void c_projectile_type::v31(long a, long b, long c, long d)
{
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
 if (b & 0x400)
  object_set_physics_at_rest(a, *(bool const *)(d + 0x90));
}


// @retail 0xa27f0
bool c_weapon_type::v16(long a, long b, long c)
{
 bool result = simulation_object_states_match(a, b, this) &&
  fabs(*(real const *)(b + 0x9c) - *(real const *)(a + 0x9c)) < 0.007936508394777775f;
 *(real *)(b + 0x9c) = 0.0f;
 *(real *)(a + 0x9c) = 0.0f;
 return result;
}

// @retail 0xa3f70
void c_device_type::v31(long a, long b, long c, long d)
{
 long mask = b & 0x3ff;
 if (mask)
  simulation_object_state_take_over(this, mask, a, d);
 if (b & 0xc00)
  device_apply_network_values(a, false, (bool)(((dword)b >> 10) & 1), *(real const *)(d + 0x90),
   (bool)(((dword)b >> 11) & 1), *(real const *)(d + 0x94));
}

// @retail 0xa4410
bool c_device_type::v16(long a, long b, long c)
{
 bool result = simulation_object_states_match(a, b, this) &&
  fabs(*(real const *)(b + 0x90) - *(real const *)(a + 0x90)) < 6.103888154029846e-05f;
 *(real *)(b + 0x90) = 0.0f;
 *(real *)(a + 0x90) = 0.0f;
 result = result &&
  fabs(*(real const *)(b + 0x94) - *(real const *)(a + 0x94)) < 6.103888154029846e-05f;
 *(real *)(b + 0x94) = 0.0f;
 *(real *)(a + 0x94) = 0.0f;
 return result;
}


void game_engine_unregister_objective(long object_index);
void game_engine_register_objective(long object_index, short value);

struct s_z_weapon_update_object
{
 long definition_index;
 byte unknown004[0x16c - 4];
 word flag0 : 1;
 word flag1 : 1;
 word flag2 : 1;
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
 long heat;
 byte unknown188[0x22a - 0x188];
 short reserve_round_count;
 short loaded_round_count;
};

// @retail 0xa2140
void c_weapon_type::v31(long a, long b, long c, long d)
{
 s_z_weapon_update_object *object = (s_z_weapon_update_object *)OBJECT(a);
 word mask = b & 0x7ff;
 if (mask)
 {
  if (mask & 0x400)
   object_set_physics_at_rest(a, *(bool const *)(d + 0x90));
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
    if (*(byte const *)(d + 0x94) & 1) object->flag8 = true;
    else object->flag8 = false;
    if (*(byte const *)(d + 0x94) & 2) object->flag9 = true;
    else object->flag9 = false;
    if (*(byte const *)(d + 0x94) & 4) object->flag10 = true;
    else object->flag10 = false;
    if (*(byte const *)(d + 0x94) & 8) object->flag11 = true;
    else object->flag11 = false;
   }
   if ((b & 0x1000) && object->objective_slot != *(short const *)(d + 0x96))
   {
    if (TEST_FIELD_BIT(object->is_registered_objective))
     game_engine_unregister_objective(a);
    word value = *(word const *)(d + 0x96);
    if (value != 0xffff)
     game_engine_register_objective(a, value);
   }
  }
 }
 if (b & 0x2000)
 {
  byte *tag = *(byte **)((byte *)g_tag_instances + (object->definition_index & 0xffff) * 16 + 8);
  object->heat = *(long const *)(d + 0x9c);
  if (*(long const *)(tag + 0x2c0) > 0)
  {
   byte *entry = *(byte **)(tag + 0x2c4);
   short first = *(short const *)(d + 0x98);
   short second = *(short const *)(d + 0x9a);
   if (first <= *(short const *)(entry + 0xa) && second <= *(short const *)(entry + 0xc))
   {
    object->loaded_round_count = first;
    object->reserve_round_count = *(short const *)(d + 0x9a);
   }
  }
 }
}

// @retail 0xa1120
bool c_projectile_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
    bool valid = (unsigned char)simulation_object_read_creation(info, stream, this) != 0;
    long *fields = (long *)info->vehicle_data;
    if (bitstream_read_flag(stream))
    {
        fields[0] = bitstream_read_number(stream, 4);
        valid = valid && fields[0] >= 0 && fields[0] < 16;
    }
    else
        fields[0] = NONE;
    if (bitstream_read_flag(stream))
    {
        long index = bitstream_read_number(stream, 10);
        byte salt = (byte)bitstream_read_number(stream, 4);
        fields[1] = index | ((dword)salt << 28);
        if (bitstream_read_flag(stream))
            fields[2] = bitstream_read_number(stream, 5);
        else
            fields[2] = NONE;
    }
    else
    {
        fields[1] = NONE;
        fields[2] = NONE;
    }
    info->vehicle_data[12] = bitstream_read_flag(stream);
    info->vehicle_data[13] = bitstream_read_flag(stream);
    if (valid && stream->bit_position <= (stream->size_in_bytes << 3))
        return true;
    return false;
}


struct s_z_initial_state;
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
    memset(data, 0, 0x94);
    bool result = false;
    if (simulation_object_build_initial_state((s_entity_info *)info, (s_z_initial_state *)data, this))
    {
        ((byte *)data)[0x90] = 0;
        result = true;
    }
    return result;
}

// @retail 0xa1f10
bool c_weapon_type::v19(long a, long info, long c, s_entity_data *data)
{
    memset(data, 0, 0xa0);
    memset(data, 0, 0x94);
    bool result = false;
    if (simulation_object_build_initial_state((s_entity_info *)info, (s_z_initial_state *)data, this))
    {
        ((byte *)data)[0x90] = 0;
        ((byte *)data)[0x94] = 0;
        *(short *)((byte *)data + 0x96) = NONE;
        result = true;
    }
    return result;
}

// @retail 0xa2380
void c_item_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    simulation_object_write_creation(info, stream, this);
}



// @retail 0xa0f50
void c_projectile_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    simulation_object_write_creation(info, stream, this);
    byte const *data = (byte const *)info;
    stream_write_bit(stream, *(long const *)(data + 0x10) != NONE);
    long first = *(long const *)(data + 0x10);
    if (first != NONE) stream_write_checked(stream, first, 4);
    stream_write_bit(stream, *(long const *)(data + 0x14) != NONE);
    if (*(long const *)(data + 0x14) != NONE)
    {
        simulation_write_entity_identifier(*(long const *)(data + 0x14), stream);
        stream_write_bit(stream, *(long const *)(data + 0x18) != NONE);
        long third = *(long const *)(data + 0x18);
        if (third != NONE) stream_write_checked(stream, third, 5);
    }
    stream_write_bit(stream, data[0x1c] != 0);
    stream_write_bit(stream, data[0x1d] != 0);
}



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

// @retail 0xa3eb0
long c_device_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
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
            device_apply_network_values(index, true, (*flags & 0x400) != 0, *(real *)(state + 0x90),
                (*flags & 0x800) != 0, *(real *)(state + 0x94));
            *flags &= ~0xc00;
        }
    }
    return index;
}

struct s_projectile_target
{
    long object_index;
    short node_index;
    byte unknown06[2];
};
void projectile_set_target(long index, s_projectile_target const *target);

void dword_flag_set(dword *flags, long bit, bool value);

// @retail 0xa0c50
long c_projectile_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    byte creation[0xc4];
    simulation_object_fill_placement(creation, info, flags, state, this);
    byte *fields = (byte *)info;
    if (*(long *)(fields + 0x10) != NONE)
    {
        byte *record = datum_get_absolute_inlined(g_player_records, *(long *)(fields + 0x10));
        if (record)
        {
            long player_index = data_datum_index(g_player_records, *(long *)(fields + 0x10));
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
        if (fields[0x1d])
        {
            object = *(byte **)(g_object_headers->data + offset + 8);
            dword_flag_set((dword *)(object + 0x12c), 8, true);
        }
        long target = *(long *)(fields + 0x14);
        if (target != NONE)
        {
            s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
            s_simulation_entity *entity = simulation_entity_try_get(&world->database->table, target);
            if (entity && entity->object_index != NONE)
            {
                s_projectile_target request;
                request.object_index = entity->object_index;
                request.node_index = *(short *)(fields + 0x18);
                projectile_set_target(index, &request);
            }
        }
        if (!fields[0x1c])
        {
            object = *(byte **)(g_object_headers->data + offset + 8);
            dword_flag_set((dword *)(object + 0x12c), 1, false);
        }
    }
    return index;
}

// @retail 0xa2120
long c_weapon_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    return ((c_item_type *)this)->c_item_type::v29(0x10, info, flags, 0x94, state);
}
