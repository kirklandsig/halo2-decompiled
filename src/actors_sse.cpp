// @flags /O2 /arch:SSE /Gr
/* ACTORS_SSE.CPP: the actor functions built with SSE code (the rest are in
   src/actors.cpp): moving an actor's locations into the current structure
   bsp, and the actor helpers the ai script functions (ai_script_commands.cpp)
   call */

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

/* the leaves of the structure bsp (g_loaded_level_section) */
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

/* moves the actor into the current structure bsp (g_scenario_loaded_structure): drops its
   location record, and when actor_can_activate succeeds recomputes the
   location of the actor and of each prop it knows from a point a tenth of a
   unit along g_real_math_up3d from their positions, and resets the tracked props'
   views; returns actor_can_activate's result */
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

/* the units of the actors (a view of the objects of g_object_headers) */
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

/* whether the active actor, at state level 3 or more and within its first
   20 seconds of state ticks, has no behavior at level 0x38 */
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

/* flags the actor's swarm creature, or its unit (0x40 or 0x20 at +0x10a),
   then unless keep is set calls actor_release_and_unlink and updates its squad */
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

/* the object of an object index, data first */
static __forceinline s_actor_unit *actor_unit_get_from_headers(long object_index)
{
	s_actor_unit_header *headers = (s_actor_unit_header *)g_object_headers->data;
	return headers[object_index & 0xffff].object;
}

/* with flag set marks the actor's unit (+0x134 bit 8, 0.25 at +0x2b8, its
   +0xd4 object's 0x800000 bit), else calls unit_end_active_camouflage at rate 1;
   false when it has no unit */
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
