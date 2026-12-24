// @flags /O2 /arch:SSE /Gr
/* Sends what happens in a distributed network game to its other machines as events. The host sends what it
   decided to all or to one player, and a client asks the host to do what one of its players wants. Shots
   and hits are in simulation_event_shots.cpp. */

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "game_engine_events.h"
#include <string.h>

void __stdcall simulation_event_send_excluding_player(long a, long type, long b, long c, long size, void const *data, long d);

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

// Sends an event of the game engine from the host to the clients. Of each player index only the slot is
// sent, without the salt.
// @retail 0xa7c50
void simulation_event_send_game_engine(s_event *event)
{
	long mode = g_current_game_options->mode;

	if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
	{
		s_event copy = *event;

		if (copy.a != NONE)
			copy.a &= 0xffff;
		if (copy.cause_player_index != NONE)
			copy.cause_player_index &= 0xffff;
		if (copy.effect_player_index != NONE)
			copy.effect_player_index &= 0xffff;
		simulation_event_send_excluding_player(NONE, _simulation_event_game_engine, 0, 0, sizeof(copy), &copy, g_network_configuration.simulation_event_settings[_simulation_event_game_engine].send_timeout);
	}
}

void simulation_entity_mark_changed(long index, dword mask);
long breakable_surface_get_group_entity(long a, long b);

// Marks parts of the game engine globals as changed, so that the host sends them.
// @retail 0xa7810
void __stdcall game_engine_globals_mark_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
}

// Marks parts of the game engine state of a player as changed, so that the host sends them.
// @retail 0xa7840
void __stdcall game_engine_player_mark_changed(short index, dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->slots[index] != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->slots[index], mask);
}

// Marks the group of a breakable surface as changed, so that the host sends which surfaces are left. a is
// the number of the surface, b its instance, or NONE for the structure itself.
// @retail 0xa8ee0
void breakable_surface_mark_changed(long a, long b)
{
	long mode = g_current_game_options->mode;
	if (mode >= 4 && mode <= 5 && mode != 4)
	{
		long identifier = breakable_surface_get_group_entity(a, b);
		if (identifier != NONE)
			simulation_entity_mark_changed(identifier, 1);
	}
}

bool simulation_unit_is_local_on_client(long index, long which);
bool simulation_unit_get_controlling_player(long index, long which, long *player_out);
void __stdcall simulation_event_send_to_player(long player_index, long type, long count, long object_indices,
    long size, void const *data, long timeout);

// Asks the host to let the unit of a local player (first) turn a vehicle (second) over.
// @retail 0xa90e0
void simulation_event_request_vehicle_flip(long first, long second)
{
    long objects[2];
    if (simulation_unit_is_local_on_client(first, 0))
    {
        objects[0] = second;
        objects[1] = first;
        simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_flip, 2, (long)objects, 0, 0, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_flip].send_timeout);
    }
}

// Asks the host to let the unit of a local player (first) use a device (second).
// @retail 0xa9180
void simulation_event_request_device_touch(long first, long second)
{
    long objects[2];
    if (simulation_unit_is_local_on_client(first, 0))
    {
        objects[0] = second;
        objects[1] = first;
        simulation_event_send_excluding_player(NONE, _simulation_event_device_touch, 2, (long)objects, 0, 0, g_network_configuration.simulation_event_settings[_simulation_event_device_touch].send_timeout);
    }
}

struct s_player_pair_event_data
{
    long first;
    long second;
    s_player_pair_event_data() { memset(&second, 0, sizeof(second)); }
};

// Asks the host to remove a player (first) from the game because another player (second), whom the first
// has betrayed, wants it.
// @retail 0xa9400
void simulation_event_request_player_boot(long first, long second)
{
    s_player_pair_event_data data;
    data.first = first & 0xffff;
    data.second = second & 0xffff;
    simulation_event_send_excluding_player(NONE, _simulation_event_player_boot, 0, 0, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_player_boot].send_timeout);
}

// Asks the host to let the unit of a local player (first) enter a seat of a vehicle (second).
// @retail 0xa9340
void simulation_event_request_vehicle_entry(long first, long second, short seat)
{
    long objects[2];
    if (simulation_unit_is_local_on_client(first, 0))
    {
        long data;
        objects[0] = first;
        objects[1] = second;
        data = seat;
        simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_entry, 2, (long)objects, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_entry].send_timeout);
    }
}

