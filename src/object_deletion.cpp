// @flags /O2 /Ob1 /arch:SSE /Gr
/* The request to delete an object. The object is only marked here and lets go of what refers to it;
   objects_finish_tick frees it at the end of the tick. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "object_deletion.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "scenery.h"
#include "game_engine_shared_rules.h"
#include "object_carrier_list.h"
#include "object_base_type.h"
#include "simulation_objects.h"
#include "object_value_fades.h"

/* The identifier that ties an object to its placement; the same as s_scenario_identifier_ab. */
struct s_object_hide_identifier
{
	long unique_id;
	short origin_bsp;
	byte field_6;
	char placement_source;
};

struct s_object_hide_view
{
	byte unknown00[0xa4];
	s_object_hide_identifier identifier;
	byte unknownac[0xaf - 0xac];
	char map_item_index;
};

struct s_object_hide_header
{
	byte unknown00[2];
	byte flags;
	byte type;
	byte unknown04[4];
	s_object_hide_view *object;
};

static inline void object_identifier_clear(s_object_hide_identifier *identifier)
{
	identifier->placement_source = -1;
	identifier->origin_bsp = -1;
	identifier->unique_id = -1;
}

// Marks the object for deletion and hides it. Only a visible object whose root is in the clusters
// needs its lights unlinked here. It leaves the garbage and carrier lists and releases its scenario
// name, identifier, map item, network entity and blended values.
// @retail 0xb8540
void __stdcall object_request_deletion(long object_index)
{
	s_object_hide_header *header = (s_object_hide_header *)g_object_headers->data + (object_index & 0xffff);
	s_object_hide_view *object = header->object;

	if (!object_or_parent_hidden(object_index) && object_root_is_in_clusters(object_index))
		object_relink_attached_lights(object_index, 1, 0, 0, false);
	header->flags |= 0x10;
	object_refresh_cluster_record(object_index);
	if ((1 << header->type) & k_object_scenery_flag)
		scenery_unregister(object_index);
	object_release_scenario_name(object_index);
	object_identifier_clear(&object->identifier);
	if (object->map_item_index != -1)
		game_engine_release_map_item(object_index, object->map_item_index);
	object_carrier_list_erase(object_index);
	object_garbage_update(object_index, false, -1);
	simulation_object_release_entity(object_index);
	object_interpolated_values_clear_all(object_index);
}
