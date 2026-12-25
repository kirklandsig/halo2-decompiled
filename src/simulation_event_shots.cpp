// @flags /O2 /arch:SSE /Gr
/* Sends the shots of weapons and the hits of projectiles to the other machines of a distributed network
   game. */

#include "base_definitions.h"
#include "collision_result.h"
#include "unit_record.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "game_engine_events.h"
#include "mouse_aim.h"
#include <string.h>
#include "simulation_event_shots.h"
#include "simulation_entity_create.h"
#include "simulation_objects.h"
#include "unit_object_type.h"
#include "weapon_holder.h"
#include "actor_behavior_vehicle_enter.h"
#include "game_loop.h"

/* Whether this machine sends the events that only the host sends: not in the client modes 2 and 4. */
PRIVATE inline bool event_mode_sends(long mode)
{
    switch (mode)
    {
    case 2:
    case 4:
        return false;
    default:
        return true;
    }
}

#define EVENT_OBJECT(index) OBJECT_DATUM_AT(index)
#define EVENT_UNIT(index) ((s_unit_record *)EVENT_OBJECT(index))

/* The host excludes the controlling player's machine. If the unit has no controlling player of its
   own, the gunner's player is used instead. NONE means no machine is excluded. */
PRIVATE __forceinline long event_player(s_object_header_datum const *headers, long index, long mode)
{
    long player = NONE;
    if (4 <= mode && 5 >= mode)
    {
        s_unit_record *object = (s_unit_record *)headers[index & 0xffff].object;
        if ((1 << object->object_type) & 3)
        {
            player = object->controlling_player;
            if (player == NONE && object->gunner_index != NONE)
                player = ((s_unit_record *)headers[object->gunner_index & 0xffff].object)->controlling_player;
        }
    }
    return player;
}

/* The data of the event for a projectile that hits the world. */
struct s_collision_event_data
{
    long definition;
    real first_scale;
    real second_scale;
    vector3f direction;
    point3f point;
    vector3f normal;
    short material;
    short unknown32;
    s_collision_event_data() { memset(&first_scale, 0, 44); }
};

/* The same for a hit on an object, with the node that was hit. */
struct s_collision_target_event_data : s_collision_event_data
{
    bool flag;
    byte unknown35[3];
    long node;
    s_collision_target_event_data() { memset(&flag, 0, 8); }
};

struct s_object_relevance_source;
struct s_object_relevance_result
{
    real first;
    real second;
    long object_index;
    long identifier;
};
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_object_relevance_result *result);

/* In a fire event, slot identifies the weapon in the inventory and group selects its barrel.
   relevance holds the aim target. When linked is set, linked_identifier and linked_slot identify
   the weapon's target entity and the marker on it. */
struct s_action_event_data
{
    long slot;
    long definition;
    long group;
    bool has_relative_position;
    byte unknown0d;
    short node;
    point3f point;
    vector3f direction;
    s_object_relevance_result relevance;
    bool linked;
    byte unknown39[3];
    long linked_identifier;
    long linked_slot;
};

