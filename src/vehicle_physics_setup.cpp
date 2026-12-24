// @flags /O2 /Oi /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "havok_components.h"
#include "object_markers.h"
#include "normalize3d.h"
#include <string.h>

struct s_vehicle_physics_state;

struct s_vehicle_hover_point_setup
{
    transform4x3f matrix;
    point3f position;
    byte field_40[0x41];
    bool is_on_root_node;
    byte field_82[2];
    point3f node_local_position;
    byte field_90[0x18];
};

struct s_vehicle_contact_setup
{
    transform4x3f matrix;
    point3f position;
    byte field_40[0x42];
    bool is_braking;
    byte field_83[0x30];
    bool is_destroyed;
    byte field_b4[0x24];
};

struct s_vehicle_contact_marker_flags
{
    dword : 4;
    dword uses_handbrake : 1;
    dword can_be_destroyed : 1;
    dword : 26;
};

struct s_vehicle_physics_marker
{
    long marker_name;
    s_vehicle_contact_marker_flags flags;
    byte field_8[0x3a];
    short damage_state_threshold;
    byte field_44[4];
    long region_index;
};

struct s_vehicle_contact_brake_flags
{
    word : 5;
    word is_handbrake_engaged : 1;
    word : 10;
};

struct s_vehicle_physics_setup
{
    long object_index;
    byte *ground_settings;
    transform4x3f matrix;
    matrix3x3 world_inertia_tensor;
    vector3f torque_origin;
    real mass;
    real engine_load_torque;
    vector3f movement_input;
    vector3f local_motion_direction;
    real steering_angle;
    s_vehicle_hover_point_setup hover_points[16];
    s_vehicle_contact_setup contacts[16];
};

void object_root_read_velocities(long arg_0, vector3f *arg_1, vector3f *arg_2);
transform4x3f *object_compute_world_transform(long arg_0, transform4x3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);
void havok_component_transform_set(s_havok_component *arg_0, transform4x3f const *arg_1);
void havok_component_update_query_bounds(s_havok_component *arg_0, transform4x3f const *arg_1, void const *arg_2);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);

/* the vector rotated into the matrix's axes and divided by its scale */
PRIVATE inline vector3f *vehicle_vector_to_local(transform4x3f const *matrix,
    vector3f const *vector, vector3f *result)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    if (matrix->scale != 1.f)
    {
        real inverse = 1.f / matrix->scale;
        x = inverse * x;
        y = inverse * y;
        z = inverse * z;
    }
    result->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
    result->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
    result->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
    return result;
}

// Prepares the vehicle physics step from the rigid body and markers and updates the ground query bounds.
// @retail 0x205be0
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *arg_0, long arg_1)
{
    bool result;
    {
        long local_0 = (arg_1 & 0xffff) * 12;
        byte *local_1 = *(byte **)(g_object_headers->data + local_0 + 8);
        byte *local_2 = g_tag_instances[*(long *)local_1 & 0xffff].bytes + 0x2ac;
        result = false;
        if (*(long *)(local_1 + 0xb4) == NONE)
            goto done;
        s_havok_component *local_4 = havok_component_get(*(long *)(local_1 + 0xb4));
        if ((local_2[0] & 1) || local_4->rigid_bodies.size <= 0)
            goto done;
        vector3f local_5;
        object_root_read_velocities(arg_1, &local_5, NULL);
        s_vehicle_physics_setup *local_6 = (s_vehicle_physics_setup *)arg_0;
        local_4->rigid_body_inertia_get(0, &local_6->world_inertia_tensor);
        byte *local_7 = (byte *)local_4->rigid_bodies.data[0].rigid_body->m_motion;
        vector3f const *motion = (vector3f const *)(local_7 + 0x70);
        real_point3d_set((point3f *)&local_6->torque_origin, motion->i, motion->j, motion->k);
        local_6->object_index = arg_1;
        local_6->ground_settings = local_2;
        local_6->mass = local_4->rigid_body_mass_get(0);
        local_6->engine_load_torque = 0.0f;
        transform4x3f *local_8 = &local_6->matrix;
        object_compute_world_transform(arg_1, local_8);
        vector3f_normalize_get_length(vehicle_vector_to_local(local_8, &local_5, &local_6->local_motion_direction));
        local_6->steering_angle = 0.0f;
        local_6->movement_input = *(vector3f *)(local_1 + 0x1b0);
        memset(local_6->hover_points, 0, *(long *)(local_2 + 0x3c) * sizeof(s_vehicle_hover_point_setup));
        memset(local_6->contacts, 0, *(long *)(local_2 + 0x44) * sizeof(s_vehicle_contact_setup));
        long local_9;
        long local_10;
        object_get_region_arrays(arg_1, &local_9, NULL, NULL, &local_10);
        char *local_11 = (char *)local_10;
        s_object_marker local_12;
        for (long local_13 = 0; local_13 < *(long *)(local_2 + 0x3c); local_13++)
        {
            s_vehicle_physics_marker *local_14 = &(*(s_vehicle_physics_marker **)(local_2 + 0x40))[local_13];
            object_find_markers(arg_1, local_14->marker_name, &local_12, 1, false);
            local_6->hover_points[local_13].matrix = *local_8;
            local_6->hover_points[local_13].position = local_12.matrix.position;
            local_6->hover_points[local_13].node_local_position = local_12.node_matrix.position;
            local_6->hover_points[local_13].is_on_root_node = local_12.node_index == 0;
        }
        for (long local_16 = 0; local_16 < *(long *)(local_2 + 0x44); local_16++)
        {
            s_vehicle_physics_marker *local_17 = &(*(s_vehicle_physics_marker **)(local_2 + 0x48))[local_16];
            object_find_markers(arg_1, local_17->marker_name, &local_12, 1, false);
            local_6->contacts[local_16].matrix = *local_8;
            local_6->contacts[local_16].position = local_12.matrix.position;
            local_6->contacts[local_16].is_braking = TEST_FIELD_BIT(local_17->flags.uses_handbrake) &&
                TEST_FIELD_BIT(((s_vehicle_contact_brake_flags *)(local_1 + 0x348))->is_handbrake_engaged);
            if (TEST_FIELD_BIT(local_17->flags.can_be_destroyed) && local_17->region_index != NONE &&
                local_11[local_17->region_index * 8 + 1] >= local_17->damage_state_threshold)
                local_6->contacts[local_16].is_destroyed = true;
        }
        havok_component_transform_set(local_4, local_8);
        if (*(long *)(local_2 + 0x4c))
        {
            byte *local_19 = *(byte **)(local_2 + 0x50);
            if (local_19[0x3c] & 1)
            {
                real local_20[6];
                memcpy(local_20, local_19 + 0x48, sizeof(local_20));
                havok_component_update_query_bounds(local_4, local_8, local_20);
            }
        }
        result = true;
    }
done:
    return result;
}
