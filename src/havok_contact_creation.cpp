#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "impacts.h"
// @flags /O2 /arch:SSE /Gr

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

class c_havok_impact_shape_view
{
public:
    virtual void function_277b81() = 0;
    virtual void function_277b82() = 0;
    virtual void function_277b83() = 0;
    virtual void function_277b84() = 0;
    virtual void function_277b85() = 0;
    virtual long havok_impact_get_shape_type() = 0;
    byte field_4[0xc];
    long surface_index;
    byte field_14[6];
    char surface_flags;
};

PRIVATE __forceinline void havok_entity_get_body_indices(hkEntity *arg_0, long *arg_1, long *arg_2)
{
    *arg_1 = havok_entity_property_get(arg_0, 0x2001);
    *arg_2 = havok_entity_property_get(arg_0, 0x2002);
}

// Adds and updates a contact, links an eligible impact and returns the contact index or -1.
// @retail 0x277b80
long __stdcall havok_component_record_contact_and_impact(void *arg_0, bool arg_1, real arg_2,
    c_havok_contact_manager_view *arg_3, short arg_4, s_havok_material_body *arg_5, s_havok_material_body *arg_6,
    hkEntity *arg_7, hkEntity *arg_8, c_havok_impact_shape_view **arg_9)
{
    
    long local_0;
    long local_1;
    long local_2;
    long local_3;
    havok_entity_get_body_indices(arg_7, &local_0, &local_1);
    havok_entity_get_body_indices(arg_8, &local_2, &local_3);
    s_havok_component *local_4 = havok_component_get(local_0);
    long result = NONE;
    if (!TEST_FIELD_BIT(local_4->outside_world_flags & 1))
    {
        long local_5;
        s_havok_component *local_6 = local_2 == NONE ? NULL : havok_component_get(local_2);
        long local_7 = local_6 ? local_6->object_index : NONE;
        char local_12 = 0;
        long local_13 = NONE;
        c_surface_material_index local_9(g_havok_default_material_index);
        c_surface_material_index local_8(g_havok_default_material_index);
        real local_11 = 1.0f;
        real local_10 = 0.0f;
        havok_combine_contact_materials(&local_11, &local_10, &local_9.m_index, &local_8.m_index,
            arg_5, arg_6, local_0, local_2);
        if ((*arg_9)->havok_impact_get_shape_type() == 0x18)
        {
            local_13 = (*arg_9)->surface_index;
            local_12 = (*arg_9)->surface_flags;
        }
        long local_14 = havok_cd_body_shape_key_get((s_havok_cd_body const *)arg_6);
        local_5 = NONE;
        if (local_4->flags & 1)
            local_5 = havok_component_contact_add(local_4, arg_4, *(void const **)&arg_2, local_14, local_13,
                local_7, local_12, arg_7, arg_8, local_11, local_10, local_9.m_index, local_8.m_index);
        result = local_5;
        if (result != NONE)
        {
            s_havok_component_element48 *local_15 = &local_4->contacts.data[result];
            havok_component_update_contact((s_havok_component_contact_view *)local_15, arg_3, true, arg_1, local_0,
                havok_entity_property_2002_get(arg_7));
            s_impact_data local_16;
            impact_data_set(&local_16, true, local_0, local_1, local_9,
                local_2, local_3, local_8, &local_15->position,
                &local_15->normal, NONE, NULL);
            long local_17 = havok_component_impact_find(local_4, (s_havok_impact_contact const *)&local_16, true);
            if (local_17 == NONE)
            {
                if ((!local_6 || havok_component_impact_find(local_6,
                    (s_havok_impact_contact const *)&local_16, false) == NONE)
                    && impact_components_valid(local_16.component_a, local_16.component_b))
                {
                    real local_18 = impact_distance_squared_to_nearest_player(&local_16.position, 1);
                    if (havok_component_impact_make_room(local_16.rigid_body_index_a, local_4, local_18))
                    {
                        local_17 = impact_new(&local_16, 1);
                        havok_component_impact_add(local_4, local_17);
                    }
                }
            }
            if (local_17 != NONE)
            {
                byte *local_19 = (byte *)g_impacts->data + (local_17 & 0xffff) * 0xa0;
                local_15->impact_index = local_17;
                ++*(short *)(local_19 + 8);
            }
        }
    }
    /* the first parameter is unused, but every caller passes it on the stack */
    void *const *local_20 = &arg_0;
    void *local_21 = *local_20;
    return result;
}
