// @flags /O2 /arch:SSE /Gr
/* An attached object's position and orientation are relative to a node on its parent.
   These routines keep the object's placement, physics and cluster membership in step as it
   joins or leaves a parent, moves through the map or leaves the game. */

#include "object_lifecycle.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "object_markers.h"
#include "model_name_lookup.h"
#include "matrix_transform.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <xmmintrin.h>
#include <string.h>

struct s_object_definition_view
{
	byte unknown00[2];
	byte flag0 : 1;
	byte flag1 : 1;
	byte flag2 : 1;
	byte flag3 : 1;
	byte flag4 : 1;
	byte : 3;
	byte unknown03[0x38 - 3];
	long model_index;
};

struct s_model_definition_view
{
	byte unknown00[4];
	long render_model_index;
};

struct s_object_view
{
	long definition_index;
	dword is_hidden : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	dword is_in_clusters : 1;
	dword uses_colliding_partition : 1;
	dword mirrored : 1;
	dword flag11 : 1;
	dword flag12 : 1;
	dword flag13 : 1;
	dword is_on_garbage_list : 1;
	dword : 17;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x30 - 0x18];
	point3f bounds_center;
	real bounds_radius;
	point3f world_bounding_sphere_center;
	real world_bounding_sphere_radius;
	point3f dynamic_light_sphere_center;
	real dynamic_light_sphere_radius;
	byte unknown60[0xa0 - 0x60];
	real scale;
	byte unknown0a4[0xaa - 0xa4];
	byte type;
	byte unknown0ab[0xb4 - 0xab];
	long havok_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	union
	{
		struct
		{
			word unknown0c0 : 6;
			word physics_active : 1;
			word skips_physics_on_detach : 1;
			word physics_disabled : 1;
			word : 2;
			word has_pending_collision_damage : 1;
			word : 4;
		};
		word motion_state_flags;
	};
	byte unknown0c2[0xd4 - 0xc2];
	long replication_entity_index;
	byte unknown0d8[0x10e - 0xd8];
	short root_node_offset;
	short orientations_size;
	short orientations_offset;
	short node_matrices_size;
	short node_matrices_offset;
	byte unknown118[0x11a - 0x118];
	short region_permutations_offset;
	byte unknown11c[0x12a - 0x11c];
	short animation_state_offset;
	byte unknown12c[0x154 - 0x12c];
	long unit_index;
};

struct s_object_header_view
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	s_object_view *object;
};

#define OBJECT_HEADER_GET(index) (&((s_object_header_view *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_GET(index) (OBJECT_HEADER_GET(index)->object)
#define TAG_DATA(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

bool item_is_held_in_hand(long item_index);
long render_model_marker_group_index(long render_model_index, long marker_name);
long render_model_get_group_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers, long count);
void simulation_entity_mark_changed(long index, dword mask);
void object_wake_with_parents(long object_index);
void havok_component_rigid_bodies_activate(s_havok_component *component);

void object_list_unlink(long *list, long object_index);

__declspec(noinline) void object_unlink_from_parent(long object_index);

// Takes an object out of the list of children of its parent and clears its parent.
// @retail 0xb9890
void object_unlink_from_parent(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	s_object_view *object = header->object;
	s_object_view *parent = OBJECT_GET(object->parent_index);
	object_list_unlink((long *)((byte *)parent + 0x10), object_index);
	header->flags &= 0x7f;
	object->parent_index = NONE;
	*((char *)object + 0x18) = NONE;
}

// Definition bit 4 passes marker lookup up the parent chain. Otherwise a hidden item held in hand
// uses its holder's markers, and all other objects use their own.
// @retail 0xb8ca0 standard
long __stdcall object_get_marker_source(long object_index)
{
    long result_value = 0;
	s_object_view *object = OBJECT_GET(object_index);

	if (object->parent_index != NONE)
	{
		word parent_flags = *(word const *)((byte const *)TAG_DATA(s_object_definition_view, object->definition_index) + 2);
		if ((bool)(((dword)parent_flags >> 4) & 1))
	{
		{ result_value = object_get_marker_source(object->parent_index); goto return_exit; }
	}
	}
	if (TEST_FIELD_BIT(object->is_hidden) && ((1u << object->type) & 0x1c) && item_is_held_in_hand(object_index))
		{ result_value = object->unit_index; goto return_exit; }
	{ result_value = object_index; goto return_exit; }

return_exit:
    return result_value;
}

// Finds the markers with a name on an object and returns how many. When there are none, the first marker gets
// the object's first node, and the result is 1 if no name was given and else 0. With flag set, the object's
// own markers are used even where another object stands for it (object_get_marker_source).
// @retail 0xb8d30
short object_find_markers(long object_index, long marker_name, s_object_marker *markers, short count, bool flag)
{
    long marker_object_index = object_index;
    short result = 0;

    if (!flag)
        marker_object_index = object_get_marker_source(object_index);
    if (marker_object_index != NONE)
    {
        s_object_view *object = OBJECT_GET(marker_object_index);
        long model_index = TAG_DATA(s_object_definition_view, object->definition_index)->model_index;

        if (model_index != NONE)
        {
            s_model_definition_view const *model = TAG_DATA(s_model_definition_view, model_index);
            byte const *region_permutations = (byte *)object + object->region_permutations_offset;
            transform4x3f const *field_50 = (transform4x3f *)((byte *)object + object->node_matrices_offset);
            bool mirrored = TEST_FIELD_BIT(object->mirrored);
            volatile long node_count = object->node_matrices_size / sizeof(transform4x3f);

            long marker_group_index = render_model_marker_group_index(model->render_model_index, marker_name);

            result = render_model_get_group_markers(marker_group_index, model->render_model_index,
                region_permutations, NULL, field_50, mirrored, markers, count);

        }
    }

    if (!result)
    {
        s_object_view *object = OBJECT_GET(object_index);

        markers->node_index = 0;
        markers->node_matrix.scale = 1.0f;
        markers->node_matrix.rotation.forward.i = 1.0f;
        markers->node_matrix.rotation.forward.j = 0.0f;
        markers->node_matrix.rotation.forward.k = 0.0f;
        markers->node_matrix.rotation.left.i = 0.0f;
        markers->node_matrix.rotation.left.j = 1.0f;
        markers->node_matrix.rotation.left.k = 0.0f;
        markers->node_matrix.rotation.up.i = 0.0f;
        markers->node_matrix.rotation.up.j = 0.0f;
        markers->node_matrix.rotation.up.k = 1.0f;
        markers->node_matrix.position.x = 0.0f;
        markers->node_matrix.position.y = 0.0f;
        markers->node_matrix.position.z = 0.0f;
        s_object_view *node_object = OBJECT_GET(object_index);
        markers->matrix = *(transform4x3f *)((byte *)node_object + node_object->node_matrices_offset);
        markers->scale = 0.0f;
        if (TEST_FIELD_BIT(object->mirrored))
        {
            vector3f const *left = &markers->matrix.rotation.left;
            markers->matrix.rotation.left.i = 0.0f - left->i;
            markers->matrix.rotation.left.j = 0.0f - left->j;
            markers->matrix.rotation.left.k = 0.0f - left->k;
        }
        if (!marker_name)
            result = 1;
    }
    return result;
}

// Kept out of line to match the original's code.
__declspec(noinline) void __stdcall object_set_physics_at_rest(long object_index, bool disable);
// Sets the rest flag or wakes the object and its parents. Bipeds, vehicles, machines, crates and
// creatures with an active physics component ignore rest requests and wake their rigid bodies on request.
// Only items and projectiles with a replication entity mark the change for sending.
// @retail 0xb9b90
void __stdcall object_set_physics_at_rest(long object_index, bool disable)
{
	s_object_view *object = OBJECT_GET(object_index);
	long type = OBJECT_HEADER_GET(object_index)->type;

	if (((1 << type) & 0x1883) &&
		TEST_FIELD_BIT(object->physics_active) &&
		object->havok_component_index != NONE)
	{
		if (!disable)
		{
			// Written this way to match the original's code.
			s_havok_component *const &components = (s_havok_component *)g_havok_components->data;
			havok_component_rigid_bodies_activate(&components[object->havok_component_index & 0xffff]);
		}
	}
	else if (disable)
		object->physics_disabled = true;
	if (!disable)
	{
		object->physics_disabled = false;
		object_wake_with_parents(object_index);
	}
	if ((1 << type) & 0x1c)
	{
		s_object_view *item = OBJECT_GET(object_index);
		if (item->replication_entity_index != NONE)
			simulation_entity_mark_changed(item->replication_entity_index, 0x400);
	}
	else if ((1 << type) & 0x20)
	{
		s_object_view *projectile = OBJECT_GET(object_index);
		if (projectile->replication_entity_index != NONE)
			simulation_entity_mark_changed(projectile->replication_entity_index, 0x400);
	}
}

