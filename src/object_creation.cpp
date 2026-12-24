// @flags /O2 /arch:SSE /Gr
/* The creation of an object from its placement data: the header and the object's memory are allocated and
   filled, the blocks for its nodes, regions, colors and animation are added, and the functions of its type
   run. */

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "animation_state.h"
#include "effects.h"
#include "model_name_lookup.h"
#include "bit_vector.h"
#include "placement_identifier.h"
#include <string.h>

struct s_object_list;
extern s_object_list *g_object_globals;

struct s_object_create_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	byte *object;
};

#define OBJECT_HEADER_GET(index) (&((s_object_create_header *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_GET(index) (OBJECT_HEADER_GET(index)->object)

void __stdcall object_add_to_clusters(long object_index, long location);
void object_wake_with_parents(long object_index);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
bool object_find_location(long object_index, s_location *location);
void __stdcall object_request_deletion(long object_index);
void havok_memory_relieve_pressure();
void object_dispatch_adjust_placement(long *placement);
long __stdcall object_allocate(short size);
void __stdcall object_free(long index);
bool object_memory_append(long index, long field, short size, long alignment);
bool object_get_lightmap_models(long index, long *render_model, long *second_index);
bool object_dispatch_create(long index, long placement, long failed);
void object_dispatch_finish_creation(long index);
void object_dispatch_remove(long index);
void object_set_variant(long index, string_handle name);
void __stdcall object_choose_permutations(long index, dword mask);
void __stdcall object_choose_tint_colors(long index, dword colors, color3f const *values);
bool __stdcall object_update_tint_colors(long index);
void object_cancel_pose_blend(long index);
void object_adjust_node_matrices(long index);
void __stdcall object_physics_add_to_world(long index);
void object_widgets_and_attachments_new(long index);
void visibility_slots_release_object(long index);
void object_list_insert(long index);
long objects_are_connected_to_map();
bool havok_object_type_can_have_component(long tag);
void object_hide_or_show(long object_index, bool flag);
void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);

#define TEST_BIT(flags, bit) ((bool)(((flags) >> (bit)) & 1))

/* Sets or clears one bit of 32 flags; word_flags_set (bit_vector.h) does the same for 16. */
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Creates the object that a placement describes and returns its index, or NONE when it cannot be created. The
   placement is the data that object_placement_set_defaults fills; s_placement_defaults_ab
   (object_transforms.cpp) names its fields. An object that would be inactive from the start may be marked for
   deletion at once; its index is returned all the same. */
