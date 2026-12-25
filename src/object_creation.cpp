// @flags /O2 /arch:SSE /Gr
/* The creation of an object from its placement data: the header and the object's memory are allocated and
   filled, the blocks for its nodes, regions, colors and animation are added, and the functions of its type
   run. */

#include "object_kinds.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "model_tag.h"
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
#include "object_carrier_list.h"
#include "game_havok_world.h"
#include "damage.h"
#include "record_pool.h"

struct s_object_globals;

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
   in s_object_placement_data. Returns NONE on failure or the object's index
   on success, even if the object is inactive and already marked for deletion. */
// @retail 0xb7b40
long __stdcall object_new_from_placement(void *creation)
{
    s_object_placement_data *placement = (s_object_placement_data *)creation;
    long result = NONE;
    bool failed = false;
    if (!(placement->flags & 0x10) && placement->tag_index != NONE) object_dispatch_adjust_placement((long *)placement);
    if (placement->tag_index != NONE)
    {
        s_object_definition *definition = (s_object_definition *)g_tag_instances[placement->tag_index & 0xffff].bytes;
        short type = definition->object_type;
        byte *object_type = (byte *)g_object_type_definition_table[type];
        s_model_tag_view *model = 0;
        long model_tag = definition->model_tag_index;
        if (model_tag != NONE) model = (s_model_tag_view *)g_tag_instances[model_tag & 0xffff].bytes;
        if ((1 << type) & k_object_units_machines_crates_creatures_mask) havok_memory_relieve_pressure();
        result = object_allocate(*(word *)(object_type + 8));
        if (result != NONE)
        {
            s_object_header_datum *header = OBJECT_HEADER_GET(result);
            s_object_common_datum *object = OBJECT_GET(result);
            bool animated = false;
            header->flags |= 8;
            header->type = definition->object_type_low;
            object->definition_index = placement->tag_index;
            s_scenario_identifier_ab *identifier = (s_scenario_identifier_ab *)&object->identifier;
            /* A placement without an identifier gets the next unique ID from the object globals. */
            if (placement->source == 0xff)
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
                object->identifier = placement->unique_id;
                object->identifier_info = placement->origin_bsp_type_source;
                *(short *)((byte *)object + 0x1a) = placement->scenario_placement_index;
                ((byte *)object)[0xae] = (byte)*(short *)((byte *)object + 0xa8);
            }
            object->position = placement->position;
            object->forward = placement->forward;
            object->up = placement->up;
            object->linear_velocity = placement->linear_velocity;
            object->angular_velocity = placement->angular_velocity;
            object->scale = placement->scale;
            flags_set_bit(&object->object_flags, 10, TEST_BIT(placement->flags, 0));
            flags_set_bit(&object->object_flags, 9, model && model->collision_model_index != NONE);
            long render_index, animation_index;
            flags_set_bit(&object->object_flags, 31, object_get_lightmap_models(result, &render_index, &animation_index));
            header->cluster_index = NONE;
            object->leaf_index = NONE;
            object->location.cluster_index = NONE;
            object->location.bsp_index = g_scenario_loaded_structure;
            object->cluster_partition_index = NONE;
            object->bsp_policy = placement->bsp_policy;
            object->parent_index = NONE;
            object->next_sibling_index = NONE;
            object->first_child_index = NONE;
            object->name_index = NONE;
            /* The map item and model variant at 0xb1 are both signed bytes. */
            object->map_item_index = NONE;
            object->shield_damage_ticks = 0xff;
            object->body_damage_ticks = 0xff;
            if (definition->flags_low & 1) object->object_flags |= 0x10000;
            object_hide_or_show(result, false);
            object->owner_team = placement->owner.team;
            object->credited_player_index = placement->owner.player_index;
            object->owner_object_index = placement->owner.object_index;
            object->variant_index = NONE;
            object->lighting_cache_index = NONE;
            object->lighting_cluster_index = NONE;
            object->rigid_body_flags = 0;
            word_flags_set(&object->rigid_body_flags, 8, TEST_BIT(placement->flags, 3));
            object->havok_component_index = NONE;
            object->replication_entity_index = NONE;
            object->smoothing_flags = 0;
            object->broken_constraint_mask = placement->broken_constraint_mask;
            object->loosened_constraint_mask = placement->loosened_constraint_mask;
            /* From game tick 6 onward, a new object other than a machine gets six awake ticks.
               The countdown is cleared below if the object has no animation state. */
            if (!((1 << header->type) & k_object_machine_flag) && g_game_time_globals->game_time >= 6) object->awake_ticks = 6;
            else object->awake_ticks = 0;
            long node_count = 1, region_count = 1, collision_count = 0;
            bool orientations = false;
            if (model)
            {
                if (model->node_count >= 1) node_count = model->node_count;
                if (model->region_count >= 1) region_count = model->region_count;
                if (model->damage_info_count > 0) collision_count = model->damage_info->region_count;
                if (model->animation_graph_index != NONE)
                {
                    s_animation_state temporary;
                    if (temporary.initialize(model->animation_graph_index, definition->model_tag_index, true))
                    {
                        animated = true;
                        orientations = !((1 << ((byte *)definition)[0]) & 0x7e0);
                        if (((1 << definition->object_type_low) & k_object_device_mask) && (g_tag_instances[placement->tag_index & 0xffff].bytes[0xbc] & 4)) orientations = true;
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
                havok_object_type_can_have_component(placement->tag_index);
            if (!allocated) failed = true;
            object = OBJECT_GET(result);
            if (allocated)
            {
                if (animated)
                {
                    s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
                    state->reset();
                    flags_set_bit(&object->object_flags, 11, state->initialize(model->animation_graph_index, definition->model_tag_index, true));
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
                    if ((placement->flags & 2) || (placement->flags & 4)) flags_set_bit(&object->object_flags, 17, false);
                    object_set_variant(result, (string_handle)placement->model_variant_override);
                    object_choose_permutations(result, placement->permutation_mask);
                    object_choose_tint_colors(result, placement->change_color_mask, placement->tint_colors);
                    object_set_vitality_limits(result, 0, 0);
                    object_update_tint_colors(result);
                    object->emblem_settings = placement->emblem_settings;
                    if (OBJECT_GET(result)->animation_state_offset != NONE) object_cancel_pose_blend(result);
                    object_refresh_nodes_and_bounds(result);
                    if (g_object_globals && *(byte *)g_object_globals)
                    {
                        if (!placement->has_location) placement->has_location = object_find_location(result, &placement->location);
                        object_add_to_clusters(result, placement->has_location ? (long)&placement->location : 0);
                    }
                    object_adjust_node_matrices(result);
                    object_wake_with_parents(result);
                    word_flags_set(&object->rigid_body_flags, 1, TEST_BIT(placement->flags, 5));
                    object_physics_add_to_world(result);
                    object_widgets_and_attachments_new(result);
                    object_dispatch_finish_creation(result);
                    long effect = definition->creation_effect.tag_index;
                    if (effect != NONE) effect_start_at_object_position(effect, &placement->owner, result, 0.0f, 0.0f, 0, 0);
                    visibility_slots_release_object(result);
                    flags_set_bit(&object->object_flags, 17, hidden);
                    object_carrier_list_insert(result);
                    /* Mask 0x2 spares any inactive object here. Mask 0x4 spares only those
                       without a cluster. */
                    if (TEST_BIT(object->object_flags, 17) && !(header->flags & 1) && (byte)objects_are_connected_to_map() &&
                        !(placement->flags & 2) &&
                        (!(placement->flags & 4) || object->location.cluster_index != NONE))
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