void __stdcall object_refresh_nodes_and_bounds(long object_index);

/* a node's orientation as the animation state blends it (0x20 bytes) */
struct s_object_node_orientation
{
	real quaternion[4];
	point3f translation;
	real scale;
};

struct s_animation_state;
struct s_blend_orientation;
bool animation_state_begin_pose_blend(s_animation_state *state, real seconds, long node_count, s_blend_orientation *orientations,
	s_blend_orientation const *targets);

/* Starts a timed blend of an object's node orientations over the given seconds and wakes the object. A longer
   blend that still runs is left alone. */
// @retail 0xba350
void object_blend_node_orientations(long object_index, real seconds)
{
	s_object_view *object = OBJECT_GET(object_index);

	if (OBJECT_GET(object_index)->orientations_offset != NONE &&
		TAG_DATA(s_object_definition_view, object->definition_index)->model_index != NONE)
	{
		animation_state_begin_pose_blend((s_animation_state *)((byte *)object + object->animation_state_offset), seconds,
			object->orientations_size / sizeof(s_object_node_orientation),
			(s_blend_orientation *)((byte *)object + object->root_node_offset),
			(s_blend_orientation *)((byte *)object + object->orientations_offset));
		object_wake_with_parents(object_index);
	}
}

/* the root node in the orientations that are copied when a blend starts (their offset is at +0x10e) */
struct s_object_root_node
{
	byte unknown00[0x10];
	vector3f vector;
	real scale;
};

// Changes the scale of an object, blending from the old size over the given seconds.
// @retail 0xb7680
void object_change_scale(long object_index, real scale, real seconds)
{
	if (object_index != NONE && scale > 0.0f)
	{
		s_object_view *object = OBJECT_GET(object_index);
		real old_scale = object->scale;

		object->scale = scale;
		if (OBJECT_GET(object_index)->orientations_offset != NONE)
		{
			s_object_root_node *node;
			real ratio;

			object_blend_node_orientations(object_index, seconds);
			node = (s_object_root_node *)((byte *)object + object->root_node_offset);
			ratio = old_scale / scale;
			node->scale *= ratio;
			node->vector.i *= ratio;
			node->vector.j *= ratio;
			node->vector.k *= ratio;
		}
		object_refresh_nodes_and_bounds(object_index);
	}
}

// Tells whether the topmost parent of an object is entered in the clusters of the map.
// @retail 0xb9d20
bool object_root_is_in_clusters(long object_index)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = OBJECT_GET(object_index)->parent_index;
	}
	return (OBJECT_HEADER_GET(root_index)->flags >> 6) & 1;
}

void object_refresh_cluster_record(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags);

// Hides or shows an object, and takes its lights out of the map or puts them back.
// @retail 0xb9c60
void object_hide_or_show(long object_index, bool flag)
{
    bool const *flag_reference = &flag;
    s_object_view *object = OBJECT_GET(object_index);
    if (*flag_reference)
    {
        if (!TEST_FIELD_BIT(object->is_hidden))
        {
            if (object_root_is_in_clusters(object_index))
                object_relink_attached_lights(object_index, 1, 0, 0, false);
            object->is_hidden = true;
            object_refresh_cluster_record(object_index);
        }
    }
    else if (TEST_FIELD_BIT(object->is_hidden))
    {
        object->is_hidden = false;
        if (object_root_is_in_clusters(object_index))
            object_relink_attached_lights(object_index, 0, 1, 0, false);
        object_refresh_cluster_record(object_index);
    }
}

/* the object globals (g_object_globals); the count is of the active objects on the garbage list */
struct s_object_list_view
{
	byte unknown00[4];
	short count;
};

struct s_object_list;
extern s_object_list *g_object_globals;
void havok_object_on_activation(long object_index);

/* Makes an object without a parent active, so that it is updated, if it is in a cluster of the map. */
// @retail 0xb7290
void object_make_active(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);

	if (!(header->flags & 1) && header->cluster_index != NONE)
	{
		s_object_view *object = header->object;

		if (object->parent_index == NONE)
		{
			header->flags |= 1;
			if ((1 << header->type) & 0x1883)
				havok_object_on_activation(object_index);
			if (TEST_FIELD_BIT(object->is_on_garbage_list))
				((s_object_list_view *)g_object_globals)->count++;
		}
	}
}

void __stdcall havok_object_on_deactivation(long object_index);

__declspec(noinline) void object_make_inactive(long object_index);
// Makes an active object inactive, so that it is no longer updated.
// @retail 0xb7300
void object_make_inactive(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	if (header->flags & 1)
	{
		s_object_view *object = header->object;
		header->flags &= ~5;
		if ((1 << header->type) & 0x1883)
			havok_object_on_deactivation(object_index);
		if (TEST_FIELD_BIT(object->is_on_garbage_list))
			((s_object_list_view *)g_object_globals)->count--;
	}
}

real vector3f_normalize_get_length(vector3f *vector);
vector3f *vector3f_get_up_for_forward(vector3f const *vector, vector3f *out);

static __forceinline void object_cross_ab(vector3f const *a, vector3f const *b, vector3f *out)
{
    real k = a->i * b->j - a->j * b->i;
    real j = a->k * b->i - a->i * b->k;
    real i = a->j * b->k - a->k * b->j;
    out->i = i;
    out->j = j;
    out->k = k;
}

// Makes forward and up perpendicular unit vectors. If forward is too short, both come from the object.
// If up has no usable component perpendicular to forward, the function builds one from forward.
// @retail 0xb91d0
void object_fix_orientation_vectors(long object_index, vector3f *forward, vector3f *up)
{
    vector3f left;
    object_cross_ab(forward, up, &left);
    object_cross_ab(&left, forward, up);
    if (vector3f_normalize_get_length(forward) > 0.0f)
    {
        if (!(vector3f_normalize_get_length(up) > 0.0f))
            vector3f_get_up_for_forward(forward, up);
    }
    else
    {
        byte *object = (byte *)OBJECT_GET(object_index);
        *forward = *(vector3f *)(object + 0x70);
        *up = *(vector3f *)(object + 0x7c);
    }
}

static __forceinline void object_rotate_ab(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    out->i = matrix->rotation.up.i * z + matrix->rotation.left.i * y + matrix->rotation.forward.i * x;
    out->j = matrix->rotation.up.j * z + matrix->rotation.left.j * y + matrix->rotation.forward.j * x;
    out->k = matrix->rotation.up.k * z + matrix->rotation.left.k * y + matrix->rotation.forward.k * x;
}

// Gets the forward and up vectors of an object in the world, through the node of its parent.
// @retail 0xb9fc0
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up)
{
    s_object_view *object = OBJECT_GET(object_index);
    if (object->parent_index == NONE)
    {
        if (forward) *forward = *(vector3f *)((byte *)object + 0x70);
        if (up) *up = *(vector3f *)((byte *)object + 0x7c);
    }
    else
    {
        s_object_view *parent = OBJECT_GET(object->parent_index);
        long node = *(signed char *)((byte *)object + 0x18);
        transform4x3f *matrix = (transform4x3f *)((byte *)parent + *(short *)((byte *)parent + 0x116) + node * 0x34);
        if (forward) object_rotate_ab(matrix, (vector3f *)((byte *)object + 0x70), forward);
        if (up) object_rotate_ab(matrix, (vector3f *)((byte *)object + 0x7c), up);
    }
}

void unit_push_off_parent(long object_index);
void object_detach_from_parent(long object_index);