struct s_event_object_header
{
    byte object_metadata[8];
    byte *object;
};
#define EVENT_OBJECT(index) (((s_event_object_header *)g_object_headers->data)[(index) & 0xffff].object)

// Sends that a vehicle does a trick (1 a roll to the left, 2 a roll to the right, 3 a loop), from the host
// to all but the driver, or from the client of the driver.
// @retail 0xa9120
void __stdcall simulation_event_send_vehicle_trick(long index, long trick)
{
    long player = NONE;
    bool send = true;
    if (g_current_game_options->mode != 4)
        simulation_unit_get_controlling_player(index, 0, &player);
    else
    {
        send = simulation_unit_is_local_on_client(index, 0);
        player = NONE;
    }
    if (send)
    {
        long data = trick;
        simulation_event_send_excluding_player(player, _simulation_event_vehicle_trick, 1, (long)&index, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_trick].send_timeout);
    }
}

// Asks the host to let the unit of a local player leave its seat.
// @retail 0xa9390
void simulation_event_request_vehicle_exit(long index)
{
    byte *object = EVENT_OBJECT(index);
    long objects[2];
    long seat;
    if (simulation_unit_is_local_on_client(index, 0))
    {
        long parent = *(long *)(object + 0x14);
        seat = *(short *)(object + 0x1fc);
        objects[0] = index;
        objects[1] = parent;
        simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_exit, 2, (long)objects, sizeof(seat), &seat, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].send_timeout);
    }
}

/* The data of a pickup event. type is 0 for a weapon, 1 for ammunition, 2 for a grenade, 3 for equipment
   that acts at once and 4 for a teleporter whose exit is blocked. count is the number of rounds. */
struct s_player_event_data
{
    short type;
    short unknown02;
    long definition;
    short count;
    short unknown0a;
    s_player_event_data() { memset(&definition, 0, 8); }
};

// Tells the player of a unit that the exit of the teleporter is blocked.
// @retail 0xa8aa0
void simulation_event_send_teleporter_blocked(long index)
{
    if (index != NONE)
    {
        long player = *(long *)(EVENT_OBJECT(index) + 0x13c);
        if (player != NONE)
        {
            long object = index;
            s_player_event_data data;
            data.definition = NONE;
            data.type = 4;
            simulation_event_send_to_player(player, _simulation_event_pickup, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
        }
    }
}

// Tells the player of a unit that the unit has picked up a weapon.
// @retail 0xa8a30
void simulation_event_send_pickup_weapon(long index, long definition)
{
    if (index != NONE && definition != NONE)
    {
        long player = *(long *)(EVENT_OBJECT(index) + 0x13c);
        if (player != NONE)
        {
            long object = index;
            s_player_event_data data;
            data.type = 0;
            data.definition = definition;
            simulation_event_send_to_player(player, _simulation_event_pickup, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
        }
    }
}

// Tells the player of a unit that the unit has picked up a grenade.
// @retail 0xa8950
void simulation_event_send_pickup_grenade(long index, long definition)
{
    if (index != NONE && definition != NONE)
    {
        long player = *(long *)(EVENT_OBJECT(index) + 0x13c);
        if (player != NONE)
        {
            long object = index;
            s_player_event_data data;
            data.type = 2;
            data.definition = definition;
            simulation_event_send_to_player(player, _simulation_event_pickup, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
        }
    }
}

// Tells the player of a unit that the unit has picked up equipment that acts at once.
// @retail 0xa89c0
void simulation_event_send_pickup_powerup(long index, long definition)
{
    if (index != NONE && definition != NONE)
    {
        long player = *(long *)(EVENT_OBJECT(index) + 0x13c);
        if (player != NONE)
        {
            long object = index;
            s_player_event_data data;
            data.type = 3;
            data.definition = definition;
            simulation_event_send_to_player(player, _simulation_event_pickup, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
        }
    }
}

long simulation_object_get_owned_entity(long index);
short weapon_get_special_kind(long index);

// Requests a weapon pickup using the modes of unit_pickup_request. Modes 3 and 5 take the weapon in
// the first or second hand. Modes 4 and 6 swap it into that hand. The host checks the weapon set
// revision and both inventory slots against the ones sent here.
// @retail 0xa8f10
void simulation_event_request_weapon_pickup(long index, long target, short value)
{
    struct s_pair_message
    {
        long data[2];
        long objects[2];
        s_pair_message(long source, long target, short value)
        {
            objects[1] = target;
            objects[0] = source;
            data[0] = *(long *)(EVENT_OBJECT(source) + 0x210);
            data[1] = value;
        }
    };
    if (simulation_unit_is_local_on_client(index, 1))
    {
        s_pair_message message(index, target, value);
        simulation_event_send_excluding_player(NONE, _simulation_event_weapon_pickup, 2, (long)message.objects, sizeof(message.data), message.data, g_network_configuration.simulation_event_settings[_simulation_event_weapon_pickup].send_timeout);
    }
}

/* The data of an event about a damage region. active is 1 if the permutation only plays the effect of its
   delay, and 0 if it is destroyed. */
struct s_region_event_data
{
    long region;
    long permutation;
    long active;
    s_region_event_data() { memset(&permutation, 0, 8); }
};

// Sends from the host that a permutation of a damage region is destroyed, or starts the delay before it.
// @retail 0xa8360
void simulation_event_send_section_damage(long index, long region, long permutation, long active)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode) && simulation_object_get_owned_entity(index) != NONE)
    {
        long object = index;
        s_region_event_data data;
        data.region = region;
        data.permutation = permutation;
        data.active = active;
        simulation_event_send_excluding_player(NONE, _simulation_event_section_damage, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_section_damage].send_timeout);
    }
}

