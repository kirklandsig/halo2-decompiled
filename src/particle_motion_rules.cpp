// @flags /O2 /arch:SSE /Gr
/* How particles move after they are spawned. A motion rule tag is a list of rules, each of one kind: gravity
   and drag, collisions with the level and its objects, flocking, or wind. Every rule runs over the whole
   particle chain of an emitter and changes the velocities. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "physics_globals.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "reciprocal_normalize.h"

/* Where something hits or starts: the position, the unit direction of travel, the surface normal or up
   vector, and the index of the surface material, or NONE. It has the layout of s_particle_impact. */
struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short material_index;
};

extern vector3f *g_real_math_down3d;

real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);

/* The surface material index of placement_set. Written this way to match the original's code. */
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
   bit 1: its last impact has been reported
   bit 3: it is at rest and no longer moves
   bit 4: it lies on a surface that faces up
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

// Adds a force that turns a particle toward the heading of another: the difference of the two unit headings
// times scale.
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

/* a fast, rough square root, made from the bits of the number */
PRIVATE __forceinline real particle_distance_estimate_2b(real squared)
{
    real estimate;
    *(long *)&estimate = (*(long *)&squared >> 1) + 0x1fc00000;
    return estimate;
}

// Adds a force that keeps a particle at a distance from its neighbor. other is the particle that is steered
// and particle the neighbor. Outside the radius (0.1 at least) the force pulls toward the neighbor with the
// strength scale; inside it pushes away, and gets weaker the closer the two are.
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

    void particle_apply_flocking(void const *origin, long first, real scale, void *system) const;
};

/* The particle inputs that the properties are evaluated with; bit i of valid says that values[i] is up to
   date. The functions below split the inputs in two: 0x107f0 are those of the system, its location, its
   effect and the time, which are worked out once, and 0xf80f are those of the particle, worked out again for
   each one. */
struct s_particle_motion_input_cache
{
    real values[17];
    dword valid;
    void *current_system;
    void *current_emitter;
    s_particle_dynamics_view *current_particle;
};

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
    long first, void const *origin, real scale, long mode);

// Applies each motion rule in order to the particle chain that starts at first. origin is the particle
// location and scale the length of the update in seconds; both mean the same in the functions below.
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
real device_tick_length(); /* the length of a game tick in seconds, from src/devices.cpp */

/* Blows the particles about with the wind of the system's cluster. How hard it blows swings between plus and
   minus one half over time. The properties are: 0 how much the wind changes the velocity, 1 an offset in
   time, times scale, and 2 how much it changes the spin, which needs no wind. Dead and resting particles are
   left out. */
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
            /* the clusters of the level section are 0xb0 bytes each, with the wind source's index at 0x76 */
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
            /* Written this way to match the original's code. */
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

/* Makes a velocity unit length with the approximate reciprocal square root. This and the next function do the
   same but sum in another order. Written this way to match the original's code. */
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

/* Makes the particles of a chain fly like a flock. Each is steered by its nearest neighbor, by the emitting
   location, which pulls harder the farther away it is, and by surfaces ahead of it. A quarter of the change
   goes into the velocity at each update. Dead and resting particles are steered too. The properties are:
   0, 1: the distance to keep from the neighbor, and how strongly
   2, 3: the distance at which the location pulls with its full strength, and that strength
   4: how strongly the neighbor's heading is followed
   5: how far to look ahead for surfaces
   6, 7: the lowest and highest speed
   8: the largest change of the velocity */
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

// Applies gravity and drag. The properties are: 0 the share of gravity that the particles feel, 1 the part of
// the velocity and 2 the part of the spin that is lost each second. Dead and resting particles are left out.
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

extern real const g_particle_immediate_impact_fraction;

// The part of the sweep, one sixth, in which a hit counts as an impact now. It is set when the game starts.
real g_particle_collision_sweep_fraction = g_particle_immediate_impact_fraction;

/* Lets the particles bounce. Each is swept along twelve steps of its motion, from one step behind it. A hit
   in the first sixth, so before its next step, puts it on the surface and turns its velocity: property 0 is
   the part lost along the surface (and of the spin), property 1 the part given back along the normal. The
   first such hit starts the particle's impact tag. A hit farther off means the next update tests again; no
   hit at all skips the next five updates.
   A property that differs between particles stays 0, because only the constant ones are ever evaluated.
   The bits of mode: 0x2 the level and its instances, 0x4 fog planes, 0x8 scenery, 0x10 vehicles, 0x20 bipeds.
   With none of 0x1, 0x2, 0x4 and 0x8 set there is no test. */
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
            /* turns the bits of mode into the flags of collision_trace_line */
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
                    /* a system with location mode 1, only on first person models, has no impact effects */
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
                    /* The kinds of hit: 1 the level, 2 a fog plane, 3 an instance, 4 an object. The original
                       asks stop_on_object for a fog plane and never ends a particle on an object. */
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

// Runs one rule by its kind: 0 gravity and drag, 1 collisions, 2 flocking, 3 wind.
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