void __stdcall object_detach_by_type(long object_index);

__declspec(noinline) void __stdcall object_detach_by_type(long object_index);
// Detaches an object from its parent, if it has one; bipeds and vehicles are pushed off it.
// @retail 0xb9a50
void __stdcall object_detach_by_type(long object_index)
{
    s_object_view *object = OBJECT_GET(object_index);
    if (object->parent_index != NONE)
    {
        if ((1 << object->type) & 3)
            unit_push_off_parent(object_index);
        else
            object_detach_from_parent(object_index);
    }
}

extern void (__stdcall *g_object_deletion_callback_table[8])(long object_index);
void __stdcall object_request_deletion(long object_index);

// Marks an object and its children for deletion and tells the other systems about it. On a client, children
// that the host replicates are detached instead and stay.
// @retail 0xb83b0
void __stdcall object_prepare_for_freeing(long object_index, bool unused)
{
    s_object_view *object = OBJECT_GET(object_index);
    object_request_deletion(object_index);
    for (dword i = 0; i < 8; i++)
        g_object_deletion_callback_table[i](object_index);
    long child = *(long *)((byte *)object + 0x10);
    while (child != NONE)
    {
        s_object_view *attached_object = OBJECT_GET(child);
        long next = *(long *)((byte *)attached_object + 0xc);
        bool attached = false;
        if (g_current_game_options->mode == 4)
            attached = attached_object->replication_entity_index != NONE;
        if (attached)
            {
                if (attached_object->parent_index != NONE)
                {
                    if ((1 << attached_object->type) & 3)
                        unit_push_off_parent(child);
                    else
                        object_detach_from_parent(child);
                }
            }
        else
            object_prepare_for_freeing(child, false);
        child = next;
    }
}

void __stdcall object_remove_from_clusters(long object_index);
void object_widgets_delete(long object_index);
dword object_attachments_release(long object_index);
void havok_memory_relieve_pressure();
void havok_object_detach(long object_index);
void havok_recover_pending_islands();
void object_dispatch_remove(long object_index);
void __stdcall object_free(long object_index);

// Frees an object and its children, with their widgets, attachments and physics.
// @retail 0xb8460
void __stdcall object_free_with_children(long object_index, bool detach)
{
    s_object_view *object = OBJECT_GET(object_index);
    if (detach)
    {
        if (object->parent_index != NONE)
            object_unlink_from_parent(object_index);
        object_make_inactive(object_index);
        if (TEST_FIELD_BIT(object->is_in_clusters))
            object_remove_from_clusters(object_index);
    }
    object_widgets_delete(object_index);
    object_attachments_release(object_index);
    long child = *(long *)((byte *)object + 0x10);
    while (child != NONE)
    {
        long next = *(long *)((byte *)OBJECT_GET(child) + 0xc);
        object_free_with_children(child, false);
        child = next;
    }
    bool physics = TEST_FIELD_BIT(OBJECT_GET(object_index)->physics_active);
    if (physics)
        havok_memory_relieve_pressure();
    havok_object_detach(object_index);
    if (physics)
    {
        havok_recover_pending_islands();
        havok_memory_relieve_pressure();
    }
    object_dispatch_remove(object_index);
    object_free(object_index);
}

void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags);
void __stdcall object_place_relative_to_matrix(long object_index, transform4x3f const *matrix);
void __stdcall object_add_to_clusters(long object_index, long location);
void __stdcall object_physics_add_to_world(long object_index);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

// Detaches an object from its parent, keeping its place in the world and the velocity of the parent.
// @retail 0xb9a90
void object_detach_from_parent(long object_index)
{
    s_object_view *object = OBJECT_GET(object_index);
    s_object_view *parent = OBJECT_GET(object->parent_index);
    bool connected = object_root_is_in_clusters(object->parent_index);
    s_object_view *node_parent = OBJECT_GET(*(long volatile *)&object->parent_index);
    long node_offset = *(char *)((byte *)object + 0x18) * sizeof(transform4x3f);
    transform4x3f const *matrix = (transform4x3f *)((byte *)node_parent + node_offset + node_parent->node_matrices_offset);
    if (connected)
        object_relink_attached_lights(object_index, 1, 0, 0, false);
    object_unlink_from_parent(object_index);
    object_place_relative_to_matrix(object_index, matrix);
    if (connected)
        object_add_to_clusters(object_index, 0);
    if (!TEST_FIELD_BIT(object->skips_physics_on_detach) && !((1 << OBJECT_HEADER_GET(object_index)->type) & 0x80))
        object_physics_add_to_world(object_index);
    object_change_velocities_and_wake(object_index, (vector3f *)((byte *)parent + 0x88), (vector3f *)((byte *)parent + 0x94));
    object_make_active(object_index);
    object_wake_with_parents(object_index);
    *(dword *)((byte *)object + 4) &= ~0x4000000;
}

struct s_object_link_owner;
struct s_object_link_iterator
{
    s_object_link_owner const *owner;
    long index;
};
void unit_locate_head(long unit_index, point3f *position);
short object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator);
short object_cluster_walk_advance(s_object_link_iterator *iterator);
real unit_zoom_level_scale(long unit_index, short field_240);

static __forceinline long object_query_next_ab(s_record_pool *data, long index)
{
    return data_datum_index(data, record_pool_get_next_used_index(data, index == NONE ? 0 : (index & 0xffff) + 1));
}

// Tests visibility for cleanup in the root's visible clusters. Zoom reduces the distance used for the
// radius and range tests. Beyond the radius, the object must lie within 45 degrees of aim plus its
// angular radius and within 1.2 times model range (40 units for nonpositive range, zero without a model).
// @retail 0xbba80
bool object_is_seen_by_player(long object_index)
{
    bool result = false;
    {
        long root = NONE;
        long index = object_index;
        while (index != NONE)
        {
            root = index;
            index = *(long *)((byte *)OBJECT_GET(index) + 0x14);
        }
        s_object_header_view *header = OBJECT_HEADER_GET(root);
        byte *root_object = (byte *)header->object;
        if (!(((byte *)header)[2] & 1) || !(bool)((*(dword *)(root_object + 4) >> 8) & 1) || (bool)((*(dword *)(root_object + 4) >> 18) & 1))
            goto done;
        s_object_link_iterator links;
        dword const *visible_clusters = (dword const *)((byte *)g_current_game_options + 0x1138);
        short cluster = object_cluster_walk_begin(root, &links);
        while (cluster != NONE)
        {
            if (bit_vector_test(visible_clusters, cluster))
            {
                byte *object = (byte *)OBJECT_GET(object_index);
                s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
                s_object_definition *const &kept_definition = definition;
                long model_index = kept_definition->model_tag_index;
                real radius_squared = *(real *)(object + 0x3c) * *(real *)(object + 0x3c);
                real range_squared;
                if (model_index != NONE)
                {
                    byte *model = g_tag_instances[model_index & 0xffff].bytes;
                    byte *const &kept_model = model;
                    real range = *(real *)(kept_model + 0x28);
                    if (range > 0.0f)
                    {
                        range *= 1.2f;
                        range_squared = range * range;
                    }
                    else
                        range_squared = 1600.0f;
                }
                else
                    range_squared = 0.0f;
                long player_index = object_query_next_ab(g_player_records, NONE);
                while (player_index != NONE)
                {
                    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
                    long unit_index = *(long *)(player + 0x2c);
                    if (unit_index != NONE)
                    {
                        point3f position;
                        unit_locate_head(unit_index, &position);
                        point3f *centre = (point3f *)(object + 0x30);
                        vector3f offset;
                        offset.i = centre->x - position.x;
                        offset.j = centre->y - position.y;
                        offset.k = centre->z - position.z;
                        real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
                        byte *unit = (byte *)OBJECT_GET(*(long *)(player + 0x2c));
                        long zoom_index = *(signed char *)(unit + 0x240);
                        real zoom = unit_zoom_level_scale(*(long *)(player + 0x2c), zoom_index);
                        if (zoom > 0.0001f)
                            distance_squared /= zoom * zoom;
                        if (distance_squared < radius_squared)
                        {
                            result = true;
                            goto done;
                        }
                        if (distance_squared < range_squared)
                        {
                            offset.i = centre->x - position.x;
                            offset.j = centre->y - position.y;
                            offset.k = centre->z - position.z;
                            vector3f *forward = (vector3f *)((byte *)OBJECT_GET(*(long *)(player + 0x2c)) + 0x15c);
                            real distance = vector3f_normalize_get_length(&offset);
                            real angle = (real)atan2((double)*(real *)(object + 0x3c), (double)distance) + 0.7853981852531433f;
                            if (offset.k * forward->k + offset.j * forward->j + offset.i * forward->i > cos((double)angle))
                            {
                                result = true;
                                goto done;
                            }
                        }
                    }
                    player_index = object_query_next_ab(g_player_records, player_index);
                }
                break;
            }
            cluster = object_cluster_walk_advance(&links);
        }
    }
done:
    return result;
}