// Sends from the host that a unit leaves its seat in a vehicle.
// @retail 0xa8b10
void simulation_event_send_vehicle_exit(long index)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        byte *object = EVENT_OBJECT(index);
        long parent = *(long *)(object + 0x14);
        if (parent != NONE && *(short *)(object + 0x1fc) != NONE)
        {
            long objects[2];
            long seat;
            objects[0] = index;
            objects[1] = parent;
            seat = *(short *)(object + 0x1fc);
            simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_exit, 2, (long)objects, sizeof(seat), &seat, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].send_timeout);
        }
    }
}

// Sends from the host that a unit boards a vehicle.
// @retail 0xa8b90
void __stdcall simulation_event_send_vehicle_board(long index)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        byte *object = EVENT_OBJECT(index);
        long parent = *(long *)(object + 0x14);
        if (parent != NONE && *(short *)(object + 0x1fc) != NONE)
        {
            long objects[2];
            long seat;
            objects[0] = index;
            objects[1] = parent;
            seat = *(short *)(object + 0x1fc);
            simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_board, 2, (long)objects, sizeof(seat), &seat, g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].send_timeout);
        }
    }
}

struct s_direction_event_data
{
    short value;
    short unknown02;
    point3f origin;
    vector3f direction;
};

// Tells the host the type, origin and direction of the grenade a local player lets go of.
// @retail 0xa91c0
void simulation_event_request_grenade_release(long index, short value, point3f const *origin, vector3f const *direction)
{
    s_direction_event_data data;
    long current = index;
    if (simulation_unit_is_local_on_client(current, 1))
    {
        byte *object = EVENT_OBJECT(current);
        if (*(signed char *)(object + 0x23c) >= 0 && *(signed char *)(object + 0x23c) < 2)
        {
            data.value = value;
            data.origin = *origin;
            data.direction = *direction;
            simulation_event_send_excluding_player(NONE, _simulation_event_grenade_release, 1, (long)&index, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_grenade_release].send_timeout);
        }
    }
}

/* The data for putting away or dropping a weapon. slot is the hand, 0 or 1. The inventory slot (selected)
   and the tag of the weapon let the host see whether the hand still holds the same weapon. */
struct s_slot_event_data
{
    short slot;
    short selected;
    long definition;
};

// Asks the host to let the unit of a local player put away the weapon in one hand.
// @retail 0xa8f80
void simulation_event_request_weapon_put_away(long index, short slot)
{
    s_slot_event_data data;
    long current = index;
    if (simulation_unit_is_local_on_client(current, 1))
    {
        byte *unit = EVENT_OBJECT(current);
        short selected = *(signed char *)(EVENT_OBJECT(current) + slot + 0x212);
        if (selected != NONE)
        {
            long item = ((long *)(unit + 0x218))[selected];
            if (item != NONE)
            {
                data.selected = *(signed char *)(unit + slot + 0x212);
                data.definition = *(long *)EVENT_OBJECT(item);
                data.slot = slot;
                simulation_event_send_excluding_player(NONE, _simulation_event_weapon_put_away, 1, (long)&index, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_weapon_put_away].send_timeout);
            }
        }
    }
}

