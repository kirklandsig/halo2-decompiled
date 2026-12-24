// @flags /O2 /arch:SSE /Gr
// The bodies and query volumes of a vehicle's physics component, and the search for the height at which a
// body has room.
#include "base_definitions.h"
#include "havok_component_query_volumes.h"
#include <float.h>
#include <new>

extern hkWorld *g_physics_simulation_world;

long __stdcall havok_component_build_from_model(s_havok_component *component, bool first, bool second, bool third);
__declspec(noinline) void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);
struct s_havok_transform;
void havok_transform_from_matrix(s_havok_transform *result, transform4x3f const *matrix);
bool vehicle_is_disabled_by_damage(long object_index);
bool vehicle_get_contact_query_bounds(s_havok_component *component, void const *definition_physics, void *buffer);

// The list of a vehicle's sphere sets, one for each friction point; slot10 gives their number.
class c_havok_vehicle_shape_list
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void slot4() = 0;
    virtual void slot5() = 0;
    virtual void slot6() = 0;
    virtual void slot7() = 0;
    virtual void slot8() = 0;
    virtual void slot9() = 0;
    virtual long slot10() = 0;
};

__declspec(noinline) void havok_component_build_vehicle_bodies(s_havok_component *component);

// Builds the bodies of a vehicle, all fixed if the vehicle has fixed motion (bit 2 of its byte at +0x348).
// With a main body it also gets up to two query volumes on collision layer 0xc: one of the shape of its
// friction points, a single sphere set without the list around it, and one of the box in its physics
// definition (+0x2ac). A vehicle that damage has disabled gets the box only if bit 1 of the flags of the
// definition's shape block (+0x3c) is set. The member rigid_body of the component holds the first volume and
// not a body.
// @retail 0x1d56f0
void havok_component_build_vehicle_bodies(s_havok_component *component)
{
    byte *object = *(byte **)((byte *)g_object_headers->data + (component->object_index & 0xffff) * 12 + 8);
    byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
    bool enabled = (bool)((object[0x348] >> 2) & 1);
    component->maximum_body_level = (byte)havok_component_build_from_model(component, enabled, false, true);
    char index = component->main_rigid_body_index;
    if (index >= 0 && index < component->rigid_bodies.size)
    {
        // Written this way to match the original's code.
        short const &converted_index = (short)index;
        if (converted_index != NONE)
        {
            byte *physics = definition + 0x2ac;
            bool skip = false;
            if (*(long *)(definition + 0x2f8))
            {
                byte *shape = *(byte **)(physics + 0x50);
                if (*(long *)(shape + 0x38) > 0)
                {
                    if (((c_havok_vehicle_shape_list *)shape)->slot10() <= 1)
                        shape += 0x60;
                    if (shape)
                    {
                        c_contact_query_transform_info info;
                        transform4x3f matrix;
                        havok_component_object_matrix_get(component, &matrix);
                        info.shape = shape;
                        info.filter = ((component->object_index + 1) << 16) | 0xc;
                        havok_transform_from_matrix((s_havok_transform *)&info.transform, &matrix);
                        component->rigid_body = (hkRigidBody *)::new (contact_query_allocate(sizeof(c_contact_query_transform_volume))) c_contact_query_transform_volume(&info);
                    }
                }
                if (*(long *)(physics + 0x4c))
                {
                    skip = (bool)((*(dword *)(*(byte **)(physics + 0x50) + 0x3c) >> 1) & 1);
                }
            }
            if (skip || !vehicle_is_disabled_by_damage(component->object_index))
            {
                real bounds[6];
                if (vehicle_get_contact_query_bounds(component, physics, bounds))
                {
                    c_contact_query_bounds_info info;
                    info.lower.set(bounds[0], bounds[2], bounds[4]);
                    info.upper.set(bounds[1], bounds[3], bounds[5]);
                    info.filter = ((component->object_index + 1) << 16) | 0xc;
                    component->query_bounds_volume = (long)new c_contact_query_bounds_volume(&info);
                }
            }
        }
    }
}

/* Moves a body up by step_count steps, or down if step_count is negative, as far as there is room. The shape
   is tested first at the full distance and then one step closer each time, but not at the body's own height.
   At the first place where it touches nothing the body is put there, settled_steps receives the number of
   tests made, with the sign of step_count, and the result is true. Otherwise the body stays where it is.
   Floating point exceptions are masked during the tests. It is a member function to match the original's
   code. */
// @retail 0x1d5120
bool s_havok_component::havok_component_adjust_body_height(long rigid_body_index, long collision_layer, long shape_address,
 real step_height, long step_count, long *settled_steps)
{
 bool is_adjusted = false;
 _control87(0x9001f, 0x8001f);
 _mm_setcsr(_mm_getcsr() | 0x1f80);
 hkTransform pose;
 c_contact_query_transform_volume *volume;
 {
  c_contact_query_transform_info volume_info;
  pose.set(havok_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);
  volume_info.transform.set(pose);
  volume_info.shape = (void *)shape_address;
  ((real *)&pose.m_translation.m_quad)[2] += (real)step_count * step_height;
  volume_info.filter = ((object_index + 1) << 16) | collision_layer;
  volume = new c_contact_query_transform_volume(&volume_info);
 }
 ((c_contact_query_world *)g_physics_simulation_world)->add(volume);
 c_contact_presence presence;
 bool goes_up = step_count > 0;
 long remaining_steps = step_count - (goes_up ? 1 : -1);
 while (goes_up ? remaining_steps >= 0 : remaining_steps <= 0)
 {
  presence.found = false;
  ((hkRigidBody *)volume)->pose_write(pose);
  ((c_contact_query_dispatch *)volume)->query(&presence);
  if (!presence.found)
  {
   *settled_steps = step_count - remaining_steps;
   hkTransform body_transform;
   body_transform.m_rotation.m_col0.set(pose.m_rotation.m_col0(0), pose.m_rotation.m_col0(1), pose.m_rotation.m_col0(2));
   body_transform.m_rotation.m_col1.set(pose.m_rotation.m_col1(0), pose.m_rotation.m_col1(1), pose.m_rotation.m_col1(2));
   body_transform.m_rotation.m_col2.set(pose.m_rotation.m_col2(0), pose.m_rotation.m_col2(1), pose.m_rotation.m_col2(2));
   hkVector4 translation;
   translation.set(pose.m_translation(0), pose.m_translation(1), pose.m_translation(2));
   body_transform.m_translation = translation;
   rigid_body_transform_set(rigid_body_index, &body_transform);
   is_adjusted = true;
   break;
  }
  ((real *)&pose.m_translation.m_quad)[2] += (goes_up ? -1.0f : 1.0f) * step_height;
  if (goes_up)
   remaining_steps--;
  else
   remaining_steps++;
 }
 ((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
 havok_reference_remove((c_havok_reference_counted *)volume);
 _mm_setcsr(_mm_getcsr() & 0xffffffc0);
 _clearfp();
 _control87(0x9001f, 0xfffff);
 return is_adjusted;
}
