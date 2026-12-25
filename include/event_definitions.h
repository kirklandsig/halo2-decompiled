#ifndef EVENT_DEFINITIONS_H
#define EVENT_DEFINITIONS_H

/* The events that the simulation sends between the machines of a network game, one class for each kind: how
   it is named, measured, encoded, decoded and applied. The unit, vehicle, damage and breakable surface
   events are in simulation_unit_events.cpp and simulation_damage_events_apply.cpp, the projectile, weapon
   and game engine events in simulation_item_events.cpp. */

#include "base_definitions.h"

/* An event as c_unit_pickup_event_definition::v6 reads it. kind points to the event's data, which starts with
   the kind of pickup. */
struct s_event_section_data
{
	byte unknown00[0x18];
	word *kind;
};

struct s_bitstream;

/* The base of the event definitions. c_simulation_event_dispatcher calls the functions, through its own view
   of this class (c_simulation_event_definition):
   v0   the number of the event's type
   v1   its name
   v2   the size of its decoded data in bytes, 0 if it has none
   v3   how many entities it refers to, at most 2
   v4   true if the event can still be sent while deletion of a referenced entity is pending
   v5   whether a recipient (b) gets the event (a) at all
   v6   the estimated number of bits for the event data
   v7   how relevant it is to a recipient; c holds the bits of a real, the greatest distance that counts
   v8   writes a line of text about it to buffer
   v9   encodes its data into the stream
   v10  decodes its data; false if the data is not valid
   v11  applies it on the machine that receives it, with its entities and its data */
class c_event_definition
{
public:
	virtual long v0() { return 0; }
	virtual const char *v1() { return 0; }
	virtual long v2() { return 0; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(long a, long b) { return true; }
	virtual void v6(void *a, long b, long *size);
	virtual real v7(long a, long b, long c);
	virtual void v8(long a, long b, long c, long size, char *buffer) {}
	virtual void v9(long a, void const *data, s_bitstream *stream) {}
	virtual bool v10(long a, void *data, s_bitstream *stream) { return true; }
	virtual bool v11(long a, long const *entities, long c, void const *data) { return false; }
};

class c_unit_melee_initiate_event_definition : public c_event_definition
{
public:
	virtual long v0() { return 0xf; }
	virtual long v2() { return 2; }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_unit_pickup_event_definition : public c_event_definition
{
public:
	virtual long v0() { return 9; }
	virtual long v2() { return 0xc; }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *data);
};

class c_unit_grenade_release_event_definition : public c_event_definition
{
public:
	virtual long v3() { return 1; }
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_vehicle_trick_event_definition : public c_event_definition
{
public:
	virtual long v0() { return 0x14; }
	virtual long v2() { return 4; }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_vehicle_flip_event_definition : public c_event_definition
{
public:
	virtual long v3() { return 2; }
	virtual long v0();
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_unit_grenade_initiate_event_definition : public c_event_definition
{
public:
	virtual long v2() { return 2; }
	virtual long v3() { return 1; }
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

/* What the board, exit and enter vehicle events have in common: the encoding and decoding of their data. */
class c_unit_vehicle_event_definition : public c_event_definition
{
public:
	virtual void v6(void *a, long b, long *size) { *size = 5; }
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

class c_unit_board_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return 8; }
	virtual long v2() { return 4; }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_unit_exit_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return 0xb; }
	virtual long v2() { return 4; }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_unit_melee_damage_event_definition : public c_event_definition
{
public:
	virtual long v2() { return 0x1c; }
	virtual long v3() { return 2; }
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *data);
};

class c_unit_enter_vehicle_event_definition : public c_unit_vehicle_event_definition
{
public:
	virtual long v0() { return 0x18; }
	virtual long v2() { return 4; }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

class c_breakable_surface_damage_event_definition : public c_event_definition
{
public:
	virtual long v0() { return 2; }
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *a, long b, long *size);
	virtual real v7(long a, long b, long c);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *data);
};

class c_damage_section_response_event_definition : public c_event_definition
{
public:
	virtual bool v4() { return true; }
	virtual long v0() { return 1; }
	virtual long v2() { return 0xc; }
	virtual long v3() { return 1; }
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *data);
};

class c_damage_aftermath_event_definition : public c_event_definition
{
public:
	virtual long v2() { return 0x38; }
	virtual long v3() { return 2; }
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *data);
};

/* What the two impact effect events have in common: how relevant they are to a recipient. */
class c_projectile_impact_event : public c_event_definition
{
public:
	virtual real v7(long a, long b, long c);
};

class c_projectile_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long v0() { return 5; }
	virtual long v2() { return 0x34; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_projectile_effect_event : public c_event_definition
{
public:
	virtual long v0() { return 4; }
	virtual real v7(long a, long b, long c);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_projectile_object_impact_effect_event : public c_projectile_impact_event
{
public:
	virtual long v0() { return 6; }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long data_size, void const *payload, s_bitstream *stream);
	virtual bool v10(long data_size, void *payload, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_projectile_attached_event : public c_event_definition
{
public:
	virtual long v0() { return 3; }
	virtual long v2() { return 0x18; }
	virtual long v3() { return 2; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

/* What the drop and put away events have in common: the size, the encoding and decoding of their data. */
class c_weapon_object_event : public c_event_definition
{
public:
	virtual void v6(void *a, long b, long *size);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

class c_weapon_put_away_event : public c_weapon_object_event
{
public:
	virtual long v0() { return 0x11; }
	virtual long v2() { return 8; }
	virtual long v3() { return 1; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_weapon_fire_event : public c_event_definition
{
public:
	virtual long v0() { return 0xc; }
	virtual long v3() { return 2; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual const char *v1();
	virtual long v2();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_weapon_pickup_event : public c_event_definition
{
public:
	virtual long v0() { return 0x10; }
	virtual long v2() { return 8; }
	virtual long v3() { return 2; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

class c_weapon_effect_event : public c_event_definition
{
public:
	virtual long v0() { return 0xa; }
	virtual long v2() { return 0x10; }
	virtual long v3() { return 1; }
	virtual bool v11(long entity_count, long const *entities, long data_size, void const *payload);
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

class c_weapon_drop_event : public c_weapon_object_event
{
public:
	virtual long v2() { return 8; }
	virtual long v3() { return 1; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual long v0();
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_weapon_reload_event : public c_event_definition
{
public:
	virtual long v0() { return 0xd; }
	virtual long v3() { return 1; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual const char *v1();
	virtual void v8(long a, long b, long c, long size, char *buffer);
};

class c_game_engine_request_boot_player_event : public c_event_definition
{
public:
	virtual long v2() { return 8; }
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual long v0();
	virtual const char *v1();
	virtual void v6(void *a, long b, long *size);
	virtual real v7(long a, long b, long c);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
};

/* The game engine event has the same functions as c_event_definition but does not derive from it. Its v5 lets
   it through only to a recipient whose mask has all the players that the event names. */
class c_game_engine_event
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2() { return 0x24; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(struct s_event_holder *a, struct s_event_mask *b);
	virtual void v6(void *a, long b, long *size);
	virtual real v7(long a, long b, long c);
	virtual void v8(long a, long b, long c, long size, char *buffer);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
	virtual bool v11(long a, long const *entities, long c, void const *data);
};

#endif
