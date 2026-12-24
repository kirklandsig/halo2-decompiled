/* PARTICLE_MOTION_RULES.CPP: filling a placement (a position, a unit direction and
   a second vector) */

#include "base_definitions.h"
#include "real_math_types.h"
#include "physics_globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "reciprocal_normalize.h"

// @flags /O2 /arch:SSE /Gr

/* a placement (0x28 bytes) */
struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short material_index;
};

/* the direction used when the given one cannot be normalized */
extern vector3f *g_real_math_down3d;

real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);

/* the placement's word-sized value: callers build it in the stack argument slot */
class c_placement_value
{
public:
	c_placement_value(short value) : m_value(value) {}
	short m_value;
};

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

// Finds the closest other particle in the chain, or returns null if there is none.
// @retail 0x2b9670
s_particle_dynamics_view *particle_find_nearest_neighbor(s_particle_dynamics_view *particle, long index)
{
    s_particle_dynamics_view *result = 0;
    vector3f velocity = particle->velocity;
    real squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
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

// Adds a steering force based on the difference between two particle headings.
// @retail 0x2b98b0
void particle_add_alignment_force(s_particle_dynamics_view const *particle, s_particle_dynamics_view const *other, real scale, vector3f *result)
{
    vector3f a = particle->velocity;
    vector3f b = other->velocity;
    normalize_particle_vector_2b(&a);
    normalize_particle_direction_2b(&b);
    vector3f delta;
    scaled_difference3f(a.n, b.n, scale, delta.n);
    for (long component = 0; component < 3; ++component)
        result->n[component] += delta.n[component];
}

PRIVATE __forceinline real particle_distance_estimate_2b(real squared)
{
    real estimate;
    *(long *)&estimate = (*(long *)&squared >> 1) + 0x1fc00000;
    return estimate;
}

// Adds a force between two particles and reverses its direction when they are closer than the given radius.
// @retail 0x2b9750
void particle_add_spacing_force(s_particle_dynamics_view const *other, s_particle_dynamics_view const *particle, real radius, real scale, vector3f *result)
{
    if (fabs(scale) < 0.0001f)
        return;
    vector3f delta;
    vector3d_from_points3d(&particle->position, &other->position, &delta);
    real initial_squared = dot3f(&delta, &delta);
    real bounded_radius = radius > 0.1f ? radius : 0.1f;
    real ratio = particle_distance_estimate_2b(initial_squared) / bounded_radius;
    vector3d_from_points3d(&other->position, &particle->position, &delta);
    normalize_particle_direction_2b(&delta);
    vector3f force;
    if (ratio < 1.0f)
        vector3f_scale(&delta, 0.0f - ratio * scale, &force);
    else
        vector3f_scale(&delta, scale, &force);
    result->i += force.i;
    result->j += force.j;
    result->k += force.k;
}

#include "globals.h"
#include "particle_properties.h"
void __stdcall particle_evaluate_inputs(dword mask, void *a, void *b, void const *c, real *values);
void particle_direction_sample_cell(short index, real const *position, byte flags, vector3f *out);
real curve_evaluate_periodic(short function_type, real input);

struct s_particle_motion_parameter
{
    long unused;
    s_particle_property property;
};
struct s_particle_motion_rule
{
    byte unknown00[8];
    s_particle_motion_parameter *properties;
    dword constant_mask;
    dword input_mask;

    void particle_apply_flocking(void const *origin, long first, real scale, void *system) const;
};

struct s_particle_motion_input_cache
{
    real values[17];
    dword valid;
    void *current_system;
    void *current_emitter;
    s_particle_dynamics_view *current_particle;
};

struct s_particle_motion_rules
{
    byte unknown00[8];
    long mode;
    long count;
    s_particle_motion_rule *entries;
};

void particle_apply_motion_rule(s_particle_motion_rule const *definition, void *system,
    long first, void const *origin, real scale, long mode);

// Applies each motion rule in order to the particle chain of an emitter.
// @retail 0x2ba3a0
void particle_apply_motion_rules(s_particle_motion_rules const *group, long first,
    void *system, void const *origin, real scale)
{
    for (long i = 0; i < group->count; ++i)
    {
        particle_apply_motion_rule(&group->entries[i], system, first, origin, scale, group->mode);
    }
}

long game_time_clock_tick_count(void);
real device_tick_length(); /* inline in src/devices.cpp */

/* applies wind impulse and angular spin to a particle chain (wind.i is copied before linear so the i row multiplies
   the scaled amount by memory wind.i while j and k preload wind.j/k first, matching retail) */
// @retail 0x2ba100
void particle_apply_wind(s_particle_motion_rule const *definition, void *system, long first, real scale)
{
    s_particle_motion_parameter *properties = definition->properties;
    long next = first;
    s_particle_motion_input_cache cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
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
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
            }
            long wind_index = NONE;
            short cluster = *(short *)((byte *)system + 0x20);
            if (cluster != NONE)
                wind_index = *(short *)(*(byte **)((byte *)g_loaded_level_section + 0xa0) + cluster * 0xb0 + 0x76);
            vector3f wind;
            particle_direction_sample_cell(wind_index, particle->position.n, 8, &wind);
            real time = (real)game_time_clock_tick_count() * device_tick_length();
            real phase = curve_evaluate_periodic(10, time + properties_values[1] * scale);
            real amount = (phase - 0.5f) * scale;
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

// Traces ahead along the particle velocity and adds the surface normal to the steering vector on a hit.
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
    real squared = particle_direction_squared_2b(&direction);
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, &direction);
    }
    scale_particle_vector_2b(distance, &direction);
    if (collision_trace_line(0x800005, &particle->position, &direction, NONE, NONE, &collision.value))
    {
        result->i += ((vector3f const *)(collision.storage + 0x28))->i;
        result->j += ((vector3f const *)(collision.storage + 0x28))->j;
        result->k += ((vector3f const *)(collision.storage + 0x28))->k;
    }
}