// @retail 0xb7b40
long __stdcall object_new_from_placement(void *creation)
{
    byte *placement = (byte *)creation;
    long result = NONE;
    bool failed = false;
    if (!(*(dword *)(placement + 0x18) & 0x10) && *(long *)placement != NONE) object_dispatch_adjust_placement((long *)placement);
    if (*(long *)placement != NONE)
    {
        byte *definition = g_tag_instances[*(long *)placement & 0xffff].bytes;
        short type = *(short *)definition;
        byte *object_type = (byte *)g_object_type_definition_table[type];
        byte *model = 0;
        long model_tag = *(long *)(definition + 0x38);
        if (model_tag != NONE) model = g_tag_instances[model_tag & 0xffff].bytes;
        if ((1 << type) & 0x1883) havok_memory_relieve_pressure();
        result = object_allocate(*(word *)(object_type + 8));
        if (result != NONE)
        {
            s_object_create_header *header = OBJECT_HEADER_GET(result);
            byte *object = (byte *)OBJECT_GET(result);
            bool animated = false;
            header->flags |= 8;
            header->type = *definition;
            *(long *)object = *(long *)placement;
            s_scenario_identifier_ab *identifier = (s_scenario_identifier_ab *)(object + 0xa4);
            /* a placement without an identifier: the object gets the next unique id of the object globals */
            if (placement[0xb] == 0xff)
            {
                /* the type is read before the counter changes, to match the original's code */
                long identifier_type = *(short *)definition;
                *(long *)((byte *)g_object_globals + 0x18) += 1;
                identifier->type = (char)identifier_type;
                identifier->source = 2;
                identifier->origin_bsp = NONE;
                identifier->unique_id = *(long *)((byte *)g_object_globals + 0x18);
                *(short *)(object + 0x1a) = NONE;
                object[0xae] = (byte)g_scenario_loaded_structure;
            }
            else
            {
                *(long *)(object + 0xa4) = *(long *)(placement + 4);
                *(long *)(object + 0xa8) = *(long *)(placement + 8);
                *(short *)(object + 0x1a) = *(short *)(placement + 0x10);
                object[0xae] = (byte)*(short *)(object + 0xa8);
            }
            *(point3f *)(object + 0x64) = *(point3f *)(placement + 0x1c);
            *(vector3f *)(object + 0x70) = *(vector3f *)(placement + 0x28);
            *(vector3f *)(object + 0x7c) = *(vector3f *)(placement + 0x34);
            *(vector3f *)(object + 0x88) = *(vector3f *)(placement + 0x40);
            *(vector3f *)(object + 0x94) = *(vector3f *)(placement + 0x4c);
            *(real *)(object + 0xa0) = *(real *)(placement + 0x58);
            flags_set_bit((dword *)(object + 4), 10, TEST_BIT(*(dword *)(placement + 0x18), 0));
            flags_set_bit((dword *)(object + 4), 9, model && *(long *)(model + 0xc) != NONE);
            long render_index, animation_index;
            flags_set_bit((dword *)(object + 4), 31, object_get_lightmap_models(result, &render_index, &animation_index));
            header->cluster_index = NONE;
            *(long *)(object + 0x28) = NONE;
            *(short *)(object + 0x2c) = NONE;
            *(short *)(object + 0x2e) = g_scenario_loaded_structure;
            *(long *)(object + 0x60) = NONE;
            object[0xb0] = placement[0x14];
            *(long *)(object + 0x14) = NONE;
            *(long *)(object + 0xc) = NONE;
            *(long *)(object + 0x10) = NONE;
            *(short *)(object + 0xac) = NONE;
            *(char *)(object + 0xaf) = NONE; /* the map item; like the model variant at 0xb1, a signed byte */
            object[0x108] = 0xff;
            object[0x109] = 0xff;
            if (definition[2] & 1) *(dword *)(object + 4) |= 0x10000;
            object_hide_or_show(result, false);
            *(short *)(object + 0xc2) = *(short *)(placement + 0x70);
            *(long *)(object + 0xc4) = *(long *)(placement + 0x68);
            *(long *)(object + 0xc8) = *(long *)(placement + 0x6c);
            *(char *)(object + 0xb1) = NONE;
            *(long *)(object + 0xcc) = NONE;
            *(short *)(object + 0xd0) = NONE;
            *(word *)(object + 0xc0) = 0;
            word_flags_set((word *)(object + 0xc0), 8, TEST_BIT(*(dword *)(placement + 0x18), 3));
            *(long *)(object + 0xb4) = NONE;
            *(long *)(object + 0xd4) = NONE;
            object[0xd8] = 0;
            *(short *)(object + 0xe0) = *(short *)(placement + 0xb0);
            *(short *)(object + 0xe2) = *(short *)(placement + 0xb2);
            /* a new object stays awake for 6 ticks, except a machine or one made in the first 6 game ticks */
            if (!((1 << header->type) & 0x80) && g_game_time_globals->game_time >= 6) object[0xb3] = 6;
            else object[0xb3] = 0;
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
                    if (temporary.initialize(*(long *)(model + 0x14), *(long *)(definition + 0x38), true))
                    {
                        animated = true;
                        orientations = !((1 << *definition) & 0x7e0);
                        if (((1 << *definition) & 0x380) && (g_tag_instances[*(long *)placement & 0xffff].bytes[0xbc] & 4)) orientations = true;
                    }
                    temporary.channels_clear_partial();
                }
            }
            /* in this order: attachments, damage states of the regions, base and current tint colors, node
               matrices, region permutations, two sets of node orientations, and the animation state */
            bool allocated = object_memory_append(result, 0x11c, (word)(*(word *)(definition + 0x94) * 8), 0) &&
                object_memory_append(result, 0x120, collision_count * 8, 0) &&
                object_memory_append(result, 0x124, (word)(*(word *)(definition + 0xac) * 0x18), 0) &&
                object_memory_append(result, 0x114, node_count * 0x34, 0) &&
                object_memory_append(result, 0x118, region_count * 10, 0) &&
                object_memory_append(result, 0x110, orientations ? node_count * 0x20 : 0, 4) &&
                object_memory_append(result, 0x10c, orientations ? node_count * 0x20 : 0, 4) &&
                object_memory_append(result, 0x128, animated ? 0x90 : 0, 0) &&
                havok_object_type_can_have_component(*(long *)placement);
            if (!allocated) failed = true;
            object = (byte *)OBJECT_GET(result);
            if (allocated)
            {
                if (animated)
                {
                    s_animation_state *state = (s_animation_state *)(object + *(short *)(object + 0x12a));
                    state->reset();
                    flags_set_bit((dword *)(object + 4), 11, state->initialize(*(long *)(model + 0x14), *(long *)(definition + 0x38), true));
                }
                else object[0xb3] = 0;
                if (*(long *)(definition + 0x94) > 0)
                    memset(object + *(short *)(object + 0x11e), 0xff, (*(short *)(object + 0x11c) / 8u) * 8);
                bool created = object_dispatch_create(result, (long)placement, (long)&failed) != 0;
                object = (byte *)OBJECT_GET(result);
                if (created)
                {
                    /* Bit 17 of the object's flags has an object deleted when it becomes inactive. Either of
                       the placement flags 2 and 4 clears it while the object is entered in the clusters; it
                       is set back below. */
                    bool hidden = TEST_BIT(*(dword *)(object + 4), 17);
                    if ((*(dword *)(placement + 0x18) & 2) || (*(dword *)(placement + 0x18) & 4)) flags_set_bit((dword *)(object + 4), 17, false);
                    object_set_variant(result, *(string_handle *)(placement + 0xc));
                    object_choose_permutations(result, *(dword *)(placement + 0xac));
                    object_choose_tint_colors(result, *(dword *)(placement + 0x74), (color3f const *)(placement + 0x78));
                    object_set_vitality_limits(result, 0, 0);
                    object_update_tint_colors(result);
                    *(long *)(object + 0x24) = *(long *)(placement + 0xa8);
                    if (*(short *)((byte *)OBJECT_GET(result) + 0x12a) != NONE) object_cancel_pose_blend(result);
                    object_refresh_nodes_and_bounds(result);
                    if (g_object_globals && *(byte *)g_object_globals)
                    {
                        if (!placement[0xb8]) placement[0xb8] = object_find_location(result, (s_location *)(placement + 0xbc));
                        object_add_to_clusters(result, placement[0xb8] ? (long)(placement + 0xbc) : 0);
                    }
                    object_adjust_node_matrices(result);
                    object_wake_with_parents(result);
                    word_flags_set((word *)(object + 0xc0), 1, TEST_BIT(*(dword *)(placement + 0x18), 5));
                    object_physics_add_to_world(result);
                    object_widgets_and_attachments_new(result);
                    object_dispatch_finish_creation(result);
                    long effect = *(long *)(definition + 0x50);
                    if (effect != NONE) effect_start_at_object_position(effect, (s_effect_owner const *)(placement + 0x68), result, 0.0f, 0.0f, 0, 0);
                    visibility_slots_release_object(result);
                    flags_set_bit((dword *)(object + 4), 17, hidden);
                    object_list_insert(result);
                    /* placement flag 2 keeps an inactive object, flag 4 only one that lies in no cluster */
                    if (TEST_BIT(*(dword *)(object + 4), 17) && !(header->flags & 1) && (byte)objects_are_connected_to_map() &&
                        !(*(dword *)(placement + 0x18) & 2) &&
                        (!(*(dword *)(placement + 0x18) & 4) || *(short *)(object + 0x2c) != NONE))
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
