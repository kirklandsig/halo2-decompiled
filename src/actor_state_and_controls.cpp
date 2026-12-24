// @flags /O2 /Ob1 /Gr
/* ACTOR_STATE_AND_CONTROLS.CPP: an actor flag setter (lane M; called by the behaviors of
   0x1a8000..0x1affff) */

#include "base_definitions.h"
#include "ai_actor.h"
#include "unit_requests.h"
#include <string.h>

struct s_actor_timers_x
{
	byte field_000[0x2e8];
	long reference;
	short field_2ec;
	short field_2ee;
	bool field_2f0;
	byte field_2f1;
	short field_2f2;
	short field_2f4;
	byte field_2f6[0xa];
	long field_300;
	short field_304;
	short field_306;
};

// Counts down actor timers, clears expired references and advances an elapsed time counter.
// @retail 0x1e36d0
void actor_update_timers(long actor_index)
{
	s_actor_timers_x *actor = (s_actor_timers_x *)actor_get(actor_index);
	if (actor->reference != NONE)
	{
		actor->field_2ee--;
		if (actor->field_2ee <= 0)
		{
			actor->reference = NONE;
			actor->field_2ec = NONE;
			actor->field_2ee = NONE;
			actor->field_2f0 = false;
		}
	}
	if (actor->field_2f2 > 0)
		actor->field_2f2--;
	if (actor->field_2f4 > 0)
		actor->field_2f4--;
	if (actor->field_304 > 0)
	{
		actor->field_304--;
		if (actor->field_304 == 0)
			actor->field_300 = NONE;
	}
	if (actor->field_306 >= 0 && actor->field_306 < 32767)
		actor->field_306++;
}

// Sets whether to lower the weapon in both the combat state and the controls sent to the unit.
// @retail 0x1e4220
inline void actor_set_weapon_lowered(long actor_index, bool enabled)
{
	s_actor_view *actor = actor_get(actor_index);
	*((bool *)actor + 0x6d0) = enabled;
	if (enabled)
		actor->flags810 |= 0x08000000;
	else
		actor->flags810 &= ~0x08000000;
}

// Requests a jump through the unit controls for this tick.
// @retail 0x1e4260
inline void actor_request_jump(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	dword flags = actor->flags810;
	actor->flags810 = flags | 2;
}

// Sets or clears the boost request unless the current vehicle prevents starting a boost.
// @retail 0x1e4290
inline void actor_set_boost(long actor_index, bool value)
{
	bool *enable = &value;
	s_actor_view *actor = actor_get(actor_index);

	if (*enable)
	{
		byte unknown229 = actor->unknown229;
		if (!unknown229)
			{
			long target_index = actor->unknown26c;
			if (NONE != target_index)
			{
	   bool allowed = 0 >= *(byte *)&ai_object_get(target_index)->unknown34c;
	   *enable = allowed;
	   if (!(bool)allowed) return;
	  }
		}
		dword flags = actor->flags810;
		actor->flags810 = flags | 0x800;
	}
	else
	{
		actor->flags810 &= ~0x800;
	}
}

void actor_end_prop_searches(long actor_index);
void actor_forget_remembered_props(long actor_index);

// Adjusts remembered props for the new alert state and resets the time spent in that state.
// @retail 0x1e4500
void actor_set_alert_state(long actor_index, short mode)
{
	if (mode <= 3)
	{
		s_actor_view *actor = actor_get(actor_index);
		switch (mode)
		{
		case 0:
		case 1:
			actor_forget_remembered_props(actor_index);
			break;
		case 2:
			actor_end_prop_searches(actor_index);
			break;
		}
		actor->unknown086 = mode;
		*(long *)actor->unknown088 = 0;
	}
}

/* a request with no arguments, written out where it is used */
static __forceinline bool unit_request_simple(long type, long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}

// Requests a grenade throw and saves the current tick if the unit accepts.
// @retail 0x1e4310
bool actor_request_grenade_throw(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (unit_request_simple(0x16, actor->unknown018))
	{
		*(long *)((byte *)actor + 0x7c8) = g_game_time_globals->game_time;
		result = true;
	}
	return result;
}

// Clears a reference to the removed actor and notifies each running behavior of the removal.
// @retail 0x1e1740
void actor_on_actor_removed(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	const long *object_reference = &object_index;
	if (actor->unknown3cc == *object_reference)
		actor->unknown3cc = NONE;
	for (short i = 0; i <= actor->current; i++)
	{
		s_slot *slot = &actor->slots[i];
		t_slot_release callback = g_actor_behavior_handler_table[slot->type]->release24;
		if (callback)
			callback(actor_index, i < 4 ? &actor->slots[i] : NULL, *object_reference);
	}
}

#include "ai_object_iterators.h"

struct s_actor_object_query
{
	long definition_index;
	dword flags;
	byte field_8[0x14 - 8];
	long parent_index;
	byte field_18[0x28 - 0x18];
	dword location[2];
	byte field_30[0x70 - 0x30];
	vector3f direction;
	byte field_7c[0xaa - 0x7c];
	byte type;
	byte field_ab[0x134 - 0xab];
	dword flags134;
	byte field_138[2];
	short link_offset;
};

PRIVATE inline s_actor_object_query *actor_query_object(long index)
{
	return (s_actor_object_query *)ai_object_get(index);
}