PRIVATE __forceinline vector3f *normalize_particle_velocity_2b(vector3f *v)
{
    real squared = v->i * v->i + v->j * v->j + v->k * v->k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        v->i *= inverse;
        v->j *= inverse;
        v->k *= inverse;
    }
    return v;
}

/* normalizes the velocity for the speed limit with the approximate reciprocal square root; the
   squared length is summed i, j, k with k read first, the order retail keeps there */
PRIVATE __forceinline void normalize_particle_speed_2b(vector3f *v)
{
    real k = v->k;
    real squared = v->i * v->i;
    squared += v->j * v->j;
    squared += k * k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, v);
    }
}

/* steers each particle of the list by its nearest neighbour and the attraction center, then limits
   the change and the speed. The definition is the function's own object: as the object
   pointer it is the first value the compiler tracks, so at the loop's foot retail reloads it ahead of
   the first index (0x2bdc70 is the same case). */
// @retail 0x2b9b10
void s_particle_motion_rule::particle_apply_flocking(void const *origin, long first, real scale, void *system) const
{
    s_particle_motion_parameter *properties = this->properties;
    long next = first;
    s_particle_motion_input_cache cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = this->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
    while (next != NONE)
    {
        s_particle_dynamics_view *particle = &((s_particle_dynamics_view *)g_particle_pool->data)[next & 0xffff];
        if (particle != cache.current_particle)
        {
            cache.current_particle = particle;
            cache.valid &= 0xffff07f0;
        }
        requested = this->input_mask & 0xf80f;
        particle_evaluate_inputs(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
        cache.valid |= requested;
        next = particle->next;
        s_particle_dynamics_view *nearest = particle_find_nearest_neighbor(particle, first);
        real minimum_speed = particle_evaluate_scalar_property(&properties[6].property, cache.values);
        real maximum_speed = particle_evaluate_scalar_property(&properties[7].property, cache.values);
        real maximum_change = particle_evaluate_scalar_property(&properties[8].property, cache.values);
        vector3f change;
        change.k = change.j = change.i = 0.0f;
        if (nearest)
        {
            particle_add_spacing_force(particle, nearest,
                particle_evaluate_scalar_property(&properties[0].property, cache.values),
                particle_evaluate_scalar_property(&properties[1].property, cache.values), &change);
            particle_add_alignment_force(particle, nearest,
                particle_evaluate_scalar_property(&properties[4].property, cache.values), &change);
        }
        real attraction_scale = particle_evaluate_scalar_property(&properties[3].property, cache.values);
        real attraction_radius = particle_evaluate_scalar_property(&properties[2].property, cache.values);
        if (attraction_radius > 0.0f)
        {
            point3f const *center = (point3f const *)((byte const *)origin + 0x10);
            vector3f delta;
            vector3d_from_points3d(&particle->position, center, &delta);
            real squared = particle_direction_squared_2b(&delta);
            real amount = particle_distance_estimate_2b(squared) / attraction_radius * attraction_scale;
            normalize_particle_direction_2b(&delta);
            vector3f_add(&change, vector3f_scale(&delta, amount, &delta), &change);
        }
        particle_add_obstacle_avoidance(particle, particle_evaluate_scalar_property(&properties[5].property, cache.values), &change);
        change.i *= scale;
        change.j *= scale;
        change.k *= scale;
        real squared = change.k * change.k + change.j * change.j + change.i * change.i;
        if (particle_distance_estimate_2b(squared) > maximum_change)
        {
            if (squared != 0.0f)
            {
                real inverse = inverse_sqrt_2b96(squared);
                scale_particle_vector_2b(inverse, &change);
            }
            change.i *= maximum_change;
            change.j *= maximum_change;
            change.k *= maximum_change;
        }
        vector3f previous = particle->velocity;
        scale_particle_vector_2b(0.75f, &previous);
        vector3f_add(&particle->velocity, &change, &particle->velocity);
        scale_particle_vector_2b(0.25f, &particle->velocity);
        vector3f_add(&particle->velocity, &previous, &particle->velocity);
        squared = dot3f(&particle->velocity, &particle->velocity);
        if (squared > maximum_speed * maximum_speed)
        {
            normalize_particle_speed_2b(&particle->velocity);
            vector3f_scale(&particle->velocity, maximum_speed, &particle->velocity);
        }
        else if (minimum_speed * minimum_speed > squared)
        {
            normalize_particle_velocity_2b(&particle->velocity);
            vector3f_scale(&particle->velocity, minimum_speed, &particle->velocity);
        }
    }
}


PRIVATE __declspec(noinline) void particle_damping_update_2b(s_particle_motion_rule const *definition,
    void *system, long first, real scale);

// @retail 0x2b8e10
PRIVATE void particle_damping_update_2b(s_particle_motion_rule const *definition,
    void *system, long first, real scale)
{
    s_particle_motion_parameter *properties = definition->properties;
    long next = first;
    s_particle_motion_input_cache cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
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
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = particle_evaluate_scalar_property(&properties[j].property, cache.values);
            }
            real linear = properties_values[1] * scale;
            real angular = properties_values[2] * scale;
            linear = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
            angular = angular < 0.0f ? 0.0f : (angular > 1.0f ? 1.0f : angular);
            particle->velocity.k -= g_physics_globals->gravity * properties_values[0] * scale;
            scale_particle_vector_2b(1.0f - linear, &particle->velocity);
            *(real *)((byte *)particle + 0x34) *= 1.0f - angular;
        }
    }
}

