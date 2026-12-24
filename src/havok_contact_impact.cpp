// @flags /O2 /Gr /arch:SSE
// The speed math sits in the two inline helpers below, not in the body, because of the whole-program pass: a function
// that itself declares a 16-aligned local (`__m128`) is marked before inlining, and the functions it calls then stop
// taking arguments in ebx; the mark passes on through a callee built with /Ob1 to that callee's own callees. With the
// `__m128` locals written in this body, havok_component_record_impact_speed (called here, an /Ob1 file) passed the mark on to 0x182b90, whose
// fourth argument moved from ebx to the stack, and matched havok_component_record_impact_speed and havok_combine_contact_materials were lost (the earlier BLOCKED-BY
// havok_get_contact_material). A helper's locals join this frame only after inlining: the body matches retail (frame aligned to 16 as in
// retail, 600 of 600 bytes) and havok_get_contact_material keeps its ebx argument.
#include "havok_components.h"

struct s_havok_contact_alignment_test;
struct s_component_contact_pair;
bool havok_contact_is_face_on(s_havok_contact_alignment_test *);
void havok_component_record_impact_speed(s_component_contact_pair const *, s_havok_component *, real);

/* an entity's property value written to an output slot (0 when it has no such property) */
static __forceinline void havok_entity_property_out(hkEntity const *entity, dword key, long *out)
{
    for (long i = 0; i < entity->m_property_count; i++)
    {
        if (entity->m_properties[i].m_key == key)
        {
            *out = entity->m_properties[i].m_value.m_data;
            return;
        }
    }
    *out = 0;
}

/* contact entity property lookup: moving entity's body index (0x2002) and opposing entity's component index (0x2001) */
struct s_contact_entity_lookup
{
    long *moving_body_index;
    long opposing_component_index;

    __forceinline s_contact_entity_lookup(hkEntity const *moving, hkEntity const *opposing, long *body_out)
        : moving_body_index(body_out)
    {
        havok_entity_property_out(moving, 0x2002, moving_body_index);
        opposing_component_index = havok_entity_property_get(opposing, 0x2001);
    }
};

/* the length of a vector's first three components */
static __forceinline void havok_vector_length3(hkVector4 const &vector, real *length)
{
    __m128 squared = _mm_mul_ps(vector.m_quad, vector.m_quad);
    __m128 accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0x55), squared);
    accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0xaa), accumulated);
    accumulated = _mm_sqrt_ss(accumulated);
    _mm_store_ss(length, accumulated);
}

/* the length of the difference of two vectors (first three components) */
static __forceinline void havok_vector_distance3(hkVector4 const &a, hkVector4 const &b, real *length)
{
    __m128 difference = _mm_sub_ps(a.m_quad, b.m_quad);
    difference = _mm_mul_ps(difference, difference);
    __m128 sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0x55), difference);
    sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0xaa), sum);
    sum = _mm_sqrt_ss(sum);
    _mm_store_ss(length, sum);
}

/* decides whether a contact records an impact for the moving entity based on contact speed and object state */
// @retail 0x279410
bool __cdecl havok_contact_try_record_impact(s_component_contact_pair const *pair, hkEntity *moving,
    hkEntity *opposing, real limit, real reduction, real approach)
{
    long slot = havok_entity_property_get(moving, 0x2001);
    long opposite_slot;
    {
        long body_index;
        s_contact_entity_lookup lookup(moving, opposing, &body_index);
        opposite_slot = lookup.opposing_component_index;
    }
    s_havok_component *part = havok_component_get(slot);
    byte *entity = (byte *)havok_object_get(part->object_index);
    s_havok_component *other_part = opposite_slot != NONE ? havok_component_get(slot) : NULL;
    byte *second_entity = other_part ? (byte *)havok_object_get(other_part->object_index) : NULL;

    real absolute_speed;
    havok_vector_length3(((hkRigidBody *)moving)->m_motion->m_linear_velocity, &absolute_speed);
    real speed = absolute_speed;
    if (((hkRigidBody *)opposing)->m_motion->kind_code() != 7)
    {
        real relative_speed;
        havok_vector_distance3(((hkRigidBody *)moving)->m_motion->m_linear_velocity,
            ((hkRigidBody *)opposing)->m_motion->m_linear_velocity, &relative_speed);
        if (absolute_speed > relative_speed)
            speed = relative_speed;
    }

    byte *current = NULL;
    if (entity[0xaa] == 0)
    {
        current = (byte *)havok_object_get(part->object_index);
        if (current[0x3dd] && second_entity && second_entity[0xaa] == 0)
            return false;
    }
    bool result;
    if (current && !current[0x34b])
    {
        real projected = approach;
        if (projected > speed)
            projected = speed;
        result = projected > limit;
        if (!result && speed > limit && !havok_contact_is_face_on((s_havok_contact_alignment_test *)pair))
            result = true;
    }
    else if (speed > limit)
        result = true;
    else
        return false;
    if (result)
        havok_component_record_impact_speed(pair, part, speed - reduction);
    return result;
}
