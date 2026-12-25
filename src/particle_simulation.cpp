// Moves the particles of an emitter from tick to tick, removes the dead ones and keeps the bounding sphere of
// their location up to date.

#include "base_definitions.h"
#include "effects.h"
#include "particle_tag_views.h"
#include <math.h>
#include "record_pool.h"
#include "particle_death_and_bsp_shapes.h"
#include "particle_motion_rules.h"
#include "particle_locations.h"
#include "object_render_cache.h"

// @flags /O2 /arch:SSE /Gr

struct s_particle_emitter_chain_entry
{
    short field_0;
    word field_2;
    long first_particle_index;
    long next_index;
    byte field_c[0x40];
};

/* Each particle occupies 0x40 bytes. Bit 0 marks it for removal and bit 1 suppresses repeat impact
   effects. Bit 3 marks rest. Bit 4 allows a rest test when the hit normal's upward component exceeds 0.8.
   rotation_phase is in turns and rotation_rate is in turns per second. */
struct s_particle_simulation_state
{
    short field_0;
    union
    {
        word flags;
        struct
        {
            word field_20 : 1;
            word : 2;
            word field_2_3 : 1;
            word field_2_4 : 1;
            word : 11;
        };
    };
    long next_index;
    real normalized_age;
    real inverse_lifetime;
    byte field_10[0xc];
    point3f position;
    vector3f velocity;
    real rotation_rate;
    real rotation_phase;
    long field_3c;
};

/* The part of an emitter's definition read here (0xb8 bytes). range is the particles' scale curve. */
struct s_particle_emitter_dynamics
{
    byte field_0[4];
    long motion_rules_index;
    byte field_8[0x50 - 8];
    s_function_data range;
    byte field_58[0xb8 - 0x58];
};

struct s_particle_position_bounds
{
    real minimum_x;
    real maximum_x;
    real minimum_y;
    real maximum_y;
    real minimum_z;
    real maximum_z;
};

/* particle_is_rest_fatal controls whether a resting particle dies on its next update. */
class c_particle_rest_policy
{
public:
    virtual void impact_effect_group() = 0;
    virtual void impact_effect_index() = 0;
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
    virtual bool dies_at_rest() = 0;
};

struct s_particle_velocity_view;
struct s_particle_emitter_count;

struct s_particle_system_activity_flags
{
    byte is_emitting : 1;
    byte : 2;
    byte field_3 : 1;
    byte : 2;
    byte field_6 : 1;
    byte : 1;
};

/* the same flags read as a word */
struct s_particle_system_simulation_flags
{
    word field_0 : 1;
    word : 2;
    word simulates_particles : 1;
    word : 2;
    word recycles_particles : 1;
    word : 9;
};

