// @flags /O2 /arch:SSE /Gr
/* The creation of an object from its placement data: the header and the object's memory are allocated and
   filled, the blocks for its nodes, regions, colors and animation are added, and the functions of its type
   run. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "object_queries.h"
#include "animation_state.h"
#include "effects.h"
#include "model_name_lookup.h"
#include "bit_vector.h"
#include "placement_identifier.h"
#include <string.h>

#include "object_creation.h"
#include "object_default_placement.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "object_deletion.h"
#include "havok_memory_pools.h"
#include "object_type_linking.h"
#include "object_baked_lighting.h"
#include "object_dispatch_sse.h"
#include "object_regions.h"
#include "object_base_type.h"
#include "object_transforms.h"
#include "visibility_slots.h"
#include "object_list.h"
#include "havok_world.h"
#include "damage.h"
#include "record_pool.h"

struct s_object_list;

#define OBJECT_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_GET(index) (OBJECT_HEADER_GET(index)->object)

void object_set_variant(long index, string_handle name);

#define TEST_BIT(flags, bit) ((bool)(((flags) >> (bit)) & 1))

/* Sets or clears one bit of 32 flags; word_flags_set (bit_vector.h) does the same for 16. */
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Creates an object from the placement filled by object_placement_set_defaults. The fields are shown
   in s_placement_defaults_ab in object_transforms.cpp. Returns NONE on failure or the object's index
   on success, even if the object is inactive and already marked for deletion. */
