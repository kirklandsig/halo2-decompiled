// @flags /O2 /Oi /arch:SSE /Gr
/* Fills the physics state of a vehicle at the start of its physics step: where the vehicle and its points
   are, how it moves, and which of its contacts brake or are destroyed. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "havok_components.h"
#include "object_markers.h"
#include "normalize3d.h"
#include <string.h>

struct s_vehicle_physics_state;

/* A hover point of the physics state. Only points on the root node lift the vehicle. */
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

/* a friction point of the physics state, such as a wheel */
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

/* A hover point or a friction point of the vehicle's definition. Only a friction point uses more than the
   name. damage_state_threshold is the state of its region from which on the contact is destroyed. */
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

/* The physics state as this file fills it; vehicle_ground_forces.cpp and vehicles.cpp read the same bytes
   under other names. torque_origin is the center of mass, and movement_input holds the throttle, the
   sideways and the lift input. */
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

void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
real vector3f_normalize_get_length(vector3f *v);
void havok_component_transform_set(s_havok_component *component, transform4x3f const *matrix);
void havok_component_update_query_bounds(s_havok_component *component, transform4x3f const *transform, void const *limits);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);

/* the vector in the axes of the matrix, divided by the scale of the matrix */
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

// Fills the state from the vehicle's rigid body, controls and markers. Also moves the rigid body to the place
// of the object and updates the bounds for the queries of the ground. Returns false for a vehicle without a
// rigid body or with bit 0 of the definition's flags set. The drive functions of vehicles.cpp set the
// steering angle and the speeds of the contacts later.
// @retail 0x205be0
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index)
{
    bool result;
    {
        long header_offset = (vehicle_index & 0xffff) * 12;
        byte *vehicle = *(byte **)(g_object_headers->data + header_offset + 8);
        byte *definition = g_tag_instances[*(long *)vehicle & 0xffff].bytes + 0x2ac;
        result = false;
        if (*(long *)(vehicle + 0xb4) == NONE)
            goto done;
        s_havok_component *component = havok_component_get(*(long *)(vehicle + 0xb4));
        if ((definition[0] & 1) || component->rigid_bodies.size <= 0)
            goto done;
        vector3f linear_velocity;
        object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
        s_vehicle_physics_setup *setup = (s_vehicle_physics_setup *)state;
        component->rigid_body_inertia_get(0, &setup->world_inertia_tensor);
        byte *body_motion = (byte *)component->rigid_bodies.data[0].rigid_body->m_motion;
        vector3f const *motion = (vector3f const *)(body_motion + 0x70);
        real_point3d_set((point3f *)&setup->torque_origin, motion->i, motion->j, motion->k);
        setup->object_index = vehicle_index;
        setup->ground_settings = definition;
        setup->mass = component->rigid_body_mass_get(0);
        setup->engine_load_torque = 0.0f;
        transform4x3f *world_matrix = &setup->matrix;
        object_compute_world_transform(vehicle_index, world_matrix);
        vector3f_normalize_get_length(vehicle_vector_to_local(world_matrix, &linear_velocity, &setup->local_motion_direction));
        setup->steering_angle = 0.0f;
        setup->movement_input = *(vector3f *)(vehicle + 0x1b0);
        memset(setup->hover_points, 0, *(long *)(definition + 0x3c) * sizeof(s_vehicle_hover_point_setup));
        memset(setup->contacts, 0, *(long *)(definition + 0x44) * sizeof(s_vehicle_contact_setup));
        long region_count;
        long region_records_address;
        object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, &region_records_address);
        char *region_records = (char *)region_records_address;
        s_object_marker marker;
        for (long hover_index = 0; hover_index < *(long *)(definition + 0x3c); hover_index++)
        {
            s_vehicle_physics_marker *hover_definition = &(*(s_vehicle_physics_marker **)(definition + 0x40))[hover_index];
            object_find_markers(vehicle_index, hover_definition->marker_name, &marker, 1, false);
            setup->hover_points[hover_index].matrix = *world_matrix;
            setup->hover_points[hover_index].position = marker.matrix.position;
            setup->hover_points[hover_index].node_local_position = marker.node_matrix.position;
            setup->hover_points[hover_index].is_on_root_node = marker.node_index == 0;
        }
        for (long contact_index = 0; contact_index < *(long *)(definition + 0x44); contact_index++)
        {
            s_vehicle_physics_marker *contact_definition = &(*(s_vehicle_physics_marker **)(definition + 0x48))[contact_index];
            object_find_markers(vehicle_index, contact_definition->marker_name, &marker, 1, false);
            setup->contacts[contact_index].matrix = *world_matrix;
            setup->contacts[contact_index].position = marker.matrix.position;
            setup->contacts[contact_index].is_braking = TEST_FIELD_BIT(contact_definition->flags.uses_handbrake) &&
                TEST_FIELD_BIT(((s_vehicle_contact_brake_flags *)(vehicle + 0x348))->is_handbrake_engaged);
            if (TEST_FIELD_BIT(contact_definition->flags.can_be_destroyed) && contact_definition->region_index != NONE &&
                region_records[contact_definition->region_index * 8 + 1] >= contact_definition->damage_state_threshold)
                setup->contacts[contact_index].is_destroyed = true;
        }
        havok_component_transform_set(component, world_matrix);
        if (*(long *)(definition + 0x4c))
        {
            byte *shape_block = *(byte **)(definition + 0x50);
            if (shape_block[0x3c] & 1)
            {
                real query_bounds[6];
                memcpy(query_bounds, shape_block + 0x48, sizeof(query_bounds));
                havok_component_update_query_bounds(component, world_matrix, query_bounds);
            }
        }
        result = true;
    }
done:
    return result;
}