PRIVATE inline long actor_query_root(long index)
{
	long result = NONE;
	while (index != NONE)
	{
		result = index;
		index = actor_query_object(index)->parent_index;
	}
	return result;
}

PRIVATE inline bool actor_query_enabled(long index)
{
	s_actor_object_query *object = actor_query_object(index);
	return !((bool)((object->flags >> 18) & 1)) && !((bool)((object->flags >> 7) & 1));
}

long object_get_root(long object_index);

// Checks whether the unit or at least one swarm member has an enabled root object.
// @retail 0x1e13f0
bool actor_can_activate(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->unknown018 != NONE)
	{
		if (actor_query_enabled(object_get_root(actor->unknown018)))
			result = true;
	}
	else
	{
		long perception_index = *(long *)((byte *)actor + 0x1c);
		if (perception_index != NONE)
		{
			long object_index = perception_get(perception_index)->object_index;
			while (!result && object_index != NONE)
			{
				s_actor_object_query *object = actor_query_object(object_index);
				long current = object_index;
				byte *links = object->flags134 == 0 ? (byte *)object + object->link_offset : NULL;
				object_index = links ? *(long *)(links + 0xc) : NONE;
				if (actor_query_enabled(actor_query_root(current)))
					result = true;
			}
		}
	}
	return result;
}

void clump_wake(long clump_index);

// Activates or deactivates the actor, waking its clump if needed and updating the active count.
// @retail 0x1e11b0
bool actor_change_activation(long actor_index, bool active)
{
 s_actor_view *actor = actor_get(actor_index);
 bool result = true;
 if (actor->unknown009 != active)
 {
  if (active)
  {
   if (actor_can_activate(actor_index))
   {
    long clump_index = actor->unknown07c;
    if (clump_index != NONE && !*(bool *)(g_clumps->data + (clump_index & 0xffff) * 0x50 + 0x1c))
     clump_wake(clump_index);
    actor->unknown009 = true;
    ++*(short *)((byte *)g_ai_shared_state + 0x36a);
   }
   else result = false;
  }
  else
  {
   actor->unknown009 = false;
   *(long *)((byte *)actor + 0x10) = g_game_time_globals->game_time;
   --*(short *)((byte *)g_ai_shared_state + 0x36a);
  }
 }
 return result;
}

// Checks whether an eligible actor has a unit or swarm member rooted in a cluster from the supplied set.
// @retail 0x1e12b0
bool actor_is_in_active_clusters(long actor_index, const dword *clusters)
{
 s_actor_view *actor = actor_get(actor_index);
 bool result = false;
 if (actor_can_activate(actor_index))
 {
  if (actor->unknown007)
  {
   long perception_index = *(long *)actor->unknown01c;
   if (perception_index != NONE)
   {
    long object_index = perception_get(perception_index)->object_index;
    while (object_index != NONE)
    {
     s_actor_object_query *object = actor_query_object(object_index);
     long current = object_index;
     byte *links = object->flags134 == 0 ? (byte *)object + object->link_offset : NULL;
     object_index = links ? *(long *)(links + 0xc) : NONE;
     long cluster = *(short *)((byte *)actor_query_object(actor_query_root(current)) + 0x2c);
     if (cluster == NONE)
      continue;
     result = (clusters[cluster >> 5] & (1 << (cluster & 31))) != 0;
     if (!result)
      continue;
     break;
    }
   }
  }
  else
  {
   long cluster = *(short *)((byte *)actor_query_object(object_get_root(actor->unknown018)) + 0x2c);
   if (cluster != NONE)
    result = (clusters[cluster >> 5] & (1 << (cluster & 31))) != 0;
  }
 }
 return result;
}

bool actor_toggle_unit_cloaking(long actor_index, bool flag);
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);
void dynamic_firing_points_set_owner(long actor_index, long owner_index);

struct s_actor_options
{
 byte field_0[0x24];
 dword flags;
 short mode;
};

// Applies squad orders for alertness, camouflage and behavior, clearing prior assignments.
// @retail 0x1e4570
void actor_apply_squad_orders(long actor_index, const s_actor_options *options)
{
 const long *index_reference = &actor_index;
 s_actor_view *actor = actor_get(*index_reference);
 bool second = false;
 bool first = second;
 bool third = second;
 actor_claim_firing_position(*index_reference, g_firing_position_none);
 *((bool *)actor + 0x227) = false;
 if (options)
 {
  first = (bool)((options->flags >> 6) & 1);
  second = (bool)((options->flags >> 7) & 1);
  third = (bool)((options->flags >> 8) & 1);
  if (options->mode > 0)
   actor_set_alert_state(*index_reference, options->mode - 1);
 }
 *((bool *)actor + 0x224) = third;
 *((bool *)actor + 0x223) = second;
 actor_toggle_unit_cloaking(*index_reference, first);
 if (*((bool *)actor + 0x224) && actor->unknown26c != NONE &&
  actor->unknown018 != NONE && *(long *)((byte *)actor + 0x858) == NONE)
  unit_request_by_type(actor->unknown018, 0x1d);
 if (*(long *)((byte *)actor + 0x3f4) != NONE)
  dynamic_firing_points_set_owner(*index_reference, NONE);
}
