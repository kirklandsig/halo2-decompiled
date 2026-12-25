// @flags /O2 /arch:SSE /Gr
/* How a vehicle is kept the same on all machines of a network game: its entity definition, and the methods it
   shares with other object types, which create the object, fill in its creation data and write and read them.
   The classes are in simulation_objects.h. */

#include "simulation_types.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include <string.h>
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_vehicle_entity.h"
#include "simulation_relevance.h"
#include "string_format_and_virtual_memory.h"
#include "object_creation.h"
#include "object_attachment.h"

c_vehicle_type g_simulation_entity_vehicle;

#define OBJECT_FROM_INDEX(index) \
	((byte *)((s_object_header *)g_object_headers->data)[(index) & 0xffff].object)

#define TAG_DATA_FROM_INDEX(index) \
	(g_tag_instances[(index) & 0xffff].bytes)

/* In the placement data, model_variant_id names the variant of the object's model. */
struct s_object_data_view
{
	byte unknown00[0xc];
	long model_variant_id;
	byte unknown10[0xb4];
};

static void object_state_clear(s_entity_state *state)
{
	memset(state, 0, sizeof(*state));
}

// @retail 0x9fe30
long c_vehicle_type::v0()
{
	return _simulation_entity_vehicle;
}

// @retail 0xa09a0
const char *c_vehicle_type::v1()
{
	return "vehicle";
}

// The creation size includes the 32 bits for the model variant.
// @retail 0xa0880
void c_object_type_definition::v9(long a, long b, long *result)
{
	*result = 0x85;
}

// Stores the identifier of the entity in its object, if there is one.
// @retail 0xa0930
void c_object_type_definition::v21(s_simulation_entity *link)
{
	if (link->object_index != NONE)
	{
		s_object_common_datum *object = (s_object_common_datum *)OBJECT_FROM_INDEX(link->object_index);
		object->replication_entity_index = link->identifier;
	}
}

// Takes the creation data from an object. Its last field is the name of the variant of the model, or 0 if the
// object has none.
// @retail 0xa0700
void c_object_type_definition::v26(long object_index, long unused, s_entity_state *state)
{
	byte *first = OBJECT_FROM_INDEX(object_index);
	s_object_common_datum *object;
	s_object_definition *definition;

	object_state_clear(state);

	object = (s_object_common_datum *)OBJECT_FROM_INDEX(object_index);
	state->definition_index = object->definition_index;
	state->placement_index = object->scenario_placement_index;
	state->map_item_index = object->map_item_code;
	state->emblem_settings = object->emblem_settings;

	definition = (s_object_definition *)TAG_DATA_FROM_INDEX(*(long *)first);
	if (first[0xb1] != 0xff && definition->model_tag_index != NONE)
	{
		byte *tag = TAG_DATA_FROM_INDEX(definition->model_tag_index);
		state->variant_or_parent_index = *(long *)(*(byte **)(tag + 0x54) + (char)first[0xb1] * 0x38);
	}
	else
	{
		state->variant_or_parent_index = 0;
	}
}

// Creates the object that another machine announced and puts its physics to rest. An object that has a
// placement in the scenario is made from that instead. Returns the object index or NONE.
// @retail 0xa07f0
long c_object_type_definition::v29(long a, s_entity_info *info, long *c, long d, long e)
{
	s_object_data_view creation;
	long index;

	simulation_object_fill_placement(&creation, info, c, e, this);
	creation.model_variant_id = info->identifier;
	if (info->placement_index != NONE)
		index = simulation_object_create_from_scenario(info);
	else
		index = object_new_from_placement(&creation);
	if (index != NONE)
	{
		byte *object = OBJECT_FROM_INDEX(index);
		object[0xaf] = info->map_item_index;
		object_set_physics_at_rest(index, true);
	}
	return index;
}

// The 32-bit model variant name follows the shared creation data.
// @retail 0xa0900
void c_object_type_definition::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	bitstream_write_buffer(stream, info->subtype_data, 0x20);
}

// Reads the creation data. Returns false if the shared part is not valid or the stream ended early.
// @retail 0xa0a60
bool c_object_type_definition::v13(long a, s_entity_info *info, s_bitstream *stream)
{
	bool ok = simulation_object_read_creation(info, stream, this);

	bitstream_read_buffer(stream, info->subtype_data, 0x20);
	if (stream->bit_position <= (stream->size_in_bytes << 3) && ok)
    {
        return true;
    }
    return false;
}

// The creation report shows -1 for relevance when the vehicle type has a positive fixed weight.
// @retail 0xa09f0
void c_vehicle_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];

	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	string_format_bounded(buffer, size, "vehicle creation: relevance=%5.3f", relevance);
}

// Tells whether an object stays in the game when its entity is removed. By default it is deleted.
// @retail 0x2bcc80
bool c_object_type_definition::v30(long a)
{
	return false;
}