// @retail 0xb7b40
long __stdcall object_new_from_placement(void *creation)
{
    byte *placement = (byte *)creation;
    long result = NONE;
    bool failed = false;
    if (!(*(dword *)(placement + 0x18) & 0x10) && *(long *)placement != NONE) object_dispatch_adjust_placement((long *)placement);
    if (*(long *)placement != NONE)
    {
        s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)placement & 0xffff].bytes;
        short type = definition->object_type;
        byte *object_type = (byte *)g_object_type_definition_table[type];
        byte *model = 0;
        long model_tag = definition->model_tag_index;
        if (model_tag != NONE) model = g_tag_instances[model_tag & 0xffff].bytes;
        if ((1 << type) & 0x1883) havok_memory_relieve_pressure();
        result = object_allocate(*(word *)(object_type + 8));
        if (result != NONE)
        {
            s_object_header_datum *header = OBJECT_HEADER_GET(result);
            s_object_common_datum *object = OBJECT_GET(result);
            bool animated = false;
            header->flags |= 8;
            header->type = definition->object_type_low;
            object->definition_index = *(long *)placement;
            s_scenario_identifier_ab *identifier = (s_scenario_identifier_ab *)&object->identifier;
            /* A placement without an identifier gets the next unique ID from the object globals. */
            if (placement[0xb] == 0xff)
            {
                /* The type is read before the counter changes to match the original's code. */
                long identifier_type = definition->object_type;
                *(long *)((byte *)g_object_globals + 0x18) += 1;
                identifier->type = (char)identifier_type;
                identifier->source = 2;
                identifier->origin_bsp = NONE;
                identifier->unique_id = *(long *)((byte *)g_object_globals + 0x18);
                object->scenario_placement_index = NONE;
                ((byte *)object)[0xae] = (byte)g_scenario_loaded_structure;
            }
            else
            {
                object->identifier = *(long *)(placement + 4);
                object->identifier_info = *(long *)(placement + 8);
                *(short *)((byte *)object + 0x1a) = *(short *)(placement + 0x10);
                ((byte *)object)[0xae] = (byte)*(short *)((byte *)object + 0xa8);
            }
            object->position = *(point3f *)(placement + 0x1c);
            object->forward = *(vector3f *)(placement + 0x28);
            object->up = *(vector3f *)(placement + 0x34);
            object->linear_velocity = *(vector3f *)(placement + 0x40);
            object->angular_velocity = *(vector3f *)(placement + 0x4c);
            object->scale = *(real *)(placement + 0x58);
            flags_set_bit(&object->object_flags, 10, TEST_BIT(*(dword *)(placement + 0x18), 0));
            flags_set_bit(&object->object_flags, 9, model && *(long *)(model + 0xc) != NONE);
            long render_index, animation_index;
            flags_set_bit(&object->object_flags, 31, object_get_lightmap_models(result, &render_index, &animation_index));
            header->cluster_index = NONE;
            object->leaf_index = NONE;
            object->location.cluster_index = NONE;
            object->location.bsp_index = g_scenario_loaded_structure;
            object->cluster_partition_index = NONE;
            object->bsp_policy = placement[0x14];
            object->parent_index = NONE;
            object->next_sibling_index = NONE;
            object->first_child_index = NONE;
            object->name_index = NONE;
            /* The map item and model variant at 0xb1 are both signed bytes. */
            object->map_item_index = NONE;
            object->unknown108 = 0xff;
            object->unknown109 = 0xff;
            if (definition->flags_low & 1) object->object_flags |= 0x10000;
            object_hide_or_show(result, false);
            object->owner_team = *(short *)(placement + 0x70);
            object->credited_player_index = *(long *)(placement + 0x68);
            object->owner_object_index = *(long *)(placement + 0x6c);
            object->variant_index = NONE;
            object->lighting_cache_index = NONE;
            object->lighting_cluster_index = NONE;
            object->rigid_body_flags = 0;
            word_flags_set(&object->rigid_body_flags, 8, TEST_BIT(*(dword *)(placement + 0x18), 3));
            object->havok_component_index = NONE;
            object->replication_entity_index = NONE;
            object->smoothing_flags = 0;
            object->unknowne0 = *(short *)(placement + 0xb0);
            object->unknowne2 = *(short *)(placement + 0xb2);
            /* From game tick 6 onward, a new object other than a machine gets six awake ticks.
               The countdown is cleared below if the object has no animation state. */
            if (!((1 << header->type) & 0x80) && g_game_time_globals->game_time >= 6) object->awake_ticks = 6;
            else object->awake_ticks = 0;
            long node_count = 1, region_count = 1, collision_count = 0;
            bool orientations = false;
            if (model)
            {
                if (*(long *)(model + 0x78) >= 1) node_count = *(long *)(model + 0x78);
                if (*(long *)(model + 0x70) >= 1) region_count = *(long *)(model + 0x70);
                if (*(long *)(model + 0x60) > 0) collision_count = *(long *)(*(byte **)(model + 0x64) + 0xbc);
                if (*(long *)(model + 0x14) != NONE)
                {
                    s_animation_state temporary;
                    if (temporary.initialize(*(long *)(model + 0x14), definition->model_tag_index, true))
                    {
                        animated = true;
                        orientations = !((1 << ((byte *)definition)[0]) & 0x7e0);
                        if (((1 << definition->object_type_low) & 0x380) && (g_tag_instances[*(long *)placement & 0xffff].bytes[0xbc] & 4)) orientations = true;
                    }
                    temporary.channels_clear_partial();
                }
            }
            /* The blocks hold attachments, region damage states, base and current tint colors, node
               matrices, region permutations, two sets of node orientations and the animation state. */
            bool allocated = object_memory_append(result, 0x11c, (word)(*(word *)((byte *)definition + 0x94) * 8), 0) &&
                object_memory_append(result, 0x120, collision_count * 8, 0) &&
                object_memory_append(result, 0x124, (word)(*(word *)((byte *)definition + 0xac) * 0x18), 0) &&
                object_memory_append(result, 0x114, node_count * 0x34, 0) &&
                object_memory_append(result, 0x118, region_count * 10, 0) &&
                object_memory_append(result, 0x110, orientations ? node_count * 0x20 : 0, 4) &&
                object_memory_append(result, 0x10c, orientations ? node_count * 0x20 : 0, 4) &&
                object_memory_append(result, 0x128, animated ? 0x90 : 0, 0) &&
                havok_object_type_can_have_component(*(long *)placement);
            if (!allocated) failed = true;
            object = OBJECT_GET(result);
            if (allocated)
            {
                if (animated)
                {
                    s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
                    state->reset();
                    flags_set_bit(&object->object_flags, 11, state->initialize(*(long *)(model + 0x14), definition->model_tag_index, true));
                }
                else object->awake_ticks = 0;
                if (definition->attachments.count > 0)
                    memset((byte *)object + object->attachments_offset, 0xff, (object->attachments_size / 8u) * 8);
                bool created = object_dispatch_create(result, (long)placement, (long)&failed) != 0;
                object = OBJECT_GET(result);
                if (created)
                {
                    /* Bit 17 requests deletion on deactivation. Placement masks 0x2 and 0x4 temporarily
                       suppress that check while the object enters the clusters. */
                    bool hidden = TEST_BIT(object->object_flags, 17);
                    if ((*(dword *)(placement + 0x18) & 2) || (*(dword *)(placement + 0x18) & 4)) flags_set_bit(&object->object_flags, 17, false);
                    object_set_variant(result, *(string_handle *)(placement + 0xc));
                    object_choose_permutations(result, *(dword *)(placement + 0xac));
                    object_choose_tint_colors(result, *(dword *)(placement + 0x74), (color3f const *)(placement + 0x78));
                    object_set_vitality_limits(result, 0, 0);
                    object_update_tint_colors(result);
                    object->emblem_settings = *(long *)(placement + 0xa8);
                    if (OBJECT_GET(result)->animation_state_offset != NONE) object_cancel_pose_blend(result);
                    object_refresh_nodes_and_bounds(result);
                    if (g_object_globals && *(byte *)g_object_globals)
                    {
                        if (!placement[0xb8]) placement[0xb8] = object_find_location(result, (s_location *)(placement + 0xbc));
                        object_add_to_clusters(result, placement[0xb8] ? (long)(placement + 0xbc) : 0);
                    }
                    object_adjust_node_matrices(result);
                    object_wake_with_parents(result);
                    word_flags_set(&object->rigid_body_flags, 1, TEST_BIT(*(dword *)(placement + 0x18), 5));
                    object_physics_add_to_world(result);
                    object_widgets_and_attachments_new(result);
                    object_dispatch_finish_creation(result);
                    long effect = definition->creation_effect.tag_index;
                    if (effect != NONE) effect_start_at_object_position(effect, (s_effect_owner const *)(placement + 0x68), result, 0.0f, 0.0f, 0, 0);
                    visibility_slots_release_object(result);
                    flags_set_bit(&object->object_flags, 17, hidden);
                    object_list_insert(result);
                    /* Mask 0x2 spares any inactive object here. Mask 0x4 spares only those
                       without a cluster. */
                    if (TEST_BIT(object->object_flags, 17) && !(header->flags & 1) && (byte)objects_are_connected_to_map() &&
                        !(*(dword *)(placement + 0x18) & 2) &&
                        (!(*(dword *)(placement + 0x18) & 4) || object->location.cluster_index != NONE))
                        object_request_deletion(result);
                    goto done;
                }
                object_dispatch_remove(result);
            }
            object_free(result);
            result = NONE;
        }
    }
done:
    return result;
}
