#ifndef EVENT_DEFINITIONS_H
#define EVENT_DEFINITIONS_H

/* EVENT_DEFINITIONS.H: the simulation event definitions, one 12-slot vtable
   each, deriving from c_event_definition: the unit, vehicle, damage and
   breakable-surface events (src/simulation_unit_events.cpp) and the projectile,
   weapon and game engine events (src/simulation_item_events.cpp). */

#include "base_definitions.h"

/* the size and shape of a "damage section response" event's data */
struct s_event_section_data
{
	byte unknown00[0x18];
	word *kind;
};

struct s_bitstream;

/* the event definition base: 12 slots (the type id, the name, a number, three
   shared slots, the size of the event's data, the relevance, its description,
   the encoding and decoding of the event's data, and the event's handling).
   The defaults are the bodies that retail's tables share (slots 4 to 7 and
   10); slots 0, 2 and 3 are small per-class constants. */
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

/* the unit, vehicle and damage events (src/simulation_unit_events.cpp); the encoding
   of the board, exit and enter vehicle events is one folded function */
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
	virtual bool v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3);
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

/* the board, exit and enter vehicle tables share slots 9 and 10 (and slot 6, except board's) */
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
	virtual bool v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3);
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
	virtual bool v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3);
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
	virtual bool v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3);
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
	virtual bool v11(long arg_0, long const *arg_1, long arg_2, void const *arg_3);
};

/* the impact effect and object impact effect tables share slot 7 */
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
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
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
	virtual bool v11(long a, long const *entities, long c, void const *data);
	virtual void v9(long a, void const *data, s_bitstream *stream);
	virtual bool v10(long a, void *data, s_bitstream *stream);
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

/* The drop and put-away tables share slots 6, 9 and 10. */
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
	virtual bool v11(long a, long const *entities, long c, void const *data);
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
	virtual bool v11(long a, long const *entities, long c, void const *data);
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

/* the game engine event: its own slot 5 and 6 differ from the base event */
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