// Asks the host to let the unit of a local player drop the weapon in one hand.
// @retail 0xa9030
void simulation_event_request_weapon_drop(long index, short slot)
{
    s_slot_event_data data;
    long current = index;
    if (simulation_unit_is_local_on_client(current, 1))
    {
        byte *unit = EVENT_OBJECT(current);
        short selected = *(signed char *)(EVENT_OBJECT(current) + slot + 0x212);
        if (selected != NONE)
        {
            long item = ((long *)(unit + 0x218))[selected];
            if (item != NONE)
            {
                data.selected = *(signed char *)(unit + slot + 0x212);
                data.definition = *(long *)EVENT_OBJECT(item);
                data.slot = slot;
                simulation_event_send_excluding_player(NONE, _simulation_event_weapon_drop, 1, (long)&index, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_weapon_drop].send_timeout);
            }
        }
    }
}

struct s_position_event_data
{
    long value;
    point3f position;
    s_position_event_data() { memset(&position, 0, sizeof(position)); }
};

// Sends the position of the Assault bomb effect from the host. A value of 0 means detonation and
// 1 means return. Only weapons of special kind 1 qualify.
// @retail 0xa8040
void simulation_event_send_weapon_effect(long index, long value, point3f const *position)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode) &&
        *(long *)(EVENT_OBJECT(index) + 0xd4) != NONE && weapon_get_special_kind(index) == 1)
    {
        long object = index;
        s_position_event_data data;
        data.position = *position;
        data.value = value;
        simulation_event_send_excluding_player(NONE, _simulation_event_weapon_effect, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].send_timeout);
    }
}

// Tells the player of a unit how many rounds the unit has picked up. The message names the item that the
// rounds came from (first_definition) if that is a weapon, else the weapon that they are for
// (second_definition).
// @retail 0xa88a0
void simulation_event_send_pickup_ammunition(long index, long first_definition, long second_definition, long count)
{
    if (index != NONE && first_definition != NONE && second_definition != NONE)
    {
        long player = *(long *)(EVENT_OBJECT(index) + 0x13c);
        if (player != NONE)
        {
            long object = index;
            s_player_event_data data;
            long type_mask = 1 << *(byte *)g_tag_instances[first_definition & 0xffff].bytes;
            data.definition = (type_mask & 4) ? first_definition : second_definition;
            data.count = count;
            data.type = 1;
            simulation_event_send_to_player(player, _simulation_event_pickup, 1, (long)&object, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
        }
    }
}

/* The host excludes the controlling player's machine. If the unit has no controlling player of its
   own, the gunner's player is used instead. NONE means no machine is excluded. */
PRIVATE __forceinline long event_player(long index)
{
    long player = NONE;
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5)
    {
        byte *object = EVENT_OBJECT(index);
        if ((1 << object[0xaa]) & 3)
        {
            player = *(long *)(object + 0x13c);
            if (player == NONE && *(long *)(object + 0x24c) != NONE)
                player = *(long *)(EVENT_OBJECT(*(long *)(object + 0x24c)) + 0x13c);
        }
    }
    return player;
}

// Sends that a unit reloads its weapon: from the host to the others, or from the client of its player.
// @retail 0xa8dd0
void simulation_event_send_weapon_reload(long index)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5)
    {
        long player;
        bool send = true;
        if (mode != 4)
            player = event_player(index);
        else
        {
            send = simulation_unit_is_local_on_client(index, 1);
            player = NONE;
        }
        if (send)
        {
            simulation_event_send_excluding_player(player, _simulation_event_weapon_reload, 1, (long)&index, 0, 0, g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].send_timeout);
        }
    }
}

struct s_short_event_data
{
    short value;
};

// Sends that a unit starts a melee attack on a target, from the host or from the client of its player.
// value is the kind of strike, 1 or 2.
// @retail 0xa8cf0
void __stdcall simulation_event_send_melee_start(long index, long target, long value)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5)
    {
        long player;
        bool send = true;
        if (mode != 4)
            player = event_player(index);
        else
        {
            send = simulation_unit_is_local_on_client(index, 1);
            player = NONE;
        }
        if (send)
        {
            long objects[2];
            s_short_event_data data;
            objects[1] = target;
            data.value = (short)value;
            objects[0] = index;
            simulation_event_send_excluding_player(player, _simulation_event_melee_start, 2, (long)objects, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_melee_start].send_timeout);
        }
    }
}