bool __stdcall havok_component_bounding_sphere_get(s_havok_component *component, point3f *center, real *radius);
void __stdcall object_remove_from_clusters(long object_index);
void __stdcall object_add_to_clusters(long object_index, long unknown);

static __forceinline transform4x3f const *object_attachment_node_transforms(byte const *object)
{
    return (transform4x3f const *)(object + *(short const *)(object + 0x116));
}

// Updates the bounds, using rigid bodies for active crates when available. Definition bit 12 selects
// the light sphere for cluster tests. A center shift over 0.1 units or any radius change renews cluster
// membership and returns true. Objects outside the clusters always update and return true without joining.
// @retail 0xbdef0
bool __stdcall object_update_bounding_sphere(long object_index)
{
    s_object_view *object = OBJECT_GET(object_index);
    s_object_definition const *definition = TAG_DATA(s_object_definition const, object->definition_index);
    bool active = (bool)((*(dword *)((byte *)object + 4) >> 8) & 1);
    real *bounds_radius = &object->bounds_radius;
    bool from_physics = false;
    if (object->havok_component_index != NONE && ((1 << object->type) & 0x800) && TEST_FIELD_BIT(object->physics_active))
    {
        from_physics = havok_component_bounding_sphere_get(havok_component_get(object->havok_component_index), &object->bounds_center, bounds_radius);
    }
    if (!from_physics)
    {
        transform4x3f const *matrix = object_attachment_node_transforms((byte const *)OBJECT_GET(object_index));
        point3f center;
        real_point3d_set(&center, definition->bounding_offset.x,
            definition->bounding_offset.y, definition->bounding_offset.z);
        point3f *output_center = &object->bounds_center;
        if (matrix->scale != 1.0f)
        {
            center.x *= matrix->scale;
            center.y *= matrix->scale;
            center.z *= matrix->scale;
        }
        output_center->x = matrix->up.i * center.z + matrix->left.i * center.y +
            matrix->forward.i * center.x + matrix->position.x;
        output_center->y = matrix->up.j * center.z + matrix->left.j * center.y +
            matrix->forward.j * center.x + matrix->position.y;
        output_center->z = matrix->up.k * center.z + matrix->left.k * center.y +
            matrix->forward.k * center.x + matrix->position.z;
        *bounds_radius = object->scale * definition->cull_radius;
    }
    if (definition->dynamic_light_sphere_radius > 0.0f)
    {
        point3f *secondary_center = &object->dynamic_light_sphere_center;
        point3f const *offset = &definition->dynamic_light_sphere_offset;
        point3f *primary_center = &object->bounds_center;
        secondary_center->x = primary_center->x + offset->x;
        secondary_center->y = primary_center->y + offset->y;
        secondary_center->z = primary_center->z + offset->z;
        object->dynamic_light_sphere_radius = object->scale * definition->dynamic_light_sphere_radius;
    }
    else
    {
        object->dynamic_light_sphere_center = object->bounds_center;
        object->dynamic_light_sphere_radius = object->bounds_radius;
    }
    point3f center;
    real radius;
    if ((bool)(((dword)definition->flags >> 12) & 1))
    {
        center = object->dynamic_light_sphere_center;
        radius = object->dynamic_light_sphere_radius;
    }
    else
    {
        center = object->bounds_center;
        radius = object->bounds_radius;
    }
    bool moved = true;
    if (active)
    {
        vector3f delta;
        delta.i = center.x - object->world_bounding_sphere_center.x;
        delta.j = center.y - object->world_bounding_sphere_center.y;
        delta.k = center.z - object->world_bounding_sphere_center.z;
        moved = ((delta.k * delta.k + delta.i * delta.i) + delta.j * delta.j > 0.1f * 0.1f ||
            object->world_bounding_sphere_radius != radius);
    }
    if (moved)
    {
        if (active)
            object_remove_from_clusters(object_index);
        object->world_bounding_sphere_center = center;
        object->world_bounding_sphere_radius = radius;
        if (active)
            object_add_to_clusters(object_index, 0);
        return true;
    }
    return false;
}

void object_dispatch_physics_detached(long object_index);
void __stdcall havok_object_attach(long object_index);

// Stops an object that was moved at once and builds its physics again at the new place.
// @retail 0xb73b0
void object_reset_after_teleport(long object_index)
{
    vector3f const *velocity = g_real_math_zero_vector3d;
    object_change_velocities_and_wake(object_index, velocity, velocity);
    object_set_physics_at_rest(object_index, false);
    bool active = TEST_FIELD_BIT(OBJECT_GET(object_index)->physics_active);
    if (active) havok_memory_relieve_pressure();
    havok_object_detach(object_index);
    if (active)
    {
        havok_recover_pending_islands();
        havok_memory_relieve_pressure();
    }
    object_dispatch_physics_detached(object_index);
    havok_memory_relieve_pressure();
    havok_object_attach(object_index);
    havok_recover_pending_islands();
    havok_memory_relieve_pressure();
}

void cluster_partition_remove(s_cluster_partition *partition, long data_index, long *first_cluster_reference);

// Takes an object and its lights out of the clusters of the map.
// @retail 0xb87b0
void __stdcall object_remove_from_clusters(long object_index)
{
    s_object_header_view *header = OBJECT_HEADER_GET(object_index);
    s_object_view *object = header->object;
    object_relink_attached_lights(object_index, 1, 0, 0, false);
    s_cluster_partition *partition = TEST_FIELD_BIT(object->uses_colliding_partition)
        ? &g_partition_colliding_storage
        : &g_partition_noncolliding_storage;
    cluster_partition_remove(partition, object_index, (long *)((byte *)object + 0x60));
    object->is_in_clusters = false;
    header->flags &= ~0x40;
}

struct s_object_link_owner
{
    long *cluster_first_data_references;
    s_record_pool *data_references;
    s_record_pool *cluster_references;
};
struct s_object_cluster_link
{
    short salt;
    short unknown02;
    short cluster;
    short unknown06;
    long next;
};

#include "object_queries.h"
void object_set_position_and_axes(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, s_location const *location, bool unknown);

struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);

// A clear path to an object already in a cluster succeeds without moving it. Otherwise the object
// moves to the trace position if that position has a cluster, or the function returns false.
// @retail 0xbc1d0
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index)
{
    s_object_view *object = OBJECT_GET(object_index);
    vector3f displacement;
    byte collision_storage[0x5c];
    s_location *collision_location = (s_location *)(collision_storage + 0x1c);
    *(short *)(collision_storage + 0x24) = NONE;
    displacement.i = *(real *)((byte *)object + 0x64) - point->x;
    displacement.j = *(real *)((byte *)object + 0x68) - point->y;
    bool result = false;
    displacement.k = *(real *)((byte *)object + 0x6c) - point->z;
    if (!collision_trace_line(0x20800005, point, &displacement, object_index, ignore_unit_index, (s_collision_test_result *)collision_storage)
        && *(short *)((byte *)object + 0x2c) != NONE)
        result = true;
    else if (collision_location->cluster_index != NONE)
    {
        object_set_position_and_axes(object_index, (point3f *)(collision_storage + 8), 0, 0, collision_location, false);
        result = true;
    }
    return result;
}

