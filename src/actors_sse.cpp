// @flags /O2 /arch:SSE /Gr
/* The move of an actor into the structure bsp that is now loaded, and the actor functions behind some of the
   script commands (ai_script_commands.cpp): whether it is in combat, its death and its camouflage. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_actor.h"
#include "props.h"

void actor_clear_bsp_locations(long actor_index);
void actor_release_position_claims(long actor_index, bool conditional);
bool actor_can_activate(long actor_index);
void dynamic_firing_points_detach_actor(long actor_index);
void location_find_for_position(s_location *location, point3f const *point);
struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

/* a leaf of the structure bsp (g_loaded_level_section) */
struct s_actor_bsp_leaf
{
	short cluster_index;
	byte unknown2[6];
};
typedef char assert_actor_bsp_leaf_size[(sizeof(s_actor_bsp_leaf) == 8) ? 1 : -1];

struct s_actor_structure_bsp
{
	byte unknown00[0x30];
	s_actor_bsp_leaf *leaves;
};

/* Moves the actor into the loaded structure bsp (g_scenario_loaded_structure) and returns whether it can be
   active there. It always gives up its firing positions. If it can be active, its own location and those of
   the props it knows are found again, from points 0.1 above their positions, and searches for a prop in
   mode 1 start over. The references to the parameter and the result are there to match the original's
   code. */
// @retail 0x1e1500
bool actor_update_bsp_locations(long actor_index)
{
 const long *index_reference = &actor_index;
 s_actor_datum *actor = actor_datum_get(*index_reference);
 actor_clear_bsp_locations(*index_reference);
 actor_release_position_claims(*index_reference, false);
 s_actor_datum *state = actor_datum_get(*index_reference);
 if (state->location_record_owner_index != NONE)
 {
  if (state->location_record_index != NONE)
   dynamic_firing_points_detach_actor(*index_reference);
  state->location_record_owner_index = NONE;
  state->location_record_update_count = 0;
 }
 bool result = actor_can_activate(*index_reference);
 bool const *result_reference = &result;
 if (*result_reference)
 {
  actor->bsp_index = g_scenario_loaded_structure;
  point3f point;
  point.x = actor->position.x + g_real_math_up3d->i * 0.1f;
  point.y = actor->position.y + g_real_math_up3d->j * 0.1f;
  point.z = actor->position.z + g_real_math_up3d->k * 0.1f;
  location_find_for_position(&actor->location, &point);
  long prop_index = actor_get(*index_reference)->first_prop_index;
  struct prop_step
  {
   static __forceinline s_prop_node_view *next(long *cursor)
   {
    long index = *cursor;
    if (index == NONE) return NULL;
    s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (index & 0xffff) * 0x3c);
    *cursor = node->next_index;
    return node;
   }
  };
  s_prop_node_view *prop;
  while ((prop = prop_step::next(&prop_index)) != NULL)
  {
   s_actor_object_observation *known_prop = prop_state_get_from_ref((s_prop_datum *)prop);
   s_prop_tracking_view *view = NULL;
   if (prop->view_index != NONE)
   {
    s_prop_tracking *tracking = tracking_get(prop->view_index);
    if (tracking) view = &tracking->view;
   }
   point.x = known_prop->position.x + g_real_math_up3d->i * 0.1f;
   point.y = known_prop->position.y + g_real_math_up3d->j * 0.1f;
   point.z = known_prop->position.z + g_real_math_up3d->k * 0.1f;
   if (g_scenario_loaded_structure == NONE)
   {
    known_prop->location.leaf_index = NONE;
    known_prop->location.cluster_index = NONE;
   }
   else
   {
    long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, &point);
    known_prop->location.leaf_index = leaf;
    known_prop->location.cluster_index = leaf != NONE ? ((s_actor_structure_bsp *)g_loaded_level_section)->leaves[leaf].cluster_index : NONE;
   }
   known_prop->location.bsp_index = g_scenario_loaded_structure;
   known_prop->sector_index = NONE;
   if (view && view->search_mode == 1)
   {
    view->is_joint_search_complete = false;
    view->is_search_complete = false;
    view->has_search_failed = false;
    view->search_mode = 0;
    view->needs_search_restart = true;
    view->needs_joint_search_restart = true;
    view->is_last_position_checked = false;
    view->position_check_ticks = 0;
    view->last_position_detection = 0;
   }
  }
 }
 return *result_reference;
}