void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, void *system,
    long first, real scale, long mode);

#include "effects.h"

struct s_particle_velocity_view;
struct s_particle_impact
{
    point3f position;
    vector3f direction;
    vector3f normal;
    short index;
};

class c_particle_impact_settings
{
public:
    virtual dword group() = 0;
    virtual long tag_index() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void v6() = 0;
    virtual void v7() = 0;
    virtual void v8() = 0;
    virtual void v9() = 0;
    virtual void v10() = 0;
    virtual void v11() = 0;
    virtual void v12() = 0;
    virtual void v13() = 0;
    virtual bool stop_on_surface() = 0;
    virtual bool stop_on_object() = 0;
};

void particle_spawn_effect(s_particle_velocity_view const *particle, s_particle_impact const *impact, long tag_index);
void particle_play_sound(s_particle_velocity_view const *particle, volatile long tag_index);
void particle_play_material_effects(s_particle_velocity_view const *particle, s_particle_impact const *impact, long definition_index, long tag_index);

extern real const g_45dca8;

// retail sets this at start-up (0x3788f0) from the constant at 0x45dca8
real g_particle_collision_sweep_fraction = g_45dca8;

/* Colliding particles: sweeps each live particle of a chain along its velocity and, on a hit, puts it on the
   surface, splits its velocity along the surface normal (the tangent part kept by one coefficient, the normal
   part reversed by the other) and reports the impact once.
   What retail's code shows of the source's shape:
   - the collision record belongs to the countdown block: declared at function scope, the particle's stores
     could alias it, and its value argument's load and its NONE word then sit below them;
   - retail holds no single dot product: each perpendicular row takes a copy of the sum (`movaps xmm5, xmm0`,
     `movaps xmm6, xmm0`) and the last scales it in place, where a named sum makes the compiler copy the
     normal's components instead, so the sum is written in each row;
   - the velocity's j and k are memory operands through the velocity pointer (`movaps xmm4, xmm2`,
     `mulss xmm4, [esi + 8]`) with the normal's component as the register side, which the compiler gives only
     when each is read through a pointer to that component. */
