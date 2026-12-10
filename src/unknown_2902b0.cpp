// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_2902B0.CPP: placing one creature group at a slot of the table at
   g_5044c4: its placement is read from an object marker (0x2907d0), the actor
   is spawned through 0x1e0850 (inlined here), activated, and the slot filled. */
#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "unknown_11cc90.h"
#include "squads.h"
#include "slot_handler.h"

struct s_actor_position_state;
struct s_203780;

/* the placement 0x2907d0 fills (s_actor_position_state, 0x64 bytes), read here without its constructor */
struct s_2902b0_placement
{
	long flags;
	point3f position;
	short field10;
	byte unknown12[2];
	real field14;
	real field18;
	long field1c;
	short field20;
	short field22;
	short field24;
	byte unknown26[2];
	short field28;
	short field2a;
	short field2c;
	short field2e;
	long field30;
	long field34;
	real field38;
	short field3c;
	short field3e;
	byte field40;
	byte unknown41[0x60 - 0x41];
	short field60;
	byte unknown62[2];
};

/* a slot of the table at g_5044c4 (0x50 bytes) */
struct s_2902b0_slot
{
	long object_index;
	short marker_index;
	byte unknown06[2];
	transform4x3f transform;
	long definition_index;
	real field_40;
	real field_44;
	long record_index;
	short count;
	short ticks;
};

/* a record of g_5044c8 (0x34 bytes) */
struct s_2902b0_record
{
	byte unknown00[0x18];
	long field_18;
	byte unknown1c[0x31 - 0x1c];
	bool field_31;
	byte unknown32[2];
};

/* the actor fields read here */
struct s_2902b0_actor
{
	byte unknown000[0x1c];
	long record_index;
};

struct s_swarm_spawn_slot;
extern s_swarm_spawn_slot *g_5044c4;
extern s_record_pool *g_5044c8;

bool function_2907d0(long arg_0, short arg_1, transform4x3f const *arg_2, s_actor_position_state *arg_3);
long __stdcall function_1e0850(long character_index, long squad_index, s_203780 const *placement, bool substitute);
bool function_1e11b0(long actor_index, bool active);
void function_2909b0(short arg_0, long arg_1);

static __forceinline s_2902b0_actor *slot_actor_get(long actor_index)
{
	return (s_2902b0_actor *)actor_datum_get(actor_index);
}

/* a real drawn between lower and upper from a seed */
static __forceinline real random_real_range(dword *seed, real lower, real upper)
{
	real random = function_x82e52f(seed, NULL, 0);
	return lower + (upper - lower) * random;
}

// MATCH (was 228): call function_1e0850 (inlined by LTCG) with per-case request locals and retail callee parameter orders.
// @retail 0x2902b0
void __stdcall function_2902b0(long arg_0, long arg_1, long arg_2, long arg_3,
	real arg_4, real arg_5, transform4x3f const *arg_6, short arg_7)
{
	s_2902b0_placement placement;
	s_2902b0_slot *slot = &((s_2902b0_slot *)g_5044c4)[arg_7];
	bool placed = function_2907d0(arg_2, (short)arg_3, arg_6, (s_actor_position_state *)&placement);
	if ((short)arg_1 <= 1)
	{
		placement.field1c = 2;
		placement.field2e = 3;
	}
	if (!placed)
		return;

	long actor_index = function_1e0850(arg_0, NONE, (s_203780 const *)&placement, false);
	if (actor_index != NONE)
	{
		s_2902b0_actor *actor = slot_actor_get(actor_index);
		function_1e11b0(actor_index, true);
		long record = actor->record_index;
		if (record != NONE)
		{
			s_2902b0_record *group = &((s_2902b0_record *)g_5044c8->data)[record & 0xffff];
			group->field_31 = true;
			slot->transform = *arg_6;
			slot->marker_index = (short)arg_3;
			slot->object_index = arg_2;
			slot->record_index = record;
			slot->definition_index = arg_0;
			slot->field_40 = arg_4;
			slot->count = (short)arg_1;
			slot->field_44 = arg_5;
			real delay = random_real_range(&g_4e7408->unknown0, 0.1f, 0.5f) * g_510c54->field_2_3;
			slot->ticks = (short)real_to_long(delay);
			function_2909b0(arg_7, group->field_18);
		}
	}
}
