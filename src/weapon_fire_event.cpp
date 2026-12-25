// @flags /O2 /arch:SSE /Gr
/* The network event of a weapon that fires: this file holds the part that plays the shot on the receiving
   machine. The rest of the event is in simulation_item_events.cpp. */

#include "object_kinds.h"
#include "simulation_event_shots.h"
#include "unit_requests.h"
#include "effects.h"
#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "item_and_device_entities.h"
#include <string.h>
#include <xmmintrin.h>
#include "object_surface_lighting.h"
#include "weapons.h"
#include "object_nodes_access.h"
#include "matrix_products.h"
#include "record_pool.h"
#include "simulation_entity_object.h"
#include "layout_checks.h"

/* an entry of the object table */
struct s_z_event_header
{
    word identifier;
    byte flags, type;
    dword unknown04;
    byte *object;
};

/* The event carries the two aim values, the target's simulation entity and its marker index. */
void simulation_aim_target_to_object(s_aim_target_result const *source, s_object_relevance_source *result);

/* The unit supplies the weapon slot. Its gunner, if present, receives the aim target. */
struct s_fire_event_unit
{
    byte unknown000[0x10a];
    word unknown_bits0 : 2;
    word body_depleted : 1;
    word unknown_bits3 : 13;
    byte unknown10c[0x1c8 - 0x10c];
    s_object_relevance_source aim_target;
    byte unknown1ec[0x218 - 0x1ec];
    long weapon_object_indices[4];
    byte unknown228[0x24c - 0x228];
    long gunner_index;
};

/* The weapon stores the lock target separately from the unit's aim target. */
struct s_fire_event_weapon
{
    long definition_index;
    byte unknown004[0x177 - 4];
    char target_marker_index;
    byte unknown178[0x194 - 0x178];
    long target_object_index;
};

/* a barrel of a weapon definition (0xec bytes) */
struct s_fire_event_barrel
{
    dword unknown_bits0 : 13;
    dword uses_lock_on_target : 1;
    dword unknown_bits14 : 18;
    byte unknown04[0xec - 4];
};
CHECK_SIZE(s_fire_event_barrel, 0xec);

/* Replays a shot if the weapon definition and barrel match. The first entity names the weapon directly
   or a living unit whose slot selects it. Only the unit path applies the sender's aim and lock target.
   The relative aim point is valid only for this shot. Success means the shot was attempted. */
// @retail 0xa2ba0
bool c_weapon_fire_event::v11(long a, long const *entities, long c, void const *data)
{
    bool result = false;
    long entity = simulation_entity_get_object(entities[0]);

    if (entity != NONE)
    {
        s_z_event_header *header = (s_z_event_header *)g_object_headers->data + (entity & 0xffff);
        long type = header->type;
        s_weapon_fire_event_data const *event = (s_weapon_fire_event_data const *)data;
        long unit_index = NONE;
        long weapon_index = NONE;

        if (type == _object_kind_weapon)
        {
            weapon_index = entity;
        }
        else if (((1 << type) & k_object_unit_mask) && event->slot >= 0 && event->slot < 4 &&
            !(bool)((s_fire_event_unit *)header->object)->body_depleted)
        {
            s_fire_event_unit *unit = (s_fire_event_unit *)header->object;

            weapon_index = unit->weapon_object_indices[event->slot];
            unit_index = unit->gunner_index != NONE ? unit->gunner_index : entity;
        }
        if (weapon_index != NONE)
        {
            s_fire_event_weapon *weapon = (s_fire_event_weapon *)((s_z_event_header *)g_object_headers->data)[weapon_index & 0xffff].object;
            byte *definition = g_tag_instances[weapon->definition_index & 0xffff].bytes;

            if (event->definition_index == weapon->definition_index && event->barrel >= 0 && event->barrel < *(long *)(definition + 0x2d0))
            {
                if (unit_index != NONE)
                {
                    s_fire_event_unit *unit = (s_fire_event_unit *)((s_z_event_header *)g_object_headers->data)[unit_index & 0xffff].object;
                    s_object_relevance_source source;

                    source.object_index = NONE;
                    source.identifier = NONE;
                    source.controlling_player_index = NONE;
                    source.first = 0.0f;
                    source.second = 0.0f;
                    source.flags = 0;
                    simulation_aim_target_to_object(&event->relevance, &source);
                    if ((source.first > 0.0f || source.second > 0.0f) && source.object_index != NONE)
                        unit->aim_target = source;
                    if ((bool)(*(s_fire_event_barrel **)(definition + 0x2d4))[event->barrel].uses_lock_on_target && event->has_lock_target)
                    {
                        long target_object_index = simulation_entity_get_object(event->target_entity_index);

                        if (target_object_index != NONE && event->target_marker_index != NONE)
                        {
                            weapon->target_marker_index = (char)event->target_marker_index;
                            weapon->target_object_index = target_object_index;
                        }
                    }
                    if (event->has_relative_aim_point && entities[1] != NONE)
                    {
                        long target = simulation_entity_get_object(entities[1]);

                        if (target != NONE)
                        {
                            long count = 0;
                            transform4x3f *matrices = object_nodes_get(target, &count);

                            if (event->node >= 0 && event->node < count)
                            {
                                transform4x3f_apply_point(&matrices[event->node], &event->point, &unit->aim_target.point);
                                unit->aim_target.flags |= 2;
                            }
                        }
                    }
                    unit_set_aim_and_look(unit_index, (vector3f *)&event->direction);
                }
                weapon_barrel_take_shot(weapon_index, (short)event->barrel);
                weapon_barrel_begin_recovery(weapon_index, (short)event->barrel);
                weapon_fire_pending_barrels(weapon_index);
                if (unit_index != NONE && event->has_relative_aim_point)
                {
                    s_fire_event_unit *unit = (s_fire_event_unit *)((s_z_event_header *)g_object_headers->data)[unit_index & 0xffff].object;
                    s_object_relevance_source *relevance = &unit->aim_target;

                    relevance->flags &= ~2;
                }
                result = true;
            }
        }
    }
    return result;
}