// Sends that a unit starts to throw a grenade of its current type, from the host or from the client of its
// player.
// @retail 0xa8c10
void __stdcall simulation_event_send_grenade_start(long index)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5)
    {
        byte *object = EVENT_OBJECT(index);
        signed char selected = *(signed char *)(object + 0x23c);
        if (selected >= 0 && selected < 2)
        {
            long player;
            bool send = true;
            if (mode != 4)
                player = event_player(index);
            else
            {
                send = simulation_unit_is_local_on_client(index, 1);
                player = NONE;
            }
            if (send)
            {
                s_short_event_data data;
                data.value = *(signed char *)(object + 0x23c);
                simulation_event_send_excluding_player(player, _simulation_event_grenade_start, 1, (long)&index, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].send_timeout);
            }
        }
    }
}

struct s_object_event_data
{
    long definition;
    point3f position;
    vector3f forward;
    dword flags;
    vector3f vector;
    short material;
    short unknown2e;
};
point3f *object_get_world_position(long object_index, point3f *position);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);

// The host sends the projectile's position and direction for detonation effects. Flag 1 selects an
// unattached detonation and 2 an attached one. Flag 4 adds the material effect with the material and
// surface normal (vector). Flag 8 requests the detonation sound.
// @retail 0xa84e0
void __stdcall simulation_event_send_projectile_effect(long index, short *material, vector3f const *vector, dword flags)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        byte *object = EVENT_OBJECT(index);
        if (*(long *)(object + 0xd4) != NONE)
        {
            s_object_event_data data;
            memset(&data, 0, sizeof(data));
            data.definition = *(long *)object;
            object_get_world_position(index, &data.position);
            vector3f up;
            object_get_facing_in_world(index, &data.forward, &up);
            data.flags = flags;
            if (flags & 4)
            {
                data.material = *material;
                data.vector = *vector;
            }
            simulation_event_send_excluding_player(NONE, _simulation_event_projectile_effect, 0, 0, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].send_timeout);
        }
    }
}

struct s_attachment_event_data
{
    bool attached;
    byte unknown01;
    short node;
    point3f point;
    long reference;
    short region;
    short material;
    s_attachment_event_data()
    {
        memset(&node, 0, 22);
    }
};

// Sends from the host that a projectile sticks to an object (parent) or, for NONE, to the world, and at
// which point. reference is the address of an s_location of 8 bytes, or null; then only the loaded
// structure is sent.
// @retail 0xa83e0
void simulation_event_send_projectile_attached(long index, long parent, point3f const *point, short node, vector3f const *reference)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        if (*(long *)(EVENT_OBJECT(index) + 0xd4) != NONE)
        {
            long objects[2];
            s_attachment_event_data data;
            objects[0] = index;
            objects[1] = parent;
            data.node = (short)node;
            data.point = *point;
            data.attached = parent != NONE;
            if (reference)
                memcpy(&data.reference, reference, 8);
            else
            {
                data.reference = NONE;
                data.region = NONE;
                data.material = g_scenario_loaded_structure;
            }
            simulation_event_send_excluding_player(NONE, _simulation_event_projectile_attached, 2, (long)objects, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].send_timeout);
        }
    }
}

/* The data of a breakable surface damage event: first is the instance or NONE, second the number of the
   breakable surface, and third the collision surface that was hit. */
struct s_effect_event_data
{
    long first;
    long second;
    long third;
    long leaf_index;
    long cluster_and_bsp;
    bool no_direction;
    byte unknown15[3];
    vector3f direction;
    point3f position;
    long damage_definition_index;
};

// The host sends the damage origin and effect from the s_damage_event at input for a broken surface.
// The direction is omitted only if its bytes match the zero vector or g_real_math_up3d.
// @retail 0xa87a0
void simulation_event_send_surface_damage(long first, long second, long third, byte const *input)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        s_effect_event_data data;
        memset((byte *)&data + 4, 0, sizeof(data) - 4);
        vector3f zero;
        memset(&zero, 0, sizeof(zero));
        data.first = first;
        data.second = second;
        data.third = third;
        data.damage_definition_index = *(long *)input;
        vector3f const *direction = (vector3f const *)(input + 0x3c);
        if (memcmp(direction, g_real_math_up3d, sizeof(*direction)) && memcmp(direction, &zero, sizeof(*direction)))
            data.direction = *direction;
        else
            data.no_direction = true;
        data.position = *(point3f const *)(input + 0x30);
        data.leaf_index = *(long *)(input + 0x1c);
        data.cluster_and_bsp = *(long *)(input + 0x20);
        simulation_event_send_excluding_player(NONE, _simulation_event_surface_damage, 0, 0, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].send_timeout);
    }
}