bool object_or_parent_hidden(long object_index);
void object_refresh_cluster_record(long object_index);
void __stdcall scenery_unregister(long object_index);
void object_release_scenario_name(long object_index);
void game_engine_release_map_item(long object_index, long slot);
void __stdcall object_list_erase(long object_index);
void object_list_update(long object_index, bool add, long delta);
void simulation_object_release_entity(long object_index);
void object_interpolated_values_clear_all(long object_index);

#include "unit_hit.h"
struct s_melee_damage_message
{
    long damage_definition_index, breakable_surface_slot, geometry_instance_index, surface_index;
    short material_index;
    short unknown12;
    real amount;
    byte kind;
    byte unknown19[3];
};
bool simulation_unit_is_local_on_client(long object_index, long flag);
void __stdcall simulation_event_send_excluding_player(long player, long type, long count, long objects, long size, void const *data, long timeout);

// Reports to the host, from a client, what the melee attack of a local player hit.
// @retail 0xa9260
void __stdcall simulation_event_request_melee_damage(long unit_index, s_unit_melee_hit const *hit, long value)
{
    if (!simulation_unit_is_local_on_client(unit_index, true)) return;
    bool missing = false;
    if (hit->object_index == NONE)
    {
        if (hit->bsp_surface_index == NONE) return;
    }
    else missing = OBJECT_GET(hit->object_index)->replication_entity_index == NONE;
    if (missing) return;
    long objects[2] = { unit_index, hit->object_index };
    s_melee_damage_message event;
    memset(&event, 0, sizeof(event));
    event.damage_definition_index = value;
    event.breakable_surface_slot = hit->shatter_bit_slot;
    event.geometry_instance_index = hit->level_instance_slot;
    event.surface_index = hit->bsp_surface_index;
    event.material_index = hit->material_index;
    event.amount = hit->damage_scale;
    event.kind = hit->damage_reporting_type;
    simulation_event_send_excluding_player(NONE, _simulation_event_melee_damage, 2, (long)objects, sizeof(event), &event, g_network_configuration.simulation_event_settings[_simulation_event_melee_damage].send_timeout);
}

int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

static __forceinline void b98e0_basis(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
    out->scale = 1.0f;
    out->forward = *forward;
    real k = up->i * forward->j - up->j * forward->i;
    real j = up->k * forward->i - up->i * forward->k;
    real i = up->j * forward->k - up->k * forward->j;
    out->left.i = i;
    out->left.j = j;
    out->left.k = k;
    out->up = *up;
    out->position.x = 0.0f;
    out->position.y = 0.0f;
    out->position.z = 0.0f;
}

static __forceinline void b98e0_translation(transform4x3f *out, point3f const *position)
{
    out->scale = 1.0f;
    out->forward.i = 1.0f;
    out->forward.j = 0.0f;
    out->forward.k = 0.0f;
    out->left.i = 0.0f;
    out->left.j = 1.0f;
    out->left.k = 0.0f;
    out->up.i = 0.0f;
    out->up.j = 0.0f;
    out->up.k = 1.0f;
    out->position = *position;
}

// Moves an object to where the given matrix takes its own position and orientation.
// @retail 0xb98e0
void __stdcall object_place_relative_to_matrix(long object_index, transform4x3f const *matrix)
{
    s_object_view *object = OBJECT_GET(object_index);
    transform4x3f translation;
    b98e0_translation(&translation, (point3f *)((byte *)object + 0x64));
    transform4x3f orientation;
    b98e0_basis(&orientation, (vector3f *)((byte *)object + 0x70), (vector3f *)((byte *)object + 0x7c));
    transform4x3f result;
    matrix4x3_concatenate(matrix, &translation, &result);
    matrix4x3_concatenate(&result, &orientation, &result);
    object_set_position_and_axes(object_index, &result.position, &result.forward, &result.up, 0, false);
}

#include "object_iterator.h"
#include "object_queries.h"
#include <string.h>
struct s_object_list;
extern s_object_list *g_object_globals;
void lights_disconnect_unattached();
void object_dispatch_structure_unloading(long object_index);

// Makes all objects inactive and takes them out of the clusters before the structure is unloaded.
// @retail 0xb6c50
void objects_leave_structure_bsp()
{
    struct s_object_flags
    {
        dword unknown00;
        dword unknown0 : 8;
        dword is_in_clusters : 1;
        dword unknown9 : 5;
        dword is_on_garbage_list : 1;
        dword unknown15 : 17;
    };
    lights_disconnect_unattached();
    struct
    {
        byte *object;
        s_object_table_cursor iterator;
    } iteration;
    iteration.iterator.signature = 0x86868686;
    iteration.iterator.type_mask = NONE;
    iteration.iterator.flags = 0;
    iteration.iterator.index = 0;
    iteration.iterator.object_index = NONE;
    iteration.object = (byte *)object_advance_walk(&iteration.iterator);
    while (iteration.object)
    {
        long index = iteration.iterator.object_index;
        s_object_header_view *header = OBJECT_HEADER_GET(index);
        byte flags = OBJECT_HEADER_GET(index)->flags;
        if (flags & 1)
        {
            byte *current = (byte *)OBJECT_GET(index);
            header->flags = flags & ~5;
            if ((1 << header->type) & 0x1883) havok_object_on_deactivation(index);
            if ((bool)((s_object_flags *)current)->is_on_garbage_list) --*(short *)((byte *)g_object_globals + 4);
        }
        if ((bool)((s_object_flags *)iteration.object)->is_in_clusters) object_remove_from_clusters(index);
        object_dispatch_structure_unloading(index);
        *(short *)((byte *)header + 4) = NONE;
        *(long *)(iteration.object + 0x28) = NONE;
        *(short *)(iteration.object + 0x2c) = NONE;
        *(short *)(iteration.object + 0x2e) = g_scenario_loaded_structure;
        iteration.object = (byte *)object_advance_walk(&iteration.iterator);
    }
    *(byte *)g_object_globals = 0;
}

struct s_partition_location;
struct s_object_partition_record_ab
{
    short type;
    word flags;
    point3f centre;
    real radius;
};
void object_build_cluster_record(long object_index, s_object_partition_record_ab *record);
void location_find_for_position(s_location *location, point3f const *point);
void cluster_partition_add(dword const *bits, s_cluster_partition *partition, long data_index,
    long *first_cluster_reference, point3f const *point, real radius, s_partition_location const *location,
    long payload_size, void const *payload, bool *overflow);
bool object_is_in_clusters(long object_index, dword const *clusters);
bool simulation_object_is_client_copy(long object_index);
void __stdcall object_request_deletion(long object_index);
void __stdcall havok_object_attach_recursive(long parent_index, long object_index);

// Links the object to clusters reached by its sphere (all clusters for bit 21) and updates activity.
// Outside active clusters, bit 17 requests deletion unless this is a client copy.
// The first valid cluster triggers physics attachment for the object and its children.
// @retail 0xb8600
void __stdcall object_add_to_clusters(long object_index, long supplied_location)
{
    s_object_header_view *header = OBJECT_HEADER_GET(object_index);
    byte *object = (byte *)header->object;
    struct s_object_delete_inactive_flag { unsigned long : 17; unsigned long delete_when_inactive : 1; };
    bool unplaced = *(short *)((byte *)header + 4) == NONE;
    s_location local_location;
    s_location const *location = (s_location const *)supplied_location;
    if (!location)
    {
        location_find_for_position(&local_location, (point3f *)(object + 0x40));
        location = &local_location;
        if (*(short *)((byte *)&local_location + 4) == NONE)
            location_find_for_position(&local_location, (point3f *)(object + 0x64));
    }
    if (*(short const *)((byte const *)location + 4) != NONE)
    {
        *(s_location *)(object + 0x28) = *location;
        *(short *)((byte *)header + 4) = *(short *)(object + 0x2c);
        *(dword *)(object + 4) &= ~0x40000;
    }
    else *(dword *)(object + 4) |= 0x40000;
    dword cluster_bits[16];
    dword *bits = 0;
    if ((bool)((*(dword *)(object + 4) >> 21) & 1))
    {
        long size = (*(long *)((byte *)g_loaded_level_section + 0x9c) + 31) >> 5;
        memset(cluster_bits, 0xff, size * sizeof(dword));
        bits = cluster_bits;
    }
    s_object_partition_record_ab record;
    object_build_cluster_record(object_index, &record);
    s_cluster_partition *partition = TEST_FIELD_BIT(((s_object_view *)object)->uses_colliding_partition) ?
        (s_cluster_partition *)&g_partition_colliding_storage :
        (s_cluster_partition *)&g_partition_noncolliding_storage;
    bool overflow;
    cluster_partition_add(bits, partition, object_index, (long *)(object + 0x60),
        (point3f *)(object + 0x40), *(real *)(object + 0x4c), (s_partition_location *)(object + 0x28),
        sizeof(record), &record, &overflow);
    *(dword *)(object + 4) |= 0x100;
    header->flags |= 0x40;
    object_relink_attached_lights(object_index, 0, 1, 0, false);
    if (object_is_in_clusters(object_index, (dword *)((byte *)g_current_game_options + 0x11b8)))
        object_make_active(object_index);
    else if (TEST_FIELD_BIT(((s_object_delete_inactive_flag *)(object + 4))->delete_when_inactive) && !simulation_object_is_client_copy(object_index))
        object_request_deletion(object_index);
    else object_make_inactive(object_index);
    if (unplaced && *(short *)((byte *)header + 4) != NONE)
    {
        havok_memory_relieve_pressure();
        havok_object_attach_recursive(object_index, object_index);
        havok_recover_pending_islands();
        havok_memory_relieve_pressure();
    }
}

