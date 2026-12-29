// @flags /O2 /arch:SSE /Gr
/* Sends and receives the data that creates an object in a network game, and creates the object on the receiving
   machine. Most methods here belong to c_object_type_definition, the base of the entity definitions for all types
   of object (simulation_objects.h). c_vehicle_type adds the type, the name and a report for vehicles.
   Start with fill_creation_data, which reads the live object, and place_object, which creates it on the other side.
   The model variant travels by name so the receiving machine can select the same variant. The shared methods also
   link an object to its entity and decide whether the object survives removal of the entity. describe_creation
   reports how much the vehicle matters to the receiving players. */

#include "simulation_types.h"
#include "model_tag.h"
#include "object_placement_data.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include <string.h>
#include "globals.h"
#include "cache_tag_instances.h"
#include "simulation_objects.h"
#include "simulation_vehicle_entity.h"
#include "simulation_relevance.h"
#include "string_format.h"
#include "object_creation.h"
#include "object_attachment.h"

enum
{
	k_object_creation_bits = 133,
	k_model_variant_name_bits = 32,
	k_no_model_variant = 0xff  // in the byte variant_index of an object
};

c_vehicle_type g_simulation_entity_vehicle;

/* Clears the creation data. */
static void object_creation_data_clear(s_object_creation_data *creation_data)
{
	memset(creation_data, 0, sizeof(*creation_data));
}

// Returns the entity type of vehicles.
// @retail 0x9fe30
long c_vehicle_type::get_entity_type()
{
	return _simulation_entity_vehicle;
}

// Returns the name that simulation reports use for a vehicle entity.
// @retail 0xa09a0
const char *c_vehicle_type::get_name()
{
	return "vehicle";
}

// Writes a fixed estimate of the size of the creation data, 133 bits. The real size is smaller: at most 47 bits for
// the data that all objects share (simulation_object_write_creation) and 32 bits for the name of the model variant.
// @retail 0xa0880
void c_object_type_definition::estimate_creation_bits(long entity, long observers, long *bits)
{
	*bits = k_object_creation_bits;
}

// Stores the identifier of the entity in its object, if there is one.
// @retail 0xa0930
void c_object_type_definition::on_identifier_changed(s_simulation_entity *entity)
{
	if (entity->object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(entity->object_index);
		object->replication_entity_index = entity->identifier;
	}
}

// Copies the live object's placement, appearance and model variant into the creation message.
// @retail 0xa0700
void c_object_type_definition::fill_creation_data(long object_index, long data_size, s_object_creation_data *creation_data)
{
	// The object pointer for the model variant is saved before the creation data is cleared.
	// The object pointer is read again after the clear to match the original's code.
	s_object_common_datum *variant_source = OBJECT_DATUM_AT(object_index);
	s_object_common_datum *object;
	s_object_definition *definition;

	object_creation_data_clear(creation_data);

	object = OBJECT_DATUM_AT(object_index);
	creation_data->definition_index = object->definition_index;
	creation_data->placement_index = object->scenario_placement_index;
	creation_data->map_item_index = object->map_item_index;
	creation_data->emblem_settings = object->emblem_settings;

	definition = (s_object_definition *)g_tag_instances[variant_source->definition_index & k_tag_index_mask].bytes;
	// The sentinel is unsigned, but the model uses a signed index.
	if ((byte)variant_source->variant_index != k_no_model_variant && definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		creation_data->variant_name = model->variants[variant_source->variant_index].name;
	}
	else
	{
		creation_data->variant_name = _string_id_none;
	}
}

// Creates the announced object and returns its index or NONE. flags selects the received fields of the state.
// If placement_index is NONE, the object starts with the received model variant and state, and the flags of the
// fields used here are cleared. Otherwise the object is created again from its placement in the scenario.
// That leaves the flags alone and can request deletion of the old object even if creation fails.
// @retail 0xa07f0
long c_object_type_definition::place_object(long data_size, s_entity_info *info, long *flags, long state_size, long state_address)
{
	s_object_placement_data placement;
	long object_index;

	simulation_object_fill_placement(&placement, info, flags, state_address, this);
	placement.model_variant_override = info->variant_name;
	if (info->placement_index != NONE)
		object_index = simulation_object_create_from_scenario(info);
	else
		object_index = object_new_from_placement(&placement);
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		object->map_item_index = info->map_item_index;
		object_set_physics_at_rest(object_index, true);
	}
	return object_index;
}

// Writes the creation data that all objects share, followed by the 32-bit name of the model variant.
// @retail 0xa0900
void c_object_type_definition::write_creation_data(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
	simulation_object_write_creation(info, stream, this);
	bitstream_write_buffer(stream, &info->variant_name, k_model_variant_name_bits);
}

// Reads the creation data and returns true if the definition is known, any map item is in
// the scenario list and the stream holds all the data, including the 32-bit model variant name.
// The placement index is unchecked.
// @retail 0xa0a60
bool c_object_type_definition::read_creation_data(long data_size, s_entity_info *info, s_bitstream *stream)
{
	bool is_creation_valid = simulation_object_read_creation(info, stream, this);

	bitstream_read_buffer(stream, &info->variant_name, k_model_variant_name_bits);
	if (stream->bit_position <= (stream->size_in_bytes << (long)k_bits_per_byte_shift) && is_creation_valid)
	{
		return true;
	}
	return false;
}

// Writes a one-line report on the creation of a vehicle to the caller's buffer. It gives the relevance, a rating of
// how much the vehicle matters to the observers, the players on the receiving machine. When the vehicle type has a
// positive fixed priority, no relevance is worked out and the report shows -1.
// @retail 0xa09f0
void c_vehicle_type::describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer)
{
	real relevance = k_fixed_creation_relevance;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];

	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance,
			(s_relevance_observers const *)observers, NULL);
	string_format_bounded(buffer, size, "vehicle creation: relevance=%5.3f", relevance);
}

// Tells whether an object stays in the game when its entity is removed. By default it is deleted.
// @retail 0x2bcc80
bool c_object_type_definition::keeps_object(long object_index)
{
	return false;
}