// Ages and moves the particles of an emitter, removes the dead ones, widens the bounds to hold the others and
// applies the motion rules to them. A particle on a floor comes to rest at 0.25 units per second or less.
// @retail 0x247140
void particle_emitter_update_particles(s_particle_emitter_chain_entry *emitter,
    s_particle_system_datum *system, byte *location,
    s_effect_particle_system_definition const *definition, real dt, s_particle_position_bounds *bounds, s_particle_emitter_dynamics const *emitter_definition)
{
    s_particle_system_activity_flags const *activity_flags = (s_particle_system_activity_flags const *)((byte const *)system + 0xc);
    s_particle_system_simulation_flags const *simulation_flags = (s_particle_system_simulation_flags const *)((byte const *)system + 0xc);
    byte *motion_rules = emitter_definition->motion_rules_index != NONE ? g_tag_instances[emitter_definition->motion_rules_index & 0xffff].bytes : 0;
    c_particle_rest_policy *rest_policy = (c_particle_rest_policy *)particle_get_tag_interface(definition->tag_index);
    if (TEST_FIELD_BIT(simulation_flags->simulates_particles))
    {
        long particle_index = emitter->first_particle_index;
        s_particle_simulation_state *previous_particle = 0;
        bool has_expired_particle = false;
        while (particle_index != NONE)
        {
            s_particle_simulation_state *particle = &((s_particle_simulation_state *)g_particle_pool->data)[particle_index & 0xffff];
            long next_particle_index = particle->next_index;
            particle->normalized_age += particle->inverse_lifetime * dt;
            if (particle->normalized_age > 1.0f)
            {
                if (TEST_FIELD_BIT(simulation_flags->recycles_particles) && activity_flags->is_emitting)
                {
                    particle->normalized_age -= (real)real_truncate(particle->normalized_age);
                }
                else if (((byte const *)definition)[0x17] & 1 && ((s_particle_location_datum *)location)->distance_fade > 0.0f)
                {
                    /* flag8 of the definition: particles start over while the location is not faded out */
                    particle->normalized_age -= (real)real_truncate(particle->normalized_age);
                }
                else
                {
                    particle->flags |= 1;
                    has_expired_particle = true;
                }
            }
            if (!(particle->flags & 9) && particle->normalized_age <= 1.0f)
            {
                if ((particle->flags & 0x10) &&
                    !(particle->velocity.i * particle->velocity.i +
                    particle->velocity.j * particle->velocity.j +
                    particle->velocity.k * particle->velocity.k > 0.0625f))
                    particle->flags |= 8;
                else
                {
                    particle->position.x += particle->velocity.i * dt;
                    particle->position.y += particle->velocity.j * dt;
                    particle->position.z += particle->velocity.k * dt;
                    particle->flags &= ~0x10;
                    particle->rotation_phase += particle->rotation_rate * dt;
                }
            }
            else if ((bool)((particle->flags >> 3) & 1) && rest_policy->dies_at_rest())
                particle->flags |= 1;
            if (!(particle->flags & 1))
            {
                previous_particle = particle;
                bounds->minimum_x = bounds->minimum_x > particle->position.x ? particle->position.x : bounds->minimum_x;
                bounds->minimum_y = bounds->minimum_y > particle->position.y ? particle->position.y : bounds->minimum_y;
                bounds->minimum_z = bounds->minimum_z > particle->position.z ? particle->position.z : bounds->minimum_z;
                bounds->maximum_x = bounds->maximum_x > particle->position.x ? bounds->maximum_x : particle->position.x;
                bounds->maximum_y = bounds->maximum_y > particle->position.y ? bounds->maximum_y : particle->position.y;
                bounds->maximum_z = bounds->maximum_z > particle->position.z ? bounds->maximum_z : particle->position.z;
            }
            else
            {
                particle_on_death(system, (s_particle_velocity_view *)particle, (s_particle_emitter_count *)emitter);
                record_pool_release(g_particle_pool, particle_index);
                if (previous_particle)
                    previous_particle->next_index = next_particle_index;
                else
                    emitter->first_particle_index = next_particle_index;
            }
            particle_index = next_particle_index;
        }
        if (motion_rules && emitter->first_particle_index != NONE)
            particle_apply_motion_rules((s_particle_motion_rules *)motion_rules, emitter->first_particle_index, system, location, dt);
        /* stops_on_first_expiry disables simulation after this emitter finishes an update with an expiry. */
        if (((byte const *)definition)[0x16] & 1 && has_expired_particle)
            system->simulates_particles = false;
    }
}

struct s_248751
{
    byte field_0;
    byte field_1;
    word field_2;
    real field_4;
    real field_8;
};

/* The interface of a particle tag. particle_get_maximum_size gives the largest size of its particles. */
class c_particle_size_interface
{
public:
    virtual void impact_effect_group() = 0;
    virtual void impact_effect_index() = 0;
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
    virtual void dies_on_surface() = 0;
    virtual void dies_on_object() = 0;
    virtual void function_248760() = 0;
    virtual void multiplied() = 0;
    virtual void tinted() = 0;
    virtual real maximum_size() = 0;
};