long __stdcall light_create_for_attachment(long tag_index, long object_index, short node_index, long name, short value);
long looping_sound_new_attached(long tag_index, long object_index, short marker_index, long value);
long effect_new_as_object_attachment(long object_index, long tag_index, long unknown34, long unknown38, short unknown3c);
long contrail_create_for_attachment(long object_index, short marker_index, long tag_index);

// Creates the lights, looping sounds, effects and contrails that the definition attaches to an object. The
// tag groups tested are 'MGS2', 'lens' and 'tdtl' (kind 5, for which nothing is created here), 'effe',
// 'cont', 'lsnd' and 'ligh'.
// @retail 0xbeca0
void __stdcall object_start_attachments(long object_index)
{
    byte *object = (byte *)OBJECT_GET(object_index);
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    if (*(long *)(definition + 0x94) > 0)
    {
        byte *attachments = object + *(short *)(object + 0x11e);
        for (long i = 0; i < *(long *)(definition + 0x94); ++i)
        {
            byte *entry = *(byte **)(definition + 0x98) + i * 0x18;
            short kind = NONE;
            long index = kind;
            long tag = *(long *)(entry + 4);
            if (tag != NONE)
            {
                switch (*(dword *)entry)
                {
                case 0x4d475332: case 0x6c656e73: case 0x7464746c: kind = 5; break;
                case 0x65666665: kind = 2; break;
                case 0x636f6e74: kind = 3; break;
                case 0x6c736e64: kind = 1; break;
                case 0x6c696768: kind = 0; break;
                }
            }
            switch (kind)
            {
            case 0:
                index = light_create_for_attachment(tag, object_index, (short)i, *(long *)(entry + 0x10), *(word *)(entry + 0xc));
                if (index != NONE) *(dword *)(object + 4) |= 0x10;
                break;
            case 1:
                index = looping_sound_new_attached(tag, object_index, (short)i, *(long *)(entry + 0x10));
                if (index != NONE) *(dword *)(object + 4) |= 0x20;
                break;
            case 2:
                index = effect_new_as_object_attachment(object_index, tag, *(long *)(entry + 0x10), *(long *)(entry + 0x14), *(word *)(entry + 0xc));
                break;
            case 3: index = contrail_create_for_attachment(object_index, (short)i, tag); break;
            }
            attachments[i * 8] = (byte)kind;
            *(long *)(attachments + i * 8 + 4) = index;
        }
    }
}

bool object_find_location(long object_index, s_location *location);
void object_dispatch_structure_loaded(long object_index);
void objects_match_baked_lighting();
void lights_connect_unattached();
void havok_object_sync_body_placement(long object_index, bool position_unchanged, bool force);

// Adds parentless objects to the new structure's clusters unless their placement is hidden.
// Restores baked lighting and reconnects unattached lights after notifying the objects.
// @retail 0xb6bb0
void objects_enter_structure_bsp()
{
    struct s_object_flags
    {
        dword unknown00;
        dword unknown0 : 7;
        dword is_placement_hidden : 1;
        dword unknown8 : 24;
    };
    *(byte *)g_object_globals = 1;
    struct
    {
        byte *object;
        s_object_table_cursor iterator;
    } iteration;
    iteration.iterator.signature = 0x86868686;
    iteration.iterator.type_mask = NONE;
    iteration.iterator.flags = 0;
    iteration.iterator.index = 0;
    iteration.iterator.object_index = NONE;
    iteration.object = (byte *)object_advance_walk(&iteration.iterator);
    while (iteration.object)
    {
        long index = iteration.iterator.object_index;
        if (*(long *)(iteration.object + 0x14) == NONE && !((bool)((s_object_flags *)iteration.object)->is_placement_hidden))
        {
            s_location location;
            object_find_location(index, &location);
            object_add_to_clusters(index, (long)&location);
        }
        object_dispatch_structure_loaded(index);
        iteration.object = (byte *)object_advance_walk(&iteration.iterator);
    }
    objects_match_baked_lighting();
    lights_connect_unattached();
}

bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition);

int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);

// Moves and turns the object so its marker matches the target position and orientation.
// @retail 0xb92d0
void object_move_by_marker(long object_index, s_object_marker const *old_parent, transform4x3f const *new_parent)
{
    byte *object = (byte *)OBJECT_GET(object_index);
    transform4x3f local, inverse;
    matrix4x3_from_position_and_axes(&local, (point3f *)(object + 0x64), (vector3f *)(object + 0x70),
        (vector3f *)(object + 0x7c));
    matrix4x3_invert(&local, &inverse);
    matrix4x3_concatenate(&inverse, &old_parent->matrix, &inverse);
    matrix4x3_invert(&inverse, &inverse);
    matrix4x3_concatenate(new_parent, &inverse, &local);
    vector3f forward = local.forward, up = local.up;
    object_fix_orientation_vectors(object_index, &forward, &up);
    object_set_placement(object_index, &local.position, &forward, &up, 0, true, true, false, false);
}

#include "animation_state.h"
#include "effects.h"
void object_dispatch_adjust_placement(long *placement);
long __stdcall object_allocate(short size);
void __stdcall object_free(long index);
bool object_memory_append(long index, long field, short size, long alignment);
// The last output receives the animation tag index when both tags exist.
bool object_get_lightmap_models(long index, long *render_model, long *arg_0e6cbc_2);
void object_refresh_cluster_record(long index);
bool object_dispatch_create(long index, long placement, long failed);
void object_dispatch_finish_creation(long index);
void object_dispatch_remove(long index);
void object_set_variant(long index, string_handle name);
void __stdcall object_choose_permutations(long index, dword mask);
void __stdcall object_choose_tint_colors(long index, dword colors, color3f const *values);
long object_get_damage_info(long index);
bool __stdcall object_update_tint_colors(long index);
void object_cancel_pose_blend(long index);
void object_adjust_node_matrices(long index);
void __stdcall object_physics_add_to_world(long index);
void object_widgets_and_attachments_new(long index);
void visibility_slots_release_object(long index);
void object_list_insert(long index);
long objects_are_connected_to_map();
bool havok_object_type_can_have_component(long tag);

struct s_entity_info
{
	long placement_index;
	long definition_index;
	union
	{
		long field8;
		byte byte8;
		byte unknown08[8];
	};
	union
	{
		long identifier;
		byte vehicle_data[0x20];
	};
};
void object_release_scenario_name(long index);
void object_store_velocities(long index, vector3f const *linear, vector3f const *angular, bool skip_update);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
#include "object_markers.h"
struct s_scenario_object_placement;
struct s_scenario_block;
struct s_object_placement_data;
struct s_effect_object_placement;
long __stdcall object_new_from_placement(void *creation);
extern long *g_object_indices_by_name;
bool object_placement_build_from_scenario(s_scenario_block *palette, long type, long index,
    s_scenario_object_placement const *datum, bool enabled, s_object_placement_data *data);
