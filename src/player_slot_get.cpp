// @flags /O1 /Oi /Gr /GL-
/* Access to the four local player slots in g_player_slots, and their construction when the game starts. */

#include "base_definitions.h"
#include "globals.h"

/* A player slot (0xc70 bytes), described in player_slots.h. */
struct s_player_slot_view;

s_player_slot_view *__stdcall player_slots_construct(s_player_slot_view *slots);

/* Constructs the four slots in place before the game starts. */
struct c_local_player_slots_initializer
{
	c_local_player_slots_initializer()
	{
		player_slots_construct((s_player_slot_view *)g_player_slots);
	}
};
static c_local_player_slots_initializer initialize_local_player_slots;

// Returns the slot at an index, or NULL for NONE.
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
