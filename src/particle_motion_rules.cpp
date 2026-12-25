// @flags /O2 /arch:SSE /Gr
/* How particles move after they are spawned. A motion rule tag is a list of rules, each of one kind: gravity
   and drag, collisions with the level and its objects, flocking, or wind. Every rule runs over the whole
   particle chain of an emitter and changes the velocities. */

#include "tag_groups.h"
#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "physics_globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "reciprocal_normalize.h"
#include "particle_motion_rules.h"
#include "vector_basis_and_quaternion.h"
#include "polygon_clip_and_projection.h"
#include "record_pool.h"
#include "particle_simulation_and_rendering.h"
#include "vocalization_selection.h"
#include "curve_tables.h"
#include "game_time_and_random.h"
#include "particle_effects.h"

/* Where something hits or starts: the position, the unit direction of travel, the surface normal or up
   vector, and the index of the surface material, or NONE. It has the layout of s_particle_impact. */
struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short material_index;
};

/* The surface material index of placement_set. */
class c_placement_value
{
public:
	c_placement_value(short value) : m_value(value) {}
	short m_value;
};

// Fills in a placement. The direction is made unit length first; one with no length becomes straight down.
// @retail 0x2ba3e0
void placement_set(s_placement *placement, point3f const *position, vector3f const *direction, vector3f const *up, c_placement_value value)
{
	vector3f normal = *direction;

	vector3f_normalize_or_default(&normal, g_real_math_down3d);
	placement->material_index = value.m_value;
	placement->position = *position;
	placement->direction = normal;
	placement->up = *up;
}

#include "data_array.h"
extern s_record_pool *g_particle_pool;

/* A particle, as far as its motion. normalized_age goes from 0 to 1 over its life. The flags used here:
   bit 0: it is dead and is removed at the next update
   bit 1: suppress repeat impact effects until a sweep misses or the mode skips the test
   bit 3: it is at rest and no longer moves
   bit 4: the last hit permits a rest test because the normal's upward component exceeds 0.8
   bits 13 to 15: how many updates to wait before the next collision test */
struct s_particle_dynamics_view
{
    short id;
    word flags;
    long next;
    real normalized_age;
    byte unknown0c[0x1c - 0xc];
    point3f position;
    vector3f velocity;
    real angular_velocity;
    byte unknown38[8];
};

// Finds the closest other particle in the chain that starts at index, or returns null if there is none. The
// heading worked out at the start is not used.
// @retail 0x2b9670
s_particle_dynamics_view *particle_find_nearest_neighbor(s_particle_dynamics_view *particle, long index)
{
    s_particle_dynamics_view *result = 0;
    vector3f velocity = particle->velocity;
    real squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;
    if (squared != 0.0f)
    {
        real inverse = vector_inverse_square_root(squared);
        velocity.i *= inverse;
        velocity.j *= inverse;
        velocity.k *= inverse;
    }
    real closest = 0.0f;
    while (index != NONE)
    {
        s_particle_dynamics_view *other = &((s_particle_dynamics_view *)g_particle_pool->data)[index & 0xffff];
        index = other->next;
        if (other != particle)
        {
            vector3f delta;
            delta.i = particle->position.x - other->position.x;
            delta.j = particle->position.y - other->position.y;
            delta.k = particle->position.z - other->position.z;
            real distance = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
            if (distance < closest || !result)
            {
                result = other;
                closest = distance;
            }
        }
    }
    return result;
}

// The difference between the two unit headings steers the particle toward its neighbor.
// @retail 0x2b98b0
void particle_add_alignment_force(s_particle_dynamics_view const *particle, s_particle_dynamics_view const *neighbor, real strength, vector3f *result)
{
    vector3f a = particle->velocity;
    vector3f b = neighbor->velocity;
    particle_vector_normalize(&a);
    particle_direction_normalize(&b);
    vector3f delta;
    scaled_difference3f(a.n, b.n, strength, delta.n);
    for (long component = 0; component < 3; ++component)
        result->n[component] += delta.n[component];
}

/* a fast, rough square root, made from the bits of the number */
PRIVATE __forceinline real particle_estimate_distance(real squared)
{
    real estimate;
    *(long *)&estimate = (*(long *)&squared >> 1) + 0x1fc00000;
    return estimate;
}