bool simulation_object_can_create_here(s_effect_object_placement *data);
void object_dispatch_place(long index, long datum);
void object_claim_scenario_name(long object_index, short name_index);
void __stdcall simulation_object_create_entities(long index);
long object_find_by_identifier(long const *unique_id);
void simulation_object_delete_keep_entity(long index);

// Creates the object of a scenario placement, unless its name is in use, and replicates it.
// @retail 0xbf0f0
long object_create_from_scenario(s_scenario_object_placement const *datum, long type, long index,
    s_scenario_block *palette, bool test_placement, bool enabled)
{
    long result = NONE;
    short name;
    byte creation[0xc4];
    byte const *fields = (byte const *)datum;
    if (*(short *)fields == NONE) goto done;
    name = *(short *)(fields + 2);
    if (name != NONE && name >= 0 && name < 0x280 && g_object_indices_by_name[name] != NONE) goto done;
    if (!object_placement_build_from_scenario(palette, type, index, datum, enabled, (s_object_placement_data *)creation)) goto done;
    if (test_placement && !simulation_object_can_create_here((s_effect_object_placement *)creation)) goto done;
    result = object_new_from_placement(creation);
    if (result != NONE)
    {
        object_dispatch_place(result, (long)datum);
        if (*(short *)(fields + 2) != NONE) object_claim_scenario_name(result, *(short *)(fields + 2));
        simulation_object_create_entities(result);
    }
done:
    return result;
}

/* Creates the scenario object that a name refers to and returns its index, or NONE when the name has no
   placement or its object exists already. With force, an existing object first loses the name and gets a new
   identifier, so that a second one can be made. The definition is read twice to match the original's code. */
// @retail 0xbb670
long __stdcall object_create_by_scenario_name(short name_index, bool force)
{
    long existing = name_index >= 0 && name_index < 0x280 ? g_object_indices_by_name[name_index] : NONE;
    long result = NONE;
    if (force && existing != NONE)
    {
        s_object_header_view *header = OBJECT_HEADER_GET(existing);
        byte *object = (byte *)header->object;
        long type = header->type;
        object_release_scenario_name(existing);
        *(short *)(object + 0x1a) = NONE;
        *(long *)((byte *)g_object_globals + 0x18) += 1;
        object[0xaa] = (byte)type;
        object[0xab] = 2;
        *(short *)(object + 0xa8) = NONE;
        *(long *)(object + 0xa4) = *(long *)((byte *)g_object_globals + 0x18);
        object[0xb0] = 0;
    }
    else if (existing != NONE) return result;
    byte *scenario = (byte *)g_scenario;
    byte *name = *(byte **)(scenario + 0x4c) + name_index * 0x24;
    short placement_index = *(short *)(name + 0x22);
    if (placement_index != NONE)
    {
        long type = *(short *)(name + 0x20);
        long palette_offset = *(short *)((byte *)g_object_type_definition_table[type] + 0xc);
        byte *definition = (byte *)g_object_type_definition_table[*(short *)(name + 0x20)];
        long placement_size = *(short *)(definition + 0xe);
        long placement_offset = *(short *)(definition + 0xa);
        byte *placements = *(byte **)(scenario + placement_offset + 4);
        byte *datum = placements + placement_index * placement_size;
        result = object_create_from_scenario((s_scenario_object_placement *)datum,
            type, placement_index, (s_scenario_block *)(scenario + palette_offset), true, false);
    }
    return result;
}

// Deletes the object with the placement's identifier before checking the palette, keeping its entity.
// Creates a replacement only if the palette entry matches the received definition.
// @retail 0xa73b0
long __stdcall simulation_object_create_from_scenario(s_entity_info *info)
{
    long type = *(short *)g_tag_instances[info->definition_index & 0xffff].bytes;
    byte *definition = (byte *)g_object_type_definition_table[type];
    long result = NONE;
    if (*(short *)(definition + 0xa) != NONE && *(short *)(definition + 0xc) != NONE)
    {
        byte *scenario = (byte *)g_scenario;
        byte *placements = scenario + *(short *)((byte *)g_object_type_definition_table[type] + 0xa);
        long stride = *(short *)((byte *)g_object_type_definition_table[type] + 0xe);
        long const &index = info->placement_index;
        long clamped = index < 0 ? 0 : index > *(long *)placements - 1 ? *(long *)placements - 1 : index;
        if (clamped == index)
        {
            byte *datum = *(byte **)(placements + 4) + index * stride;
            long old_object = object_find_by_identifier((long const *)(datum + 0x28));
            if (old_object != NONE) simulation_object_delete_keep_entity(old_object);
            definition = (byte *)g_object_type_definition_table[type];
            byte *palette = scenario + *(short *)(definition + 0xc);
            short palette_index = *(short *)datum;
            if (palette_index != NONE)
            {
                clamped = palette_index < 0 ? 0 : palette_index > *(long *)palette - 1 ? *(long *)palette - 1 : palette_index;
                if (clamped == palette_index)
                {
                    if (*(long *)(*(byte **)(palette + 4) + palette_index * 0x28 + 4) == info->definition_index)
                    {
                        long placement_index = info->placement_index;
                        result = object_create_from_scenario((s_scenario_object_placement *)datum, type, placement_index, (s_scenario_block *)palette, false, false);
                    }
                }
            }
        }
    }
    return result;
}

struct s_havok_component;
bool havok_component_any_rigid_body_active(s_havok_component *component);
bool havok_component_main_rigid_body_movable(s_havok_component *component);
void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long body, vector3f *velocity);
void havok_component_rigid_body_angular_velocity_get(s_havok_component *component, long body, vector3f *velocity);
void havok_component_apply_collision_damage(long index);

// Copies position, orientation and velocity from the rigid body of an object, and notes whether it rests. An
// object without active physics rests when its parent does, or always if it has none.
// @retail 0xbc5e0
void __stdcall object_copy_physics_motion(long index)
{
    s_object_view *object = OBJECT_GET(index);
    bool disabled;
    if (TEST_FIELD_BIT(object->physics_active))
    {
        s_havok_component *component = havok_component_get(object->havok_component_index);
        bool active = havok_component_any_rigid_body_active(component);
        if (!active)
        {
            if (!TEST_FIELD_BIT(object->physics_disabled)) goto motion_done;
        }
        else component->flags &= ~0x10000;
        if (component->rigid_bodies.size > 0)
        {
            if (!TEST_FIELD_BIT(component->is_point_tracked) && havok_component_main_rigid_body_movable(component))
            {
                transform4x3f matrix;
                havok_component_object_matrix_get(component, &matrix);
                vector3f *forward = &matrix.forward, *up = &matrix.up;
                if (TEST_FIELD_BIT(component->is_rotation_locked)) up = forward = 0;
                else object_fix_orientation_vectors(index, forward, up);
                object_set_placement(index, &matrix.position, forward, up, 0, false, false, false, true);
                if (active)
                {
                    vector3f linear, angular;
                    vector3f *angular_pointer = 0;
                    havok_component_rigid_body_linear_velocity_get(component, 0, &linear);
                    if (!TEST_FIELD_BIT(component->is_rotation_locked))
                    {
                        havok_component_rigid_body_angular_velocity_get(component, 0, &angular);
                        angular_pointer = &angular;
                    }
                    object_store_velocities(index, &linear, angular_pointer, false);
                }
                else object_store_velocities(index, g_real_math_zero_vector3d, g_real_math_zero_vector3d, false);
            }
            else object_store_velocities(index, g_real_math_zero_vector3d, g_real_math_zero_vector3d, false);
        }
    motion_done:
        disabled = !active;
        if (((byte *)g_current_game_options)[0xc] != 4 && TEST_FIELD_BIT(object->has_pending_collision_damage))
        {
            havok_component_apply_collision_damage(object->havok_component_index);
            ((byte *)object)[0xc1] &= ~8;
        }
    }
    else
    {
        long parent = object->parent_index;
        disabled = parent != NONE ?
            TEST_FIELD_BIT(OBJECT_GET(parent)->physics_disabled) : true;
    }
    word *flags = &object->motion_state_flags;
    if (disabled) *flags |= 0x100;
    else *flags &= ~0x100;
}

