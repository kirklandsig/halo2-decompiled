#include "base_definitions.h"
#include "effects.h"
#include "particle_tag_views.h"
#include <math.h>

// @flags /O2 /arch:SSE /Gr

struct s_particle_emitter_chain_entry
{
    short field_0;
    word field_2;
    long first_particle_index;
    long next_index;
    byte field_c[0x40];
};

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

class c_particle_rest_policy
{
public:
    virtual void function_24714a() = 0;
    virtual void function_24714b() = 0;
    virtual void function_24714c() = 0;
    virtual void function_24714d() = 0;
    virtual void function_24714e() = 0;
    virtual void function_24714f() = 0;
    virtual void function_247150() = 0;
    virtual void function_247151() = 0;
    virtual void function_247152() = 0;
    virtual void function_247153() = 0;
    virtual void function_247154() = 0;
    virtual void function_247155() = 0;
    virtual void function_247156() = 0;
    virtual bool function_247157() = 0;
};

struct s_particle_velocity_view;
struct s_particle_emitter_count;
struct s_particle_motion_rules;
void particle_on_death(s_particle_system_datum *arg_0, s_particle_velocity_view *arg_1,
    s_particle_emitter_count *arg_2);
void particle_apply_motion_rules(s_particle_motion_rules const *arg_0, long arg_1,
    void *arg_2, void const *arg_3, real arg_4);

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

// Advances ages and motion, removes dead particles, expands the bounds and applies motion rules to survivors.
// @retail 0x247140
void particle_emitter_update_particles(s_particle_emitter_chain_entry *arg_1,
    s_particle_system_datum *arg_2, byte *arg_3,
    s_effect_particle_system_definition const *arg_4, real arg_5, s_particle_position_bounds *arg_6, s_particle_emitter_dynamics const *arg_0)
{
    s_particle_system_activity_flags const *local_20 = (s_particle_system_activity_flags const *)((byte const *)arg_2 + 0xc);
    s_particle_system_simulation_flags const *local_21 = (s_particle_system_simulation_flags const *)((byte const *)arg_2 + 0xc);
    byte *local_0 = arg_0->motion_rules_index != NONE ? g_tag_instances[arg_0->motion_rules_index & 0xffff].bytes : 0;
    c_particle_rest_policy *local_1 = (c_particle_rest_policy *)particle_get_tag_interface(arg_4->tag_index);
    if (TEST_FIELD_BIT(local_21->simulates_particles))
    {
        long local_2 = arg_1->first_particle_index;
        s_particle_simulation_state *local_3 = 0;
        bool local_4 = false;
        while (local_2 != NONE)
        {
            s_particle_simulation_state *local_5 = &((s_particle_simulation_state *)g_particle_pool->data)[local_2 & 0xffff];
            long local_6 = local_5->next_index;
            local_5->normalized_age += local_5->inverse_lifetime * arg_5;
            if (local_5->normalized_age > 1.0f)
            {
                if (TEST_FIELD_BIT(local_21->recycles_particles) && local_20->is_emitting)
                {
                    local_5->normalized_age -= (real)real_truncate(local_5->normalized_age);
                }
                else if (((byte const *)arg_4)[0x17] & 1 && *(real *)(arg_3 + 0x1c) > 0.0f)
                {
                    local_5->normalized_age -= (real)real_truncate(local_5->normalized_age);
                }
                else
                {
                    local_5->flags |= 1;
                    local_4 = true;
                }
            }
            if (!(local_5->flags & 9) && local_5->normalized_age <= 1.0f)
            {
                if ((local_5->flags & 0x10) &&
                    !(local_5->velocity.i * local_5->velocity.i +
                    local_5->velocity.j * local_5->velocity.j +
                    local_5->velocity.k * local_5->velocity.k > 0.0625f))
                    local_5->flags |= 8;
                else
                {
                    local_5->position.x += local_5->velocity.i * arg_5;
                    local_5->position.y += local_5->velocity.j * arg_5;
                    local_5->position.z += local_5->velocity.k * arg_5;
                    local_5->flags &= ~0x10;
                    local_5->rotation_phase += local_5->rotation_rate * arg_5;
                }
            }
            else if ((bool)((local_5->flags >> 3) & 1) && local_1->function_247157())
                local_5->flags |= 1;
            if (!(local_5->flags & 1))
            {
                local_3 = local_5;
                arg_6->minimum_x = arg_6->minimum_x > local_5->position.x ? local_5->position.x : arg_6->minimum_x;
                arg_6->minimum_y = arg_6->minimum_y > local_5->position.y ? local_5->position.y : arg_6->minimum_y;
                arg_6->minimum_z = arg_6->minimum_z > local_5->position.z ? local_5->position.z : arg_6->minimum_z;
                arg_6->maximum_x = arg_6->maximum_x > local_5->position.x ? arg_6->maximum_x : local_5->position.x;
                arg_6->maximum_y = arg_6->maximum_y > local_5->position.y ? arg_6->maximum_y : local_5->position.y;
                arg_6->maximum_z = arg_6->maximum_z > local_5->position.z ? arg_6->maximum_z : local_5->position.z;
            }
            else
            {
                particle_on_death(arg_2, (s_particle_velocity_view *)local_5, (s_particle_emitter_count *)arg_1);
                record_pool_release(g_particle_pool, local_2);
                if (local_3)
                    local_3->next_index = local_6;
                else
                    arg_1->first_particle_index = local_6;
            }
            local_2 = local_6;
        }
        if (local_0 && arg_1->first_particle_index != NONE)
            particle_apply_motion_rules((s_particle_motion_rules *)local_0, arg_1->first_particle_index, arg_2, arg_3, arg_5);
        if (((byte const *)arg_4)[0x16] & 1 && local_4)
            arg_2->simulates_particles = false;
    }
}