class c_particle_location_updater : public s_effect_particle_system_definition
{
public:
    void particle_location_update_particles(s_particle_system_datum *system, real dt, byte *location);
};

// Bounds include the location and surviving particles before motion rules run. The sphere
// adds the largest particle size times the largest emitter scale to its radius. Unless the
// system persists offscreen, a location last visible over a frame ago loses all its particles.
// @retail 0x248750
void c_particle_location_updater::particle_location_update_particles(s_particle_system_datum *system, real dt, byte *location)
{
    s_effect_particle_system_definition const *definition = this;
    real maximum_scale = 0.0f;
    s_particle_position_bounds bounds;
    bounds.minimum_x = bounds.maximum_x = ((s_particle_location_datum *)location)->position.x;
    bounds.minimum_y = bounds.maximum_y = ((s_particle_location_datum *)location)->position.y;
    bounds.minimum_z = bounds.maximum_z = ((s_particle_location_datum *)location)->position.z;
    long emitter_definition_index = 0;
    long emitter_index = ((s_particle_location_datum *)location)->first_emitter_index;
    while (emitter_index != NONE)
    {
        s_particle_emitter_chain_entry *emitter = &((s_particle_emitter_chain_entry *)g_particle_emitter_pool->data)[emitter_index & 0xffff];
        if (emitter_definition_index < definition->emitter_count)
        {
            s_particle_emitter_dynamics *emitter_definition = &(*(s_particle_emitter_dynamics **)definition->emitters)[emitter_definition_index];
            real emitter_maximum_scale = emitter_definition->range.get_range_maximum();
            if (emitter_maximum_scale > maximum_scale)
                maximum_scale = emitter_maximum_scale;
        }
        particle_emitter_update_particles(emitter, system, location, definition, dt, &bounds, &(*(s_particle_emitter_dynamics const **)definition->emitters)[emitter_definition_index]);
        emitter_index = emitter->next_index;
        ++emitter_definition_index;
    }
    if (((s_particle_location_datum *)location)->signed_last_visible_frame + 1 < (long)g_render_frame_number && !TEST_FIELD_BIT(definition->persists_offscreen))
    {
        for (long cleared_emitter_index = ((s_particle_location_datum *)location)->first_emitter_index; cleared_emitter_index != NONE; )
        {
            s_particle_emitter_chain_entry *cleared_emitter = &((s_particle_emitter_chain_entry *)g_particle_emitter_pool->data)[cleared_emitter_index & 0xffff];
            particle_emitter_clear_particles((s_particle_emitter_datum *)cleared_emitter);
            cleared_emitter_index = cleared_emitter->next_index;
        }
    }
    ((s_particle_location_datum *)location)->bounds_center.x = (bounds.minimum_x + bounds.maximum_x) * 0.5f;
    ((s_particle_location_datum *)location)->bounds_center.y = (bounds.minimum_y + bounds.maximum_y) * 0.5f;
    ((s_particle_location_datum *)location)->bounds_center.z = (bounds.minimum_z + bounds.maximum_z) * 0.5f;
    vector3f half_extents;
    half_extents.i = bounds.maximum_x - ((s_particle_location_datum *)location)->bounds_center.x;
    half_extents.j = bounds.maximum_y - ((s_particle_location_datum *)location)->bounds_center.y;
    half_extents.k = bounds.maximum_z - ((s_particle_location_datum *)location)->bounds_center.z;
    c_particle_size_interface *size_interface = (c_particle_size_interface *)particle_object_for_tag(definition->tag_index);
    ((s_particle_location_datum *)location)->bounds_radius = size_interface->maximum_size() * maximum_scale +
        (real)sqrt(half_extents.i * half_extents.i + half_extents.j * half_extents.j + half_extents.k * half_extents.k);
}