PRIVATE __forceinline void object_attachment_point(transform4x3f const *matrix, point3f const *point, point3f *result)
{
    real x = point->x;
    real y = point->y;
    real z = point->z;

    real scale = matrix->scale;
    if (scale != 1.0f)
    {
        x *= scale;
        y *= scale;
        z *= scale;
    }
    result->x = matrix->forward.i * x + matrix->left.i * y + matrix->up.i * z + matrix->position.x;
    result->y = matrix->forward.j * x + matrix->left.j * y + matrix->up.j * z + matrix->position.y;
    result->z = matrix->forward.k * x + matrix->left.k * y + matrix->up.k * z + matrix->position.z;
}
void object_physics_remove_from_world(long index);
long object_get_root(long index);
void object_request_late_update(long index);

transform4x3f *object_node_transform(long object_index, short node_index);
void dword_flag_set(dword *flags, long bit, bool value);

// Attaches an object to a node of a parent, keeping its place in the world. It does nothing if the object has
// a parent already, is held by another unit, or would become its own ancestor.
// @retail 0xb93b0
void __stdcall object_link_to_parent_node(long parent_index, long index, short node)
{
    s_record_pool *pool = g_object_headers;
    long offset = (index & 0xffff) * 12;
    byte *object = *(byte **)(pool->data + offset + 8);
    bool allowed = true;
    if (*(long *)(object + 0x14) != NONE) allowed = false;
    else if (*(long *)(object + 0xc) != NONE) allowed = false;
    if (((1 << object[0xaa]) & 0x1c) && (object[0x12c] & 1) && *(long *)(object + 0x154) != parent_index) allowed = false;
    for (long ancestor = parent_index; ancestor != NONE; ancestor = *(long *)(*(byte **)(pool->data + (ancestor & 0xffff) * 12 + 8) + 0x14))
        if (ancestor == index) return;
    if (allowed)
    {
        s_object_header_view *header = (s_object_header_view *)(pool->data + offset);
        byte *parent = *(byte **)(pool->data + (parent_index & 0xffff) * 12 + 8);
        bool was_active = (bool)((header->flags >> 2) & 1);
        if ((bool)((*(dword *)(object + 4) >> 7) & 1))
        {
            dword_flag_set((dword *)(object + 4), 7, false);
            if (!(bool)((*(dword *)(object + 4) >> 8) & 1) && g_object_globals && *(byte *)g_object_globals) object_add_to_clusters(index, 0);
        }
        object_make_inactive(index);
        if ((bool)((*(dword *)(object + 4) >> 8) & 1)) object_remove_from_clusters(index);
        if ((bool)((*(word *)(object + 0xc0) >> 6) & 1) && !((1 << header->type) & 0x80)) object_physics_remove_from_world(index);
        transform4x3f const *parent_matrices = object_attachment_node_transforms((byte const *)OBJECT_GET(parent_index));
        *(long *)(object + 0x14) = parent_index;
        short node_index = node;
        object[0x18] = (byte)node_index;
        *(long *)((byte *)OBJECT_GET(index) + 0xc) = *(long *)(parent + 0x10);
        *(long *)(parent + 0x10) = index;
        header->flags |= 0x80;
        *(long *)(object + 0x28) = NONE;
        *(short *)(object + 0x2c) = NONE;
        *(short *)(object + 0x2e) = g_scenario_loaded_structure;
        transform4x3f inverse;
        matrix4x3_invert(&parent_matrices[node_index], &inverse);
        point3f position;
        vector3f forward, up;
        object_attachment_point(&inverse, (point3f *)(object + 0x64), &position);
        matrix_transform_vector(&inverse, (vector3f *)(object + 0x70), &forward);
        matrix_transform_vector(&inverse, (vector3f *)(object + 0x7c), &up);
        object_fix_orientation_vectors(index, &forward, &up);
        object_set_placement(index, &position, &forward, &up, 0, true, true, false, false);
        object_set_physics_at_rest(index, true);
        if (object_root_is_in_clusters(parent_index)) object_relink_attached_lights(index, 0, 1, 0, false);
        object_refresh_nodes_and_bounds(index);
        header->flags |= 0x20;
        long root = object_get_root(index);
        s_object_header_view *root_header = OBJECT_HEADER_GET(root);
        if (!(root_header->flags & 1) && root_header->cluster_index != NONE &&
            bit_vector_test((dword const *)((byte *)g_current_game_options + 0x11b8), OBJECT_HEADER_GET(root)->cluster_index)) object_make_active(root);
        if (was_active && !(root_header->flags & 4)) object_request_late_update(root);
        object_wake_with_parents(parent_index);
        object_wake_with_parents(index);
        if (*(long *)(object + 0xb4) == NONE)
        {
            havok_memory_relieve_pressure(); havok_object_attach_recursive(index, index); havok_recover_pending_islands(); havok_memory_relieve_pressure();
        }
    }
}

void object_move_by_marker(long index, s_object_marker const *old_parent, transform4x3f const *new_parent);

// Attaches an object to a parent so that its marker meets the marker of the parent. Without a name for the
// object's own marker, its origin goes there.
// @retail 0xb8ee0
void __stdcall object_attach_by_markers(long parent_index, long parent_marker_name, long index, long child_marker_name)
{
    byte *object = (byte *)OBJECT_GET(index);
    object_make_inactive(index);
    if ((bool)((*(dword *)(object + 4) >> 8) & 1)) object_remove_from_clusters(index);
    s_object_marker parent_marker, attachment_marker;
    object_find_markers(parent_index, parent_marker_name, &parent_marker, 1, false);
    object_find_markers(index, child_marker_name, &attachment_marker, 1, false);
    if (child_marker_name != NONE && child_marker_name != 0)
        object_move_by_marker(index, &attachment_marker, &parent_marker.matrix);
    else
    {
        transform4x3f inverse;
        matrix4x3_invert(&attachment_marker.node_matrix, &inverse);
        point3f position;
        vector3f forward, up;
        object_attachment_point(&inverse, &parent_marker.matrix.position, &position);
        matrix_transform_vector(&inverse, &parent_marker.matrix.forward, &forward);
        matrix_transform_vector(&inverse, &parent_marker.matrix.up, &up);
        object_fix_orientation_vectors(index, &forward, &up);
        object_set_placement(index, &position, &forward, &up, 0, true, true, false, false);
    }
    object_link_to_parent_node(parent_index, index, (short)parent_marker.node_index);
}

void object_placement_set_defaults(void *data, long tag, long object, s_effect_owner const *owner);
point3f *object_get_world_position(long object, point3f *result);

// Creates the children listed by the model variant and attaches them at their markers.
// Each new child gets bit 26, which object_detach_from_parent clears.
// @retail 0xbe760
void __stdcall object_create_variant_objects(long index)
{
    byte *object = (byte *)OBJECT_GET(index);
    signed char variant_index = (signed char)object[0xb1];
    if (variant_index == NONE) return;
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    byte *model = g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
    byte *variant = *(byte **)(model + 0x54) + variant_index * 0x38;
    for (long i = 0; i < *(long *)(variant + 0x1c); ++i)
    {
        byte *attachment = *(byte **)(variant + 0x20) + i * 0x10;
        long tag = *(long *)(attachment + 0xc);
        if (tag == NONE) continue;
        object = (byte *)OBJECT_GET(index);
        s_effect_owner owner;
        owner.object_index = *(long *)(object + 0xc8);
        owner.player_index = *(long *)(object + 0xc4);
        owner.team = *(short *)(object + 0xc2);
        byte creation[0xc4];
        object_placement_set_defaults(creation, tag, index, &owner);
        object_get_world_position(index, (point3f *)(creation + 0x1c));
        long child = object_new_from_placement(creation);
        if (child != NONE)
        {
            byte *local_f86fb0_2 = (byte *)OBJECT_GET(child);
            object_attach_by_markers(index, *(long *)attachment, child, *(long *)(attachment + 4));
            *(dword *)(local_f86fb0_2 + 4) |= 0x4000000;
        }
    }
}
