// @flags /O2 /Gr /arch:SSE
// Deciding whether a contact is hard enough to count as an impact on a moving body, by its speed. The contact
// speed limiter asks this and slows the body down when the answer is yes.
#include "havok_components.h"

struct s_havok_contact_alignment_test;
struct s_component_contact_pair;
bool havok_contact_is_face_on(s_havok_contact_alignment_test *);
void havok_component_record_impact_speed(s_component_contact_pair const *, s_havok_component *, real);

/* Writes the value of an entity's property, or 0 if it has no such property. */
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

/* Looks up the moving entity's body index (property 0x2002) and the opposing entity's component index
   (property 0x2001). Nothing reads the body index. Written this way to match the original's code. */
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

/* The length of a vector's first three components. The vector math of this file sits in these two helpers and
   not in the function below, to match the original's code. */
static __forceinline void havok_vector_length3(hkVector4 const &vector, real *length)
{
    __m128 squared = _mm_mul_ps(vector.m_quad, vector.m_quad);
    __m128 accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0x55), squared);
    accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0xaa), accumulated);
    accumulated = _mm_sqrt_ss(accumulated);
    _mm_store_ss(length, accumulated);
}

/* The length of the difference of two vectors, over the first three components. */
static __forceinline void havok_vector_distance3(hkVector4 const &a, hkVector4 const &b, real *length)
{
    __m128 difference = _mm_sub_ps(a.m_quad, b.m_quad);
    difference = _mm_mul_ps(difference, difference);
    __m128 sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0x55), difference);
    sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0xaa), sum);
    sum = _mm_sqrt_ss(sum);
    _mm_store_ss(length, sum);
}

/* Tells whether the contact is an impact for the moving entity, and if so records the speed above `reduction`
   in its component. The speed is the entity's own, or the relative one if that is lower and the opposing body
   is not fixed (motion kind 7). It must be greater than `limit`. For a biped (object type 0 at +0xaa) whose
   ragdoll_mode (+0x34b) is 0, the approach speed must be greater too, unless the contact is not face on. The
   original looks up the moving entity's component a second time where the opposing one seems meant. So a
   biped with the byte +0x3dd set never has an impact with a body that belongs to any component. */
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
