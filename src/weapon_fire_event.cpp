// @flags /O2 /arch:SSE /Gr
/* The network event of a weapon that fires: this file holds the part that plays the shot on the receiving
   machine. The rest of the event is in simulation_item_events.cpp. */

#include "unit_requests.h"
#include "effects.h"
#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_types_21_2.h"
#include <string.h>
#include <xmmintrin.h>

/* an entry of the object table */
struct s_z_event_header
{
    word identifier;
    byte flags, type;
    dword unknown04;
    byte *object;
};

void unit_set_aim_and_look(long unit_index, vector3f *direction);
void __stdcall weapon_barrel_take_shot(long weapon_index, short barrel);
void weapon_barrel_begin_recovery(long weapon_index, short barrel);
void __stdcall weapon_fire_pending_barrels(long weapon_index);
transform4x3f *object_nodes_get(long object_index, long *count);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *result);

/* what a unit aims at (0x24 bytes, at +0x1c8 of the unit) */
struct s_object_relevance_source
{
    long object_index, identifier;
    long controlling_player_index;
    point3f point;
    word flags;                           /* 2: point is valid */
    word unknown1a;
    real first, second;
};
typedef char assert_object_relevance_source_size[(sizeof(s_object_relevance_source) == 0x24) ? 1 : -1];

/* The event carries the two aim values, the target's simulation entity and its marker index. */
struct s_object_relevance_result
{
    real first, second;
    long object_index, identifier;
};
void simulation_aim_target_to_object(s_object_relevance_result const *source, s_object_relevance_source *result);

/* The data of the event (0x44 bytes). slot is the weapon's place among the unit's four. If
   has_relative_aim_point is set, point is relative to the given node of the event's second entity. The
   attachment is the target that the weapon has locked on to and the marker on it. */
struct s_weapon_fire_event_data
{
    long slot;
    long definition_index;
    long barrel;
    bool has_relative_aim_point;
    short node;
    point3f point;
    vector3f direction;
    s_object_relevance_result relevance;
    bool has_lock_target;
    long attachment_object;
    long attachment;
};
typedef char assert_weapon_fire_event_data_size[(sizeof(s_weapon_fire_event_data) == 0x44) ? 1 : -1];

/* The unit supplies the weapon slot. Its gunner, if present, receives the aim target. */
struct s_fire_event_unit
{
    byte unknown000[0x10a];
    word unknown_bits0 : 2;
    word suppressed : 1;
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
typedef char assert_fire_event_barrel_size[(sizeof(s_fire_event_barrel) == 0xec) ? 1 : -1];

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

        if (type == 2)
        {
            weapon_index = entity;
        }
        else if (((1 << type) & 3) && event->slot >= 0 && event->slot < 4 &&
            !(bool)((s_fire_event_unit *)header->object)->suppressed)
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
                        long attachment_object = simulation_entity_get_object(event->attachment_object);

                        if (attachment_object != NONE && event->attachment != NONE)
                        {
                            weapon->target_marker_index = (char)event->attachment;
                            weapon->target_object_index = attachment_object;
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