// The neighbor attracts the particle outside the radius and repels it inside, with less force as the gap closes.
// @retail 0x2b9750
void particle_add_spacing_force(s_particle_dynamics_view const *particle, s_particle_dynamics_view const *neighbor, real radius, real strength, vector3f *result)
{
    if (fabs(strength) < 0.0001f)
        return;
    vector3f delta;
    vector3d_from_points3d(&neighbor->position, &particle->position, &delta);
    real initial_squared = dot3f(&delta, &delta);
    real bounded_radius = radius > 0.1f ? radius : 0.1f;
    real ratio = particle_estimate_distance(initial_squared) / bounded_radius;
    vector3d_from_points3d(&particle->position, &neighbor->position, &delta);
    particle_direction_normalize(&delta);
    vector3f force;
    if (ratio < 1.0f)
        vector3f_scale(&delta, 0.0f - ratio * strength, &force);
    else
        vector3f_scale(&delta, strength, &force);
    result->i += force.i;
    result->j += force.j;
    result->k += force.k;
}

#include "globals.h"
#include "particle_properties.h"

/* one setting of a rule */
struct s_particle_motion_parameter
{
    long unused;
    s_particle_property property;
};

/* One rule. Its first word is its kind (particle_apply_motion_rule). Bit i of constant_mask says that
   property i is the same for all particles, and input_mask has a bit for each particle input that the
   properties use. */
struct s_particle_motion_rule
{
    byte unknown00[8];
    s_particle_motion_parameter *properties;
    dword constant_mask;
    dword input_mask;

    void particle_apply_flocking(void const *location, long first, real step_seconds, void *system) const;
};

/* The rules evaluate shared inputs (0x107f0) once and
   particle inputs (0xf80f) for each particle. They pass no location to particle_evaluate_inputs,
   so the distance fade, location random value and both view inputs are zero. */
#include "particle_property_inputs.h"

/* a motion rule tag; mode is a set of bits that says what particles collide with
   (particle_resolve_collisions) */
struct s_particle_motion_rules
{
    byte unknown00[8];
    long mode;
    long count;
    s_particle_motion_rule *entries;
};

void particle_apply_motion_rule(s_particle_motion_rule const *definition, void *system,
    long first, void const *location, real step_seconds, long mode);

// Applies each rule to the particle chain for one simulation step.
// @retail 0x2ba3a0
void particle_apply_motion_rules(s_particle_motion_rules const *group, long first,
    void *system, void const *location, real step_seconds)
{
    for (long i = 0; i < group->count; ++i)
    {
        particle_apply_motion_rule(&group->entries[i], system, first, location, step_seconds, group->mode);
    }
}

real device_tick_length(); /* the length of a game tick in seconds, from src/devices.cpp */

/* Skips dead and resting particles. A periodic factor from -0.5 to 0.5 scales both the wind's
   effect on velocity (property 0) and the change in spin (property 2), which needs no wind.
   Property 1 offsets the sample time by that many update steps. */