struct s_particle_emitter_datum;
void particle_emitter_clear_particles(s_particle_emitter_datum *arg_0);
extern dword g_render_frame_number;

struct s_248751
{
    byte field_0;
    byte field_1;
    word field_2;
    real field_4;
    real field_8;
};

class c_particle_size_interface
{
public:
    virtual void particle_location_update_particles() = 0;
    virtual void function_248751() = 0;
    virtual void function_248752() = 0;
    virtual void function_248753() = 0;
    virtual void function_248754() = 0;
    virtual void function_248755() = 0;
    virtual void function_248756() = 0;
    virtual void function_248757() = 0;
    virtual void function_248758() = 0;
    virtual void function_248759() = 0;
    virtual void function_24875a() = 0;
    virtual void function_24875b() = 0;
    virtual void function_24875c() = 0;
    virtual void function_24875d() = 0;
    virtual void function_24875e() = 0;
    virtual void function_24875f() = 0;
    virtual void function_248760() = 0;
    virtual void function_248761() = 0;
    virtual void function_248762() = 0;
    virtual real function_248763() = 0;
};

class c_particle_location_updater : public s_effect_particle_system_definition
{
public:
    void particle_location_update_particles(s_particle_system_datum *arg_2, real arg_3, byte *arg_1);
};

// Steps the particles in each emitter, clears stale particles when allowed and updates the bounding sphere.
// @retail 0x248750
void c_particle_location_updater::particle_location_update_particles(s_particle_system_datum *arg_2, real arg_3, byte *arg_1)
{
    s_effect_particle_system_definition const *arg_0 = this;
    real local_0 = 0.0f;
    s_particle_position_bounds local_1;
    local_1.minimum_x = local_1.maximum_x = *(real *)(arg_1 + 0x10);
    local_1.minimum_y = local_1.maximum_y = *(real *)(arg_1 + 0x14);
    local_1.minimum_z = local_1.maximum_z = *(real *)(arg_1 + 0x18);
    long local_2 = 0;
    long local_3 = *(long *)(arg_1 + 4);
    while (local_3 != NONE)
    {
        s_particle_emitter_chain_entry *local_4 = &((s_particle_emitter_chain_entry *)g_particle_emitter_pool->data)[local_3 & 0xffff];
        if (local_2 < arg_0->emitter_count)
        {
            s_particle_emitter_dynamics *local_5 = &(*(s_particle_emitter_dynamics **)arg_0->emitters)[local_2];
            real local_10 = local_5->range.get_range_maximum();
            if (local_10 > local_0)
                local_0 = local_10;
        }
        particle_emitter_update_particles(local_4, arg_2, arg_1, arg_0, arg_3, &local_1, &(*(s_particle_emitter_dynamics const **)arg_0->emitters)[local_2]);
        local_3 = local_4->next_index;
        ++local_2;
    }
    if (*(long *)(arg_1 + 0x30) + 1 < (long)g_render_frame_number && !TEST_FIELD_BIT(arg_0->persists_offscreen))
    {
        for (long local_11 = *(long *)(arg_1 + 4); local_11 != NONE; )
        {
            s_particle_emitter_chain_entry *local_12 = &((s_particle_emitter_chain_entry *)g_particle_emitter_pool->data)[local_11 & 0xffff];
            particle_emitter_clear_particles((s_particle_emitter_datum *)local_12);
            local_11 = local_12->next_index;
        }
    }
    *(real *)(arg_1 + 0x20) = (local_1.minimum_x + local_1.maximum_x) * 0.5f;
    *(real *)(arg_1 + 0x24) = (local_1.minimum_y + local_1.maximum_y) * 0.5f;
    *(real *)(arg_1 + 0x28) = (local_1.minimum_z + local_1.maximum_z) * 0.5f;
    vector3f local_13;
    local_13.i = local_1.maximum_x - *(real *)(arg_1 + 0x20);
    local_13.j = local_1.maximum_y - *(real *)(arg_1 + 0x24);
    local_13.k = local_1.maximum_z - *(real *)(arg_1 + 0x28);
    c_particle_size_interface *local_14 = (c_particle_size_interface *)particle_object_for_tag(arg_0->tag_index);
    *(real *)(arg_1 + 0x2c) = local_14->function_248763() * local_0 +
        (real)sqrt(local_13.i * local_13.i + local_13.j * local_13.j + local_13.k * local_13.k);
}
