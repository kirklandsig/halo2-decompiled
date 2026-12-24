// @flags /O2 /arch:SSE /Gr
// A physics component records contacts with other bodies. A contact can link to an impact
// that supplies sounds and effects.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "impacts.h"

struct s_havok_material_body;
struct s_havok_cd_body;
struct s_havok_impact_contact;
struct s_havok_component_contact_view;
class c_havok_contact_manager_view;
extern short g_havok_default_material_index;
extern s_record_pool *g_impacts;
void havok_combine_contact_materials(real *, real *, short *, short *, s_havok_material_body *, s_havok_material_body *, long, long);
long havok_cd_body_shape_key_get(s_havok_cd_body const *);
long havok_entity_property_2002_get(hkEntity const *);
long __stdcall havok_component_contact_add(s_havok_component *, short, void const *,
    long, long, long, char, hkEntity *, hkEntity *, real, real, short, short);
void havok_component_update_contact(s_havok_component_contact_view *, c_havok_contact_manager_view *, bool, bool, long, long);
long havok_component_impact_find(s_havok_component *, s_havok_impact_contact const *, bool);
bool havok_component_impact_make_room(long, s_havok_component *, real);
bool impact_components_valid(long, long);
real impact_distance_squared_to_nearest_player(point3f const *, long);
long impact_new(s_impact_data const *, long);
void havok_component_impact_add(s_havok_component *, long);

// The surface index and flags are read only for a single collision surface (shape type 0x18).
class c_havok_impact_shape_view
{
public:
    virtual void havok_impact_shape_destroy() = 0;
    virtual void havok_impact_shape_get_name() = 0;
    virtual void havok_impact_shape_set_name() = 0;
    virtual void havok_impact_shape_get_descriptor() = 0;
    virtual void function_277b85() = 0;
    virtual long havok_impact_get_shape_type() = 0;
    byte field_4[0xc];
    long surface_index;
    byte field_14[6];
    char surface_flags;
};

// Properties 0x2001 and 0x2002 identify the component and the rigid body within it.
PRIVATE __forceinline void havok_entity_get_body_indices(hkEntity *entity, long *component_index, long *rigid_body_index)
{
    *component_index = havok_entity_property_get(entity, 0x2001);
    *rigid_body_index = havok_entity_property_get(entity, 0x2002);
}

// Returns the contact index in own_body's component or NONE. The component must track contacts
// (bit 0 of flags) and be in the world (bit 0 of outside_world_flags clear). The second body
// gets the reversed normal. The other body need not belong to a component.
// @retail 0x277b80
long __stdcall havok_component_record_contact_and_impact(void *listener, bool is_second_body, real mass_scale,
    c_havok_contact_manager_view *contact_manager, short contact_id, s_havok_material_body *own_side, s_havok_material_body *other_side,
    hkEntity *own_body, hkEntity *other_body, c_havok_impact_shape_view **other_shape)
{
    long component_index;
    long rigid_body_index;
    long other_component_index;
    long other_rigid_body_index;
    havok_entity_get_body_indices(own_body, &component_index, &rigid_body_index);
    havok_entity_get_body_indices(other_body, &other_component_index, &other_rigid_body_index);
    s_havok_component *component = havok_component_get(component_index);
    long result = NONE;
    if (!TEST_FIELD_BIT(component->outside_world_flags & 1))
    {
        long added_index;
        s_havok_component *other_component = other_component_index == NONE ? NULL : havok_component_get(other_component_index);
        long other_object_index = other_component ? other_component->object_index : NONE;
        char other_surface_flags = 0;
        long other_surface_index = NONE;
        c_surface_material_index own_material(g_havok_default_material_index);
        c_surface_material_index other_material(g_havok_default_material_index);
        real friction = 1.0f;
        real restitution = 0.0f;
        havok_combine_contact_materials(&friction, &restitution, &own_material.m_index, &other_material.m_index,
            own_side, other_side, component_index, other_component_index);
        if ((*other_shape)->havok_impact_get_shape_type() == 0x18)
        {
            other_surface_index = (*other_shape)->surface_index;
            other_surface_flags = (*other_shape)->surface_flags;
        }
        long other_shape_key = havok_cd_body_shape_key_get((s_havok_cd_body const *)other_side);
        added_index = NONE;
        if (component->flags & 1)
            added_index = havok_component_contact_add(component, contact_id, *(void const **)&mass_scale, other_shape_key, other_surface_index,
                other_object_index, other_surface_flags, own_body, other_body, friction, restitution, own_material.m_index, other_material.m_index);
        result = added_index;
        if (result != NONE)
        {
            s_havok_component_element48 *contact = &component->contacts.data[result];
            havok_component_update_contact((s_havok_component_contact_view *)contact, contact_manager, true, is_second_body, component_index,
                havok_entity_property_2002_get(own_body));
            s_impact_data impact_data;
            impact_data_set(&impact_data, true, component_index, rigid_body_index, own_material,
                other_component_index, other_rigid_body_index, other_material, &contact->position,
                &contact->normal, NONE, NULL);
            // A match here must pass the position test. A match on the other component skips
            // that test and prevents a new impact without linking this contact to the other impact.
            long linked_impact_index = havok_component_impact_find(component, (s_havok_impact_contact const *)&impact_data, true);
            if (linked_impact_index == NONE)
            {
                if ((!other_component || havok_component_impact_find(other_component,
                    (s_havok_impact_contact const *)&impact_data, false) == NONE)
                    && impact_components_valid(impact_data.component_a, impact_data.component_b))
                {
                    // With no match on either side, the distance to the nearest player helps
                    // decide whether an existing impact can give up its place to this one.
                    real player_distance_squared = impact_distance_squared_to_nearest_player(&impact_data.position, 1);
                    if (havok_component_impact_make_room(impact_data.rigid_body_index_a, component, player_distance_squared))
                    {
                        linked_impact_index = impact_new(&impact_data, 1);
                        havok_component_impact_add(component, linked_impact_index);
                    }
                }
            }
            if (linked_impact_index != NONE)
            {
                // Each 0xa0-byte impact record counts its references at offset 8.
                byte *impact_record = (byte *)g_impacts->data + (linked_impact_index & 0xffff) * 0xa0;
                contact->impact_index = linked_impact_index;
                ++*(short *)(impact_record + 8);
            }
        }
    }
    // The listener is not used. These two lines are written this way to match the original's code.
    void *const *listener_reference = &listener;
    void *unused_listener = *listener_reference;
    return result;
}