// The host or the firing player's client reports a shot. index identifies the weapon and group the barrel.
// A barrel setting of 1 at +0x34 uses local projectiles without an event. For an immediate attachment,
// target identifies the object and point is relative to its node. Otherwise target is NONE.
// @retail 0xa7d50
void simulation_event_send_weapon_fire(long index, long group, long target, long node, point3f const *point)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5)
    {
        s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
        s_object_common_datum *object = headers[index & 0xffff].object;
        byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
        byte *entry = *(byte **)(definition + 0x2d4) + group * 0xec;
        if (*(short *)(entry + 0x34) != 1)
        {
            long parent = NONE;
            if (((byte *)object)[0x12c] & 1)
                parent = *(long *)((byte *)object + 0x154);
            long slot = weapon_get_inventory_slot(index);
            long objects[2] = {NONE, NONE};
            long source = NONE;
            if (parent != NONE)
            {
                if (slot >= 0 && slot < 4)
                {
                    long linked = ((s_unit_record *)headers[parent & 0xffff].object)->gunner_index;
                    objects[0] = parent;
                    source = linked != NONE ? linked : parent;
                }
            }
            else if (slot == NONE)
                objects[0] = index;
            long subject = objects[0];
            s_object_header_datum *header = &headers[subject & 0xffff];
            if (header->type == 1)
            {
                long linked = ((s_unit_record *)header->object)->gunner_index;
                if (linked == NONE || ((s_unit_record *)headers[linked & 0xffff].object)->controlling_player == NONE)
                    subject = vehicle_get_outermost(subject);
            }
            if (subject != NONE)
            {
                long player;
                bool send = true;
                if (mode != 4)
                    player = event_player(headers, subject, mode);
                else
                {
                    send = simulation_unit_is_local_on_client(subject, 1);
                    player = NONE;
                }
                if (send)
                {
                    s_action_event_data data;
                    memset(&data, 0, sizeof(data));
                    data.slot = slot;
                    data.definition = object->definition_index;
                    data.group = group;
                    data.relevance.first = 0;
                    data.relevance.second = 0;
                    data.relevance.object_index = NONE;
                    data.relevance.identifier = NONE;
                    data.direction = *g_real_math_forward3d;
                    if (target != NONE)
                    {
                        objects[1] = target;
                        data.node = (short)node;
                        data.point = *point;
                        data.has_relative_position = true;
                    }
                    if (source != NONE)
                    {
#if GAME_BUILD
                        if (shot_target_is_sent(EVENT_UNIT(source)->controlling_player, entry))
#endif
                        simulation_aim_target_to_entity((s_object_relevance_source *)&EVENT_UNIT(source)->aim_target, &data.relevance);
                        unit_get_aim_direction(source, &data.direction);
                    }
                    if ((bool)((*(dword *)entry >> 13) & 1))
                    {
                        long linked = *(long *)((byte *)object + 0x194);
                        if (linked != NONE)
                        {
                            long identifier = game_is_distributed_client() ? simulation_object_get_received_entity(linked) : simulation_object_get_owned_entity(linked);
                            if (identifier != NONE)
                            {
                                data.linked_identifier = identifier;
                                data.linked_slot = *(signed char *)((byte *)object + 0x177);
                                data.linked = true;
                            }
                        }
                    }
                    simulation_event_send_excluding_player(player, _simulation_event_weapon_fire, 2, (long)objects, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].send_timeout);
                }
            }
        }
    }
}

// The host reports impacts only for projectiles with an entity. A hit on an object with an entity
// includes the hit node and flag, which indicates whether the projectile stopped. Other hits use
// the world impact event.
// @retail 0xa85c0
void simulation_event_send_projectile_impact(long index, vector3f const *direction,
    s_collision_test_result const *collision, bool flag, real first_scale, real second_scale)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        s_object_common_datum *object = EVENT_OBJECT(index);
        if (object->replication_entity_index != NONE)
        {
            long target;
            if (collision->type == 4 && (target = collision->struck_object_index) != NONE && EVENT_OBJECT(target)->replication_entity_index != NONE)
            {
                struct { long target; s_collision_target_event_data data; } packet;
                s_collision_target_event_data &data = packet.data;
                packet.target = target;
                data.definition = object->definition_index;
                data.direction = *direction;
                data.first_scale = first_scale;
                data.second_scale = second_scale;
                data.normal = collision->plane.n;
                data.point = collision->point;
                data.material = collision->material_type;
                data.node = collision->node_index;
                data.flag = flag;
                simulation_event_send_excluding_player(NONE, _simulation_event_projectile_object_impact, 1, (long)&packet.target, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].send_timeout);
            }
            else
            {
                struct { long target; s_collision_event_data data; } packet;
                s_collision_event_data &data = packet.data;
                data.definition = object->definition_index;
                data.first_scale = first_scale;
                data.second_scale = second_scale;
                data.direction = *direction;
                data.normal = collision->plane.n;
                data.point = collision->point;
                data.material = collision->material_type;
                simulation_event_send_excluding_player(NONE, _simulation_event_projectile_impact, 0, 0, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].send_timeout);
            }
        }
    }
}
