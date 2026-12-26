// @flags /O2 /arch:SSE /Gr
/* Vehicles share the object creation messages. The model variant travels by name so that
   the receiving machine can select the same variant when it creates the object. */

#include "simulation_types.h"
#include "model_tag.h"
#include "object_placement_data.h"
#include "string_handles.h"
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

#define k_tag_index_mask 0xffff

enum
{
	k_object_creation_bits = 0x85,
	k_model_variant_name_bits = 0x20,
	k_no_model_variant = 0xff,
	k_byte_to_bit_shift = k_bits_per_byte_shift
};

c_vehicle_type g_simulation_entity_vehicle;

static void object_state_clear(s_entity_state *state)
{
	memset(state, 0, sizeof(*state));
}

// @retail 0x9fe30
long c_vehicle_type::v0()
{
	return _simulation_entity_vehicle;
}

// Name shown for this entity type in simulation reports.
// @retail 0xa09a0
const char *c_vehicle_type::v1()
{
	return "vehicle";
}

// The creation estimate is fixed. The shared data varies in length and the model variant adds 32 bits.
// @retail 0xa0880
void c_object_type_definition::v9(long entity, long observers, long *bits)
{
	*bits = k_object_creation_bits;
}

// Stores the identifier of the entity in its object, if there is one.
// @retail 0xa0930
void c_object_type_definition::v21(s_simulation_entity *link)
{
	if (link->object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(link->object_index);
		object->replication_entity_index = link->identifier;
	}
}

// Copies the live object's placement, appearance and model variant into the creation message.
// @retail 0xa0700
void c_object_type_definition::v26(long object_index, long data_size, s_entity_state *state)
{
	// The object pointer for the model variant is saved before the state is cleared.
	// The object pointer is read again after the clear to match the original's code.
	s_object_common_datum *variant_source = OBJECT_DATUM_AT(object_index);
	s_object_common_datum *object;
	s_object_definition *definition;

	object_state_clear(state);

	object = OBJECT_DATUM_AT(object_index);
	state->definition_index = object->definition_index;
	state->placement_index = object->scenario_placement_index;
	state->map_item_index = object->map_item_code;
	state->emblem_settings = object->emblem_settings;

	definition = (s_object_definition *)g_tag_instances[variant_source->definition_index & k_tag_index_mask].bytes;
	// Test the unsigned sentinel before using the signed variant index.
	if (*(byte *)&variant_source->variant_index != k_no_model_variant && definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		state->variant_or_parent_index = model->variants[(char)*(byte *)&variant_source->variant_index].name;
	}
	else
	{
		state->variant_or_parent_index = _string_id_none;
	}
}

// Creates the object that another machine announced and puts its physics to rest. An object that has a
// placement in the scenario is made from that instead. Returns the object index or NONE.
// @retail 0xa07f0
long c_object_type_definition::v29(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
	s_object_placement_data creation;
	long object_index;

	simulation_object_fill_placement(&creation, info, flags, state, this);
	// Here identifier holds the variant name that v13 read into subtype_data.
	creation.model_variant_override = info->identifier;
	if (info->placement_index != NONE)
		object_index = simulation_object_create_from_scenario(info);
	else
		object_index = object_new_from_placement(&creation);
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		object->map_item_code = info->map_item_index;
		object_set_physics_at_rest(object_index, true);
	}
	return object_index;
}

// The 32-bit model variant name follows the shared creation data.
// @retail 0xa0900
void c_object_type_definition::v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	bitstream_write_buffer(stream, info->subtype_data, k_model_variant_name_bits);
}

// Reads the creation data. Returns false if the shared part is not valid or the stream ended early.
// @retail 0xa0a60
bool c_object_type_definition::v13(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool creation_valid = simulation_object_read_creation(info, stream, this);

	bitstream_read_buffer(stream, info->subtype_data, k_model_variant_name_bits);
	if (stream->bit_position <= (stream->size_in_bytes << (long)k_byte_to_bit_shift) && creation_valid)
	{
		return true;
	}
	return false;
}

// The creation report shows -1 for relevance when the vehicle type has a positive fixed weight.
// @retail 0xa09f0
void c_vehicle_type::v10(s_creation_request *request, long observers, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->definition_index];

	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, NULL);
	string_format_bounded(buffer, size, "vehicle creation: relevance=%5.3f", relevance);
}

// Tells whether an object stays in the game when its entity is removed. By default it is deleted.
// @retail 0x2bcc80
bool c_object_type_definition::v30(long object_index)
{
	return false;
}