// @retail 0x2ba100
void particle_apply_wind(s_particle_motion_rule const *definition, void *system, long first, real step_seconds)
{
    s_particle_motion_parameter *properties = definition->properties;
    long next = first;
    s_particle_input_cache cache;
    cache.mask = 0;
    cache.system = 0;
    cache.location = 0;
    cache.particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.system = system;
        cache.mask = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
    cache.mask |= requested;
    for (dword i = 0; i < 3 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            properties_values[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_dynamics_view *particle = &((s_particle_dynamics_view *)g_particle_pool->data)[next & 0xffff];
        next = particle->next;
        if (!(*((byte *)particle + 2) & 9) && *(real *)((byte *)particle + 8) <= 1.0f)
        {
            if (particle != cache.particle)
            {
                cache.particle = particle;
                cache.mask &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
            cache.mask |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
            }
            /* the clusters of the level section are 0xb0 bytes each, with the wind source's index at 0x76 */
            long wind_index = NONE;
            short cluster = *(short *)((byte *)system + 0x20);
            if (cluster != NONE)
                wind_index = *(short *)(*(byte **)((byte *)g_loaded_level_section + 0xa0) + cluster * 0xb0 + 0x76);
            vector3f wind;
            level_wind_sample_cell(wind_index, particle->position.n, 8, &wind);
            real time = (real)game_time_clock_tick_count() * device_tick_length();
            real phase = curve_evaluate_periodic(10, time + properties_values[1] * step_seconds);
            real amount = (phase - 0.5f) * step_seconds;
            *(real *)((byte *)particle + 0x34) += amount * properties_values[2];
            real wind_i = wind.i;
            real linear = amount * properties_values[0];
            vector3f delta;
            delta.i = wind_i * linear;
            delta.j = wind.j * linear;
            delta.k = wind.k * linear;
            vector3f_add(&particle->velocity, &delta, &particle->velocity);
        }
    }
}

#include "actor_shared_records.h"

// Looks ahead along the particle's velocity for the given distance and, if the level is in the way, adds the
// normal of the surface to the steering vector.
// @retail 0x2b9a00
void particle_add_obstacle_avoidance(s_particle_dynamics_view const *particle, real distance, vector3f *result)
{
    vector3f direction = particle->velocity;
    union
    {
        s_collision_test_result value;
        byte storage[0x5c];
    } collision;
    collision.value.surface_type_index = NONE;
    real squared = particle_direction_length_squared(&direction);
    if (squared != 0.0f)
    {
        real inverse = vector_inverse_square_root(squared);
        particle_vector_scale(inverse, &direction);
    }
    particle_vector_scale(distance, &direction);
    if (collision_trace_line(k_collision_level_geometry_mask, &particle->position, &direction, NONE, NONE, &collision.value))
    {
        result->i += ((vector3f const *)(collision.storage + 0x28))->i;
        result->j += ((vector3f const *)(collision.storage + 0x28))->j;
        result->k += ((vector3f const *)(collision.storage + 0x28))->k;
    }
}

/* Both helpers normalize nonzero velocities with an approximate reciprocal square root.
   The separate forms match the original's code. */
PRIVATE __forceinline vector3f *particle_velocity_normalize(vector3f *v)
{
    real squared = v->i * v->i + v->j * v->j + v->k * v->k;
    if (squared != 0.0f)
    {
        real inverse = vector_inverse_square_root(squared);
        v->i *= inverse;
        v->j *= inverse;
        v->k *= inverse;
    }
    return v;
}

PRIVATE __forceinline void particle_speed_normalize(vector3f *v)
{
    real k = v->k;
    real squared = v->i * v->i;
    squared += v->j * v->j;
    squared += k * k;
    if (squared != 0.0f)
    {
        real inverse = vector_inverse_square_root(squared);
        particle_vector_scale(inverse, v);
    }
}

/* Steers every particle, including dead and resting ones, using its nearest neighbor, the emitting
   location and obstacles ahead. Adds a quarter of the limited change to the velocity before
   enforcing the speed limits. */
// @retail 0x2b9b10
void s_particle_motion_rule::particle_apply_flocking(void const *location, long first, real step_seconds, void *system) const
{
    s_particle_motion_parameter *properties = this->properties;
    long next = first;
    s_particle_input_cache cache;
    cache.mask = 0;
    cache.system = 0;
    cache.location = 0;
    cache.particle = 0;
    if (system)
    {
        cache.system = system;
        cache.mask = 0;
    }
    dword requested = this->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
    cache.mask |= requested;
    while (next != NONE)
    {
        s_particle_dynamics_view *particle = &((s_particle_dynamics_view *)g_particle_pool->data)[next & 0xffff];
        if (particle != cache.particle)
        {
            cache.particle = particle;
            cache.mask &= 0xffff07f0;
        }
        requested = this->input_mask & 0xf80f;
        particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
        cache.mask |= requested;
        next = particle->next;
        s_particle_dynamics_view *nearest = particle_find_nearest_neighbor(particle, first);
        /* Properties 6 and 7 bound speed. Property 8 limits the change before blending. */
        real minimum_speed = particle_evaluate_scalar_property(&properties[6].property, cache.values);
        real maximum_speed = particle_evaluate_scalar_property(&properties[7].property, cache.values);
        real maximum_change = particle_evaluate_scalar_property(&properties[8].property, cache.values);
        vector3f change;
        change.k = change.j = change.i = 0.0f;
        if (nearest)
        {
            /* Properties 0 and 1 set spacing and its strength. Property 4 sets alignment strength. */
            particle_add_spacing_force(particle, nearest,
                particle_evaluate_scalar_property(&properties[0].property, cache.values),
                particle_evaluate_scalar_property(&properties[1].property, cache.values), &change);
            particle_add_alignment_force(particle, nearest,
                particle_evaluate_scalar_property(&properties[4].property, cache.values), &change);
        }
        /* The pull equals property 3 at the radius in property 2 and keeps growing beyond it. */
        real attraction_scale = particle_evaluate_scalar_property(&properties[3].property, cache.values);
        real attraction_radius = particle_evaluate_scalar_property(&properties[2].property, cache.values);
        if (attraction_radius > 0.0f)
        {
            point3f const *center = (point3f const *)((byte const *)location + 0x10);
            vector3f delta;
            vector3d_from_points3d(&particle->position, center, &delta);
            real squared = particle_direction_length_squared(&delta);
            real amount = particle_estimate_distance(squared) / attraction_radius * attraction_scale;
            particle_direction_normalize(&delta);
            vector3f_add(&change, vector3f_scale(&delta, amount, &delta), &change);
        }
        /* Property 5 sets the distance to look ahead. */
        particle_add_obstacle_avoidance(particle, particle_evaluate_scalar_property(&properties[5].property, cache.values), &change);
        change.i *= step_seconds;
        change.j *= step_seconds;
        change.k *= step_seconds;
        real squared = change.k * change.k + change.j * change.j + change.i * change.i;
        if (particle_estimate_distance(squared) > maximum_change)
        {
            if (squared != 0.0f)
            {
                real inverse = vector_inverse_square_root(squared);
                particle_vector_scale(inverse, &change);
            }
            change.i *= maximum_change;
            change.j *= maximum_change;
            change.k *= maximum_change;
        }
        vector3f previous = particle->velocity;
        particle_vector_scale(0.75f, &previous);
        vector3f_add(&particle->velocity, &change, &particle->velocity);
        particle_vector_scale(0.25f, &particle->velocity);
        vector3f_add(&particle->velocity, &previous, &particle->velocity);
        squared = dot3f(&particle->velocity, &particle->velocity);
        if (squared > maximum_speed * maximum_speed)
        {
            particle_speed_normalize(&particle->velocity);
            vector3f_scale(&particle->velocity, maximum_speed, &particle->velocity);
        }
        else if (minimum_speed * minimum_speed > squared)
        {
            particle_velocity_normalize(&particle->velocity);
            vector3f_scale(&particle->velocity, minimum_speed, &particle->velocity);
        }
    }
}

PRIVATE __declspec(noinline) void particle_apply_gravity_and_drag(s_particle_motion_rule const *definition,
    void *system, long first, real step_seconds);

// Applies gravity scaled by property 0, then drag. Properties 1 and 2 give the linear and angular
// drag rates per second. Each loss is capped at 100% per step. Dead and resting particles are skipped.
// @retail 0x2b8e10
PRIVATE void particle_apply_gravity_and_drag(s_particle_motion_rule const *definition,
    void *system, long first, real step_seconds)
{
    s_particle_motion_parameter *properties = definition->properties;
    long next = first;
    s_particle_input_cache cache;
    cache.mask = 0;
    cache.system = 0;
    cache.location = 0;
    cache.particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.system = system;
        cache.mask = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
    cache.mask |= requested;
    for (dword i = 0; i < 3 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            properties_values[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_dynamics_view *particle = &((s_particle_dynamics_view *)g_particle_pool->data)[next & 0xffff];
        next = particle->next;
        if (!(*((byte *)particle + 2) & 9) && *(real *)((byte *)particle + 8) <= 1.0f)
        {
            if (particle != cache.particle)
            {
                cache.particle = particle;
                cache.mask &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
            cache.mask |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
            }
            real linear = properties_values[1] * step_seconds;
            real angular = properties_values[2] * step_seconds;
            linear = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
            angular = angular < 0.0f ? 0.0f : (angular > 1.0f ? 1.0f : angular);
            particle->velocity.k -= g_physics_globals->gravity * properties_values[0] * step_seconds;
            particle_vector_scale(1.0f - linear, &particle->velocity);
            *(real *)((byte *)particle + 0x34) *= 1.0f - angular;
        }
    }
}

void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, void *system,
    long first, real step_seconds, long mode);

#include "effects.h"

struct s_particle_velocity_view;

/* what a particle hit, as the effect functions in src/particle_effects.cpp take it */
struct s_particle_impact
{
    point3f position;
    vector3f direction;
    vector3f normal;
    short index;
};

/* The particle's tag interface as far as it is needed here: the group and index of the tag that an impact
   starts, and whether the particle dies on a hit. */
class c_particle_impact_settings
{
public:
    virtual dword impact_effect_group() = 0;
    virtual long impact_effect_index() = 0;
    virtual void death_effect_group() = 0;
    virtual void death_effect_index() = 0;
    virtual void birth_effect_group() = 0;
    virtual void birth_effect_index() = 0;
    virtual void particle_system_count() = 0;
    virtual void particle_system_at() = 0;
    virtual void name_count() = 0;
    virtual void names() = 0;
    virtual void shader_reference() = 0;
    virtual void render() = 0;
    virtual void uses_first_material_variant() = 0;
    virtual void dies_at_rest() = 0;
    virtual bool dies_on_surface() = 0;
    virtual bool dies_on_object() = 0;
};

// The part of the sweep, one sixth, in which a hit counts as an impact now. It is set when the game starts.
real g_particle_collision_sweep_fraction = g_particle_immediate_impact_fraction;

/* Sweeps twelve steps from one step behind the particle. Only hits in the first sixth cause a
   bounce and can trigger an impact effect. A later hit leaves the next test due on the next update.
   A miss clears the effect suppression bit and skips five eligible updates. */
// @retail 0x2b9060
void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, void *system,
    long first, real step_seconds, long mode)
{
    s_particle_motion_parameter *properties = definition->properties;
    c_particle_impact_settings *material = (c_particle_impact_settings *)particle_get_tag_interface(
        ((s_particle_system_datum *)system)->particle_system_lookup_source_block()->tag_index);
    long next = first;
    s_particle_input_cache cache;
    cache.mask = 0;
    cache.system = 0;
    cache.location = 0;
    cache.particle = 0;
    /* Property 0 removes a fraction of tangential velocity and spin. Property 1 sets the fraction
       of normal velocity reflected. Only constant properties are evaluated, so the others stay zero. */
    real coefficients[2] = { 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.system = system;
        cache.mask = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.system, cache.location, cache.particle, cache.values);
    cache.mask |= requested;
    for (dword i = 0; i < 2 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            coefficients[i] = particle_evaluate_scalar_property(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_dynamics_view *particle = &((s_particle_dynamics_view *)g_particle_pool->data)[next & 0xffff];
        next = particle->next;
        if ((particle->flags & 9) || !(particle->normalized_age <= 1.0f))
            continue;
        word countdown = particle->flags >> 13;
        if (countdown == 0)
        {
            union
            {
                s_collision_test_result value;
                byte storage[0x5c];
            } collision;
            if (particle != cache.particle)
            {
                cache.particle = particle;
                cache.mask &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.mask, cache.system, cache.location, cache.particle, cache.values);
            cache.mask |= requested;
            /* Mode bits select level geometry and instances (2), fog planes (4), scenery (8),
               vehicles (0x10) and bipeds (0x20). At least one of the low four bits must be set
               for collision_trace_line to run, even for vehicles and bipeds. */
            long mode2 = mode & 2;
            dword collision_flags = (long)k_collision_entering_solid_flag + (mode2 != 0);
            if (mode2) collision_flags |= k_collision_instances_flag;
            else collision_flags &= ~k_collision_instances_flag;
            if (mode & 4) collision_flags |= k_collision_fog_planes_flag;
            else collision_flags &= ~k_collision_fog_planes_flag;
            if (mode & 0x10) collision_flags |= k_collision_vehicle_flag;
            else collision_flags &= ~k_collision_vehicle_flag;
            if (mode & 8) collision_flags |= k_collision_scenery_flag;
            else collision_flags &= ~k_collision_scenery_flag;
            if (mode & 0x20) collision_flags |= k_collision_biped_flag;
            else collision_flags &= ~k_collision_biped_flag;
            if (collision_flags & (k_collision_biped_flag | k_collision_vehicle_flag | k_collision_scenery_flag)) collision_flags |= k_collision_with_objects_flag;
            if (!(mode & 1) && !mode2 && !(mode & 4) && !(mode & 8))
            {
                particle->flags &= ~2;
                continue;
            }
            vector3f displacement;
            vector3f sweep;
            displacement.i = particle->velocity.i * step_seconds;
            point3f start = particle->position;
            sweep.i = displacement.i * 12.0f;
            displacement.j = particle->velocity.j * step_seconds;
            sweep.j = displacement.j * 12.0f;
            displacement.k = particle->velocity.k * step_seconds;
            sweep.k = displacement.k * 12.0f;
            collision.value.surface_type_index = NONE;
            start.x -= displacement.i;
            start.y -= displacement.j;
            start.z -= displacement.k;
            if (collision_trace_line(collision_flags, &start, &sweep, NONE, NONE, &collision.value))
            {
                if (g_particle_collision_sweep_fraction > *(real *)(collision.storage + 4))
                {
                    for (dword j = 0; j < 2 && remaining; ++j)
                    {
                        dword bit = 1 << j;
                        if (remaining & bit)
                        {
                            coefficients[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
                            remaining &= ~bit;
                        }
                    }
                    /* The repeated sums below are written this way to match the original's code. */
                    vector3f *velocity = &particle->velocity;
                    vector3f const *normal = (vector3f const *)(collision.storage + 0x28);
                    real keep = 1.0f - coefficients[0];
                    real const *velocity_j = &velocity->j;
                    real const *velocity_k = &velocity->k;
                    vector3f perpendicular;
                    perpendicular.i = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->i;
                    perpendicular.j = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->j;
                    perpendicular.k = (velocity->i * normal->i + *velocity_j * normal->j + *velocity_k * normal->k) * normal->k;
                    vector3f tangent;
                    tangent.i = velocity->i - perpendicular.i;
                    tangent.j = *velocity_j - perpendicular.j;
                    tangent.k = *velocity_k - perpendicular.k;
                    s_particle_impact impact;
                    impact.index = NONE;
                    /* 0.005 units off the surface */
                    particle->position.x = normal->i * 0.005f + collision.value.point.x;
                    particle->position.y = normal->j * 0.005f + collision.value.point.y;
                    particle->position.z = normal->k * 0.005f + collision.value.point.z;
                    placement_set((s_placement *)&impact, &particle->position, velocity, normal, *(c_placement_value const *)&collision.value.surface_type_index);
                    particle->velocity.i = tangent.i * keep - perpendicular.i * coefficients[1];
                    particle->velocity.j = tangent.j * keep - perpendicular.j * coefficients[1];
                    particle->velocity.k = tangent.k * keep - perpendicular.k * coefficients[1];
                    particle->angular_velocity *= keep;
                    /* The first hit sets bit 1 even if there is no tag or location mode 1
                       (first person weapons only) suppresses the effect. */
                    if (!(particle->flags & 2))
                    {
                        if (((s_particle_system_datum *)system)->particle_system_lookup_source_block()->location_mode != 1 && material->impact_effect_index() != NONE)
                        {
                            long definition_index = ((s_particle_system_datum *)system)->particle_system_lookup_source_block()->tag_index;
                            long tag_index = material->impact_effect_index();
                            dword group = material->impact_effect_group();
                            if (tag_index != NONE)
                            {
                                switch (group)
                                {
                                case _tag_code_sound: particle_play_sound((s_particle_velocity_view *)particle, tag_index); break;
                                case 'foot': particle_play_material_effects((s_particle_velocity_view *)particle, &impact, definition_index, tag_index); break;
                                case _tag_code_effect: particle_spawn_effect((s_particle_velocity_view *)particle, &impact, tag_index); break;
                                }
                            }
                        }
                        particle->flags |= 2;
                    }
                    if (normal->k > 0.8f) particle->flags |= 0x10;
                    else particle->flags &= ~0x10;
                    /* The kinds of hit: 1 the level, 2 a fog plane, 3 an instance, 4 an object. The original
                       asks stop_on_object for a fog plane and never ends a particle on an object. */
                    if ((*(long *)collision.storage == 1 && material->dies_on_surface()) ||
                        (*(long *)collision.storage == 3 && material->dies_on_surface()) ||
                        (*(long *)collision.storage == 2 && material->dies_on_object()))
                        particle->flags |= 1;
                }
                else
                    particle->flags &= 0x1fff;
            }
            else
                particle->flags = (particle->flags & 0x1ffd) | 0xa000;
        }
        else
        {
            particle->flags = (particle->flags & 0x1fff) | ((countdown - 1) << 13);
        }
    }
}

// Runs one rule by its kind: 0 gravity and drag, 1 collisions, 2 flocking, 3 wind.
// @retail 0x2b8da0
void particle_apply_motion_rule(s_particle_motion_rule const *definition, void *system,
    long first, void const *location, real step_seconds, long mode)
{
    switch (*(word const *)definition)
    {
    case 0:
        particle_apply_gravity_and_drag(definition, system, first, step_seconds);
        break;
    case 1:
        particle_resolve_collisions(definition, system, first, step_seconds, mode);
        break;
    case 2:
        definition->particle_apply_flocking(location, first, step_seconds, system);
        break;
    case 3:
        particle_apply_wind(definition, system, first, step_seconds);
        break;
    }
}
