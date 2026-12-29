// @flags /O2 /Ob1 /arch:SSE /Gr
/* The request to delete an object. The object is only marked here and lets go of what refers to it.
   Unless freed sooner, objects_finish_tick frees it at the end of the tick. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "placement_identifier.h"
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

// Clears the placement identity but leaves the object type intact.
static inline void object_identifier_clear(s_placement_identifier *identifier)
{
	identifier->source = NONE;
	identifier->origin_bsp = NONE;
	identifier->unique_id = NONE;
}

// Marks the object for deletion. The mark also hides it, because object_or_parent_hidden tests for it.
// The object leaves the garbage and carrier lists and gives up its scenario name, identifier, map item, network entity
// and the named values that scripts blend over time. Scenery also gives up its entry in the collision surface
// lookup table, if it has one. The object's attached lights are unlinked first if it is visible and its root
// is in the clusters, the regions of the loaded map.
// @retail 0xb8540
void __stdcall object_request_deletion(long object_index)
{
	s_object_header_datum *header =
		(s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = header->object;

	if (!object_or_parent_hidden(object_index) && object_root_is_in_clusters(object_index))
		object_relink_attached_lights(object_index, k_remove_attached_lights, 0, 0, false);
	header->flags |= (long)k_object_header_pending_deletion;
	object_refresh_cluster_record(object_index);
	if ((1 << header->type) & k_object_scenery_flag)
		scenery_unregister(object_index);
	object_release_scenario_name(object_index);
	object_identifier_clear(&object->placement_identifier);
	if (object->map_item_index != NONE)
		game_engine_release_map_item(object_index, object->map_item_index);
	object_carrier_list_erase(object_index);
	object_garbage_update(object_index, false, NONE);
	simulation_object_release_entity(object_index);
	object_interpolated_values_clear_all(object_index);
}