// @retail 0x2b9060
void __stdcall particle_resolve_collisions(s_particle_motion_rule const *definition, void *system,
    long first, real scale, long mode)
{
    s_particle_motion_parameter *properties = definition->properties;
    c_particle_impact_settings *material = (c_particle_impact_settings *)particle_get_tag_interface(
        ((s_particle_system_datum *)system)->particle_system_lookup_source_block()->tag_index);
    long next = first;
    s_particle_motion_input_cache cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real coefficients[2] = { 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    particle_evaluate_inputs(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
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
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            particle_evaluate_inputs(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            long mode2 = mode & 2;
            dword collision_flags = 0x800000 + (mode2 != 0);
            if (mode2) collision_flags |= 4;
            else collision_flags &= ~4;
            if (mode & 4) collision_flags |= 2;
            else collision_flags &= ~2;
            if (mode & 0x10) collision_flags |= 0x20;
            else collision_flags &= ~0x20;
            if (mode & 8) collision_flags |= 0x400;
            else collision_flags &= ~0x400;
            if (mode & 0x20) collision_flags |= 0x10;
            else collision_flags &= ~0x10;
            if (collision_flags & 0x430) collision_flags |= 8;
            if (!(mode & 1) && !mode2 && !(mode & 4) && !(mode & 8))
            {
                particle->flags &= ~2;
                continue;
            }
            vector3f displacement;
            vector3f sweep;
            displacement.i = particle->velocity.i * scale;
            point3f start = particle->position;
            sweep.i = displacement.i * 12.0f;
            displacement.j = particle->velocity.j * scale;
            sweep.j = displacement.j * 12.0f;
            displacement.k = particle->velocity.k * scale;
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
                    particle->position.x = normal->i * 0.005f + collision.value.point.x;
                    particle->position.y = normal->j * 0.005f + collision.value.point.y;
                    particle->position.z = normal->k * 0.005f + collision.value.point.z;
                    /* retail copies the collision's value whole (`mov edx, [esp + x]; push edx`), so it is this class there */
                    placement_set((s_placement *)&impact, &particle->position, velocity, normal, *(c_placement_value const *)&collision.value.surface_type_index);
                    particle->velocity.i = tangent.i * keep - perpendicular.i * coefficients[1];
                    particle->velocity.j = tangent.j * keep - perpendicular.j * coefficients[1];
                    particle->velocity.k = tangent.k * keep - perpendicular.k * coefficients[1];
                    particle->angular_velocity *= keep;
                    if (!(particle->flags & 2))
                    {
                        if (((s_particle_system_datum *)system)->particle_system_lookup_source_block()->location_mode != 1 && material->tag_index() != NONE)
                        {
                            long definition_index = ((s_particle_system_datum *)system)->particle_system_lookup_source_block()->tag_index;
                            long tag_index = material->tag_index();
                            dword group = material->group();
                            if (tag_index != NONE)
                            {
                                switch (group)
                                {
                                case 'snd!': particle_play_sound((s_particle_velocity_view *)particle, tag_index); break;
                                case 'foot': particle_play_material_effects((s_particle_velocity_view *)particle, &impact, definition_index, tag_index); break;
                                case 'effe': particle_spawn_effect((s_particle_velocity_view *)particle, &impact, tag_index); break;
                                }
                            }
                        }
                        particle->flags |= 2;
                    }
                    if (normal->k > 0.8f) particle->flags |= 0x10;
                    else particle->flags &= ~0x10;
                    if ((*(long *)collision.storage == 1 && material->stop_on_surface()) ||
                        (*(long *)collision.storage == 3 && material->stop_on_surface()) ||
                        (*(long *)collision.storage == 2 && material->stop_on_object()))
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

// Selects damping, collision response, flocking or wind for the current rule and particle chain.
// @retail 0x2b8da0
void particle_apply_motion_rule(s_particle_motion_rule const *definition, void *system,
    long first, void const *origin, real scale, long mode)
{
    switch (*(word const *)definition)
    {
    case 0:
        particle_damping_update_2b(definition, system, first, scale);
        break;
    case 1:
        particle_resolve_collisions(definition, system, first, scale, mode);
        break;
    case 2:
        definition->particle_apply_flocking(origin, first, scale, system);
        break;
    case 3:
        particle_apply_wind(definition, system, first, scale);
        break;
    }
}