struct s_collision_test_result;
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
struct s_collision_target_event_data : s_collision_event_data
{
    bool flag;
    byte unknown35[3];
    long node;
    s_collision_target_event_data() { memset(&flag, 0, 8); }
};

struct s_damage_report;
struct s_object;
s_object *object_try_get(long index, dword mask);
real vector3f_normalize_get_length(vector3f *vector);
struct s_damage_event_data
{
    long definition;
    long unknown04;
    short player;
    bool has_direction;
    byte unknown0b;
    vector3f direction;
    real scale;
    real feedback_scale;
    dword flags;
    real shield_damage;
    real body_damage;
    short reaction_animation_index;
    short hit_node_index;
    long reaction_type;
    byte damage_kind;
    byte unknown35[3];
};

/* Limits a value to a range. */
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* The flags of a unit at +0x10a. suppressed is set when its body is depleted. */
struct s_unit_state_bit_view
{
    byte unknown000[0x10a];
    word unknown0 : 2;
    word suppressed : 1;
    word unknown3 : 13;
};

// The host reports hits on units and type 11 objects with an owned entity when push strength exceeds
// 0.0001. Units also qualify for positive body or shield damage while the body is not depleted, or
// when the attacker and controller are distinct players. Damage amounts and scales are clamped.
// @retail 0xa80f0
void simulation_event_send_damage_aftermath(long index, s_damage_report const *report)
{
    long mode = g_current_game_options->mode;
    if (mode >= 4 && mode <= 5 && event_mode_sends(mode))
    {
        s_event_object_header *header = &((s_event_object_header *)g_object_headers->data)[index & 0xffff];
        byte *object = header->object;
        byte const *input = (byte const *)report;
        long definition_index = *(long const *)(input + 8);
        byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
        byte *damage_effect_tag = g_tag_instances[definition_index & 0xffff].bytes;
        long type = header->object_metadata[3];
        long mask = 1 << type;
        long player = NONE;
        if (mask & 3)
            player = *(long *)(object + 0x13c);
        if ((mask & 3) || ((1u << type) & 0x800))
        {
            real strength = *(real *)(damage_effect_tag + 0x40) * *(real *)(definition + 0x14);
            bool send = strength > 0.0001f;
            if (!send && (mask & 3) && !TEST_FIELD_BIT(((s_unit_state_bit_view *)object)->suppressed))
                send = *(real const *)(input + 0x44) > 0.0f || *(real const *)(input + 0x48) > 0.0f;
            if (!send)
                send = player != NONE && *(long const *)(input + 0xc) != NONE && *(long const *)(input + 0xc) != player;
            if (send && simulation_object_get_owned_entity(index) != NONE)
            {
                long objects[2];
                objects[0] = index;
                long other = *(long const *)(input + 0x10);
                objects[1] = other != NONE && object_try_get(other, (dword)NONE) ? other : NONE;
                s_damage_event_data data;
                memset(&data, 0, sizeof(data));
                data.definition = definition_index;
                data.player = *(short const *)(input + 0xc);
                data.direction = *(vector3f const *)(input + 0x18);
                if (vector3f_normalize_get_length(&data.direction) > 0.0001f)
                    data.has_direction = true;
                data.scale = PIN(*(real const *)(input + 0x34), 0.0f, 2.0f);
                data.feedback_scale = PIN(*(real const *)(input + 0x38), 0.0f, 2.0f);
                data.flags = *(dword const *)(input + 4);
                data.reaction_type = *(long const *)(input + 0x50);
                data.body_damage = PIN(*(real const *)(input + 0x44), 0.0f, 9.0f);
                data.shield_damage = PIN(*(real const *)(input + 0x48), 0.0f, 3.0f);
                data.reaction_animation_index = *(short const *)(input + 0x3c);
                data.hit_node_index = *(short const *)(input + 0x40);
                data.damage_kind = input[0];
                simulation_event_send_excluding_player(NONE, _simulation_event_damage_aftermath, 2, (long)objects, sizeof(data), &data, g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].send_timeout);
            }
        }
    }
}

struct s_object_relevance_source;
struct s_object_relevance_result
{
    real first;
    real second;
    long object_index;
    long identifier;
};
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_object_relevance_result *result);
void unit_get_aim_direction(long index, vector3f *vector);
long weapon_get_inventory_slot(long index);
long vehicle_get_outermost(long index);
long simulation_object_get_received_entity(long index);
bool game_is_distributed_client();

struct s_action_event_data
{
    long slot;
    long definition;
    long group;
    bool field_c_9;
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