/* the unit of an actor, as far as this file reads it */
struct s_actor_unit
{
	byte unknown000[0xd4];
	long replicated_object_index;
	byte unknown0d8[0x10a - 0xd8];
	word vitality_flags;
	byte unknown10c[0x134 - 0x10c];
	dword unit_flags;
	byte unknown138[0x2b8 - 0x138];
	real camouflage_rate;
};

struct s_actor_unit_header
{
	byte unknown00[8];
	s_actor_unit *object;
};

inline s_actor_unit *actor_unit_get(long object_index)
{
	return ((s_actor_unit_header *)g_object_headers->data)[object_index & 0xffff].object;
}

short actor_behavior_find_level(long owner_index, short type);
void object_wake_with_parents(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
void unit_end_active_camouflage(long unit_index, real rate);
void __stdcall actor_release_and_unlink(long index, bool value);
void swarm_creatures_set_object_flag(long perception_index, bool flag);
void squad_update_statistics(long squad_index);

/* Whether the actor is active and in combat: its state_level is 3 or more, at most 20 seconds of
   state_ticks have passed, and it does not run the retreat group (behavior type 0x38). */
// @retail 0x1e1de0
bool actor_is_engaged_in_combat(long actor_index)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	bool result = true;

	if (actor->active && actor->state_level > 2 && actor->state_ticks <= g_game_time_globals->ticks_per_second * 20)
	{
		if (actor_behavior_find_level(actor_index, 0x38) != NONE)
			result = false;
	}
	else
	{
		result = false;
	}
	return result;
}

/* Marks the actor's unit, or the creatures of its swarm, to be killed, silently (0x40) if flag is set, else
   in the normal way (0x20). Unless keep is set, the actor itself is removed at once as a casualty and its
   squad's counts are updated. */
// @retail 0x1e2a00
void actor_request_death(long actor_index, bool flag, bool keep)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	long squad_index = actor->squad_index;

	if (actor->swarm)
	{
		if (actor->perception_index != NONE)
			swarm_creatures_set_object_flag(actor->perception_index, flag);
	}
	else
	{
		s_actor_unit *unit = actor_unit_get(actor->unit_index);
		if (flag)
			unit->vitality_flags |= 0x40;
		else
			unit->vitality_flags |= 0x20;
		object_wake_with_parents(actor->unit_index);
	}

	if (!keep)
	{
		actor_release_and_unlink(actor_index, 1);
		if (squad_index != NONE)
			squad_update_statistics(squad_index);
	}
}

/* actor_unit_get once more; it reads the headers' address first, to match the original's code */
static __forceinline s_actor_unit *actor_unit_get_from_headers(long object_index)
{
	s_actor_unit_header *headers = (s_actor_unit_header *)g_object_headers->data;
	return headers[object_index & 0xffff].object;
}

/* With flag set, starts the unit's active camouflage (flag 8) at a rate of 0.25 and reports the change to
   the simulation (0x800000); otherwise ends it at a rate of 1. Returns false when the actor has no unit. */
// @retail 0x1e32e0
bool actor_toggle_unit_cloaking(long actor_index, bool flag)
{
	s_actor_datum volatile const *actor = actor_datum_get(actor_index);
	long unit_index = actor->unit_index;
	bool result = false;

	if (unit_index != NONE)
	{
		if (flag)
		{
			s_actor_unit *unit = actor_unit_get_from_headers(unit_index);
			unit->unit_flags |= 8;
			unit->camouflage_rate = 0.25f;
			if (actor_unit_get_from_headers(unit_index)->replicated_object_index != NONE)
				simulation_entity_mark_changed(actor_unit_get_from_headers(unit_index)->replicated_object_index, 0x800000);
		}
		else
		{
			unit_end_active_camouflage(unit_index, 1.0f);
		}
		result = true;
	}
	return result;
}
