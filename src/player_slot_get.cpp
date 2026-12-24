// @flags /O1 /Oi /Gr /GL-
/* PLAYER_SLOT_GET.CPP: the slot of g_player_slots at an index. Retail compiled it
   without LTCG: its only caller (0x18fc44) does not inline it and keeps the
   profile index it needs after the call in ebx, as it must around a
   standard __fastcall callee that may clobber edx (lane H) */

#include "base_definitions.h"
#include "globals.h"

/* the slot (0xc70 bytes; player_slots.cpp) */
struct s_player_slot_view;

/* Startup constructs the four controller slots in place (0x3778a1). */
s_player_slot_view *__stdcall player_slots_construct(s_player_slot_view *slots);

struct c_local_player_slots_initializer
{
	c_local_player_slots_initializer()
	{
		player_slots_construct((s_player_slot_view *)g_player_slots);
	}
};
static c_local_player_slots_initializer initialize_local_player_slots;

// @retail 0x18f576
s_player_slot_view *player_slot_get(long index)
{
	s_player_slot_view *slot = NULL;

	if (index != NONE)
	{
		slot = (s_player_slot_view *)&g_player_slots[index];
	}
	return slot;
}
