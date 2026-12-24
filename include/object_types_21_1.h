#ifndef OBJECT_TYPES_21_1_H
#define OBJECT_TYPES_21_1_H

/* OBJECT_TYPES_21_1.H: the unit object type, the simulation entity
   definitions "game-engine-player" and "breakable-surface-group", and the
   simulation event definitions whose vtables sit at 0x4514e8, 0x4517a8,
   0x4519f8 and 0x451ae0.

   The entity definitions have 27 slots (a45d0, 2bcc80 and a5750 at slots
   6..8); the event definitions have 12 (9bed0, a5750 and a size method at
   slots 4..6; event_definitions.h). The two kinds are separate hierarchies
   from the object types of simulation_objects.h. Slots that no decompiled function owns keep
   empty placeholder bodies. */

#include "base_definitions.h"
#include "simulation_objects.h"
#include "event_definitions.h"

/* an entity as the entity definitions see it: the identifier, and the slot
   the entity holds in the shared tables */
struct s_entity_slot
{
	long id;
	byte definition_index[4];
	long slot;
};

/* something with a real at +0x14 */
struct s_float_holder
{
	byte unknown00[0x14];
	real value;
};

/* the entity of the unit object type: the object index, and at +0x1c the
   unit data whose identifier at +0x94 carries a 10-bit index and a salt */
struct s_unit_entity_data
{
	byte unknown00[0x94];
	long identifier;
};

struct s_unit_entity
{
	long entity_index;
	byte unknown04[4];
	long object_index;
	byte unknown0c[0x10];
	s_unit_entity_data *data;
};

struct s_long4
{
	long a;
	long b;
	long c;
	long d;
};

/* the state of a unit (0x24 bytes) */
struct s_unit_entity_state
{
	long scenario_index;
	long definition_index;
	byte map_item_index;
	byte unknown09[3];
	long emblem_settings;
	s_long4 colors_and_emblem;
	short team_index;
};

/* the unit object type (vtable 0x451ae0 + 14*4) */
class c_unit_type : public c_object_type_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5();
	virtual void v9(long a, long b, long *size);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long c);
	virtual void v12(long arg_0, s_entity_info *arg_1, long arg_2, s_bitstream *arg_3);
	virtual bool v13(long arg_0, s_entity_info *arg_1, s_bitstream *arg_2);
	virtual bool v14(long arg_0, long arg_1, long arg_2, long arg_3, long arg_4, long arg_5, long arg_6, long arg_7);
	virtual bool v15(long arg_0, long arg_1, long arg_2, long arg_3, s_bitstream *arg_4);
	virtual bool v16(long arg_0, long arg_1, long arg_2);
	virtual bool v19(long arg_0, long arg_1, long arg_2, s_entity_data *arg_3);
	virtual void v21(s_entity *entity);
	virtual void v26(long index, long b, s_entity_state *state);
	virtual long v27(long arg_0, long arg_1, long arg_2, long arg_3);
	virtual bool v28(long index);
	virtual long v29(long arg_0, s_entity_info *arg_1, long *arg_2, long arg_3, long arg_4);
	virtual void v31(long arg_0, long arg_1, long arg_2, long arg_3);
	virtual bool v32(long a);
};

/* the "game-engine-player" entity definition (vtable 0x4514e8) */
class c_game_engine_player_entity_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3();
	virtual long v4();
	virtual long v5() { return 0; }
	virtual bool v6(long a) { return true; }
	virtual bool v7(long a) { return false; }
	virtual bool v8(long a, long b) { return true; }
	virtual void v9(long a, long b, long *size);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long *size);
	virtual void v12(long a, void const *data, long c, s_bitstream *stream);
	virtual bool v13(long a, void *data, s_bitstream *stream);
	virtual bool v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8);
	virtual bool v15(long a, dword *flags, long c, void *data, s_bitstream *stream);
	virtual bool v16(s_float_holder *a, s_float_holder *b, long c);
	virtual bool v17(long a, long b, long c) { return true; }
	virtual void v18(s_entity_slot *entity, long b, short *slot);
	virtual bool v19(long a, short *b, long c, long d);
	virtual bool v20(s_entity_slot *entity, long b, long c, long d);
	virtual void v21(s_entity_slot *entity);
	virtual bool v22(s_entity_slot *entity, long b, short *slot, long d, long e, long f);
	virtual bool v23(s_entity_slot *entity, long b, long c, long d);
	virtual bool v24(s_entity_slot *entity);
	virtual bool v25(long a) { return true; }
	virtual void v26(long a, dword *flags, long size, char *buffer);
};

/* the "breakable-surface-group" entity definition (vtable 0x4517a8) */
class c_breakable_surface_group_entity_definition
{
public:
	virtual long v0();
	virtual const char *v1();
	virtual long v2();
	virtual long v3() { return 2; }
	virtual long v4() { return 1; }
	virtual long v5() { return 1; }
	virtual bool v6(long a) { return true; }
	virtual bool v7(long a) { return false; }
	virtual bool v8(long a, long b) { return true; }
	virtual void v9(long a, long b, long *size);
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual void v11(long a, long b, long *size);
	virtual void v12(long a, void const *data, long c, s_bitstream *stream);
	virtual bool v13(long a, void *data, s_bitstream *stream);
	virtual bool v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8);
	virtual bool v15(long a, dword *flags, long c, void *data, s_bitstream *stream);
	virtual bool v16(long a, long b, long c) { return true; }
	virtual bool v17(long a, long b, long c) { return true; }
	virtual void v18(s_entity_slot *entity, long b, short *slot);
	virtual bool v19(long a, long b, long c, long *d);
	virtual bool v20(s_entity_slot *entity, dword *flags, long c, dword *mask);
	virtual void v21(s_entity_slot *entity);
	virtual bool v22(s_entity_slot *entity, long b, short *slot, long d, long e, long f);
	virtual bool v23(s_entity_slot *entity, long b, long c, long d);
	virtual bool v24(s_entity_slot *entity);
	virtual bool v25(s_entity_slot *entity);
	virtual void v26(long a, dword *flags, long size, char *buffer);
};

#endif
