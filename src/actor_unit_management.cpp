// @flags /O2 /Gr
/* What ties an actor to the things it controls: its weapon, its unit or swarm, its squad and its team. Here
   actors are made for units and swarms, taken apart again, and told to forget props, objects and places that
   are gone. */

#include "base_definitions.h"
#include "squads.h"
#include "props.h"
#include "ai_actor.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "object_queries.h"
#include "marker_search.h"
#include "ai_actor_traversal.h"
#include "ai_clumps.h"
#include <string.h>

struct s_ai_weapon_definition
{
	byte unknown000[0x12f];
	byte is_melee_weapon : 1;
};

long unit_inventory_weapon_index(long unit_index, short weapon_index);

/* The weapon the actor fights with: for a gunner the current weapon of weapon_holder_index; for others, or
   when that has none, the current weapon of the actor's own unit. NONE if there is no such weapon. */
// @retail 0x1e1f20
long actor_find_active_weapon(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->is_gunner && actor->weapon_holder_index != NONE)
	{
		long unit_index = actor->weapon_holder_index;
		result = unit_inventory_weapon_index(unit_index, ai_object_get(actor->weapon_holder_index)->current_weapon);
	}
	if (result == NONE && actor->unit_index != NONE)
	{
		long unit_index = actor->unit_index;
		result = unit_inventory_weapon_index(unit_index, ai_object_get(actor->unit_index)->current_weapon);
	}
	return result;
}

/* The second weapon of the actor's unit, whose slot is at +0x213, behind that of the current weapon. NONE
   without a unit or without such a weapon. */
// @retail 0x1e1fd0
long actor_unit_offhand_weapon(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->unit_index != NONE)
	{
		long unit_index = actor->unit_index;
		result = unit_inventory_weapon_index(unit_index, *((signed char *)ai_object_get(actor->unit_index) + 0x213));
	}
	return result;
}

// Tells whether the actor has a weapon that fires: not a melee weapon, and firing is not forbidden to its
// unit (mask 0x02 in attack_restrictions).
// @retail 0x1e2030
bool actor_can_fire(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	bool result = false;

	if (weapon_index != NONE)
	{
		s_ai_weapon_definition *definition = (s_ai_weapon_definition *)g_tag_instances[ai_object_get(weapon_index)->definition_index & 0xffff].bytes;
		result = !TEST_FIELD_BIT(definition->is_melee_weapon);
		if (result && actor->unit_index != NONE && (ai_object_get(actor->unit_index)->attack_restrictions & 2))
			result = false;
	}
	return result;
}

void __stdcall unit_predict_aim_origin(long unit_index, short mode, const point3f *origin,
	const vector3f *forward, const real *offsets, point3f *point);

struct s_object_position_view
{
	byte field_0[0x30];
	point3f position;
	byte field_3c[0xaa - 0x3c];
	byte type;
};

// Predicts where a biped or vehicle (types 0 and 1) would look or fire from. For other objects it gives their
// position. For units, unknown0 supplies the forward vector and unknown1 supplies the offsets.
// @retail 0x1e3b00
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position)
{
	s_object_position_view *object = (s_object_position_view *)ai_object_get(object_index);
	const long *mode_reference = &mode;
	const point3f *const *origin_reference = &reference;
	const void *const *facing_pointer = &unknown0;
	const void *const *offset_reference = &unknown1;
	if ((1 << object->type) & 3)
		unit_predict_aim_origin(object_index, (short)*mode_reference, *origin_reference,
			(const vector3f *)*facing_pointer, (const real *)*offset_reference, position);
	else
		*position = object->position;
}

struct s_unit_control_input;
void unit_control_state_set_defaults(s_unit_control_input *state);
void unit_apply_control_state(long object_index, void *control);
void object_get_facing_vector(long object_index, vector3f *forward);
void __stdcall unit_set_active(long unit_index, bool active);

/* Takes the actor off its unit, which then has no actor (+0x12c) and is no longer active. The function is
   declared __stdcall to match the original's code. */
// @retail 0x1e1250 standard
void __stdcall actor_unlink_from_unit(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;
	if (unit_index != NONE)
	{
		*(long *)((byte *)ai_object_get(unit_index) + 0x12c) = NONE;
		actor->unit_index = NONE;
		unit_set_active(unit_index, false);
	}
}

void __stdcall actor_release_and_unlink(long actor_index, bool value);
long character_general_settings_get(long character_index);

// Gives the actor a unit to control. It leaves the unit it had, and an actor that controlled the new one is
// removed.
// @retail 0x1e0d50
void actor_take_control(long actor_index, long unit_index)
{
	long const *unit_reference = &unit_index;
	s_actor_view *actor = actor_get(actor_index);
	s_ai_object *unit = ai_object_get(*unit_reference);
	long old_actor = *(long *)((byte *)unit + 0x12c);
	if (old_actor != actor_index)
	{
		if (old_actor != NONE)
			actor_release_and_unlink(old_actor, 0);
		if (actor->unit_index != NONE)
			actor_unlink_from_unit(actor_index);
		actor->unit_index = *unit_reference;
		*(long *)((byte *)unit + 0x12c) = actor_index;
		unit_set_active(*unit_reference, true);
	}
}

struct s_actor_unit_state
{
	long name;
	short mode;
	byte field_6[0x28 - 6];
	vector3f forward;
	vector3f first;
	vector3f second;
	byte field_4c[0x7c - 0x4c];
};

struct s_actor_unit_vectors
{
	byte field_0[0x168];
	vector3f first;
	byte field_174[0x18c - 0x174];
	vector3f second;
};

// Lets the unit stand still: it gets neutral controls that keep its facing, aiming and looking directions,
// and is no longer active.
// @retail 0x1e31b0
void actor_neutralize_unit_controls(long unit_index)
{
	s_actor_unit_state state;
	unit_control_state_set_defaults((s_unit_control_input *)&state);
	state.name = 0x6000085;
	state.mode = 1;
	object_get_facing_vector(unit_index, &state.forward);
	s_actor_unit_vectors *unit = (s_actor_unit_vectors *)ai_object_get(unit_index);
	state.first = unit->first;
	state.second = unit->second;
	unit_apply_control_state(unit_index, &state);
	unit_set_active(unit_index, false);
}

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

/* Follows attachments to the outermost parent. */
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

struct s_actor_object_sample
{
	point3f point;
	point3f center;
	vector3f direction;
	dword location[2];
	vector3f velocity;
};

// Samples the object's world position and facing, but takes velocity and location from the root object.
// The sight point is marker 0x4000095 on bipeds and vehicles and the world position on other objects.
// @retail 0x1e3a00
void actor_sample_object_motion(long object_index, s_actor_object_sample *sample)
{
	s_actor_object_sample *const *sample_reference = &sample;
	point3f *point_output = &(*sample_reference)->point;
	s_actor_object_query *object = actor_query_object(object_index);
	object_get_world_position(object_index, &(*sample_reference)->center);
	(*sample_reference)->direction = object->direction;
	if ((1 << object->type) & 3)
	{
		s_object_marker marker;
		object_find_markers(object_index, 0x4000095, &marker, 1, false);
		memcpy(point_output, &marker.matrix.position, sizeof(point3f));
	}
	else
		memcpy(point_output, &point_output[1], sizeof(point3f)); /* The center follows the sight point. */
	object_root_read_velocities(object_index, &(*sample_reference)->velocity, NULL);
	s_actor_object_query *root = actor_query_object(actor_query_root(object_index));
	struct location_pair { long first; long second; };
	*(location_pair *)(*sample_reference)->location = *(location_pair *)root->location;
}

/* The variant number matches the byte at +0xb1 on each unit. */
struct s_actor_variant_entry
{
	long value;
	short variant;
	byte field_6[6];
};

struct s_actor_variant_definition
{
	byte field_0[0x2c];
	long count;
	s_actor_variant_entry *entries;
};

// Chooses the variant for a new unit of a character: the one that the fewest of its actors have now, at
// random among equals. Returns the value of the entry, or 0 when the character has no usable variant.
// @retail 0x1e06b0
long actor_choose_character_variant(long tag_index)
{
	long result = 0;
	s_actor_variant_definition *definition = (s_actor_variant_definition *)g_tag_instances[tag_index & 0xffff].bytes;
	if (definition->count == 1)
	{
		result = definition->entries[0].value;
		goto done;
	}
	if (definition->count > 1)
	{
		signed char counts[64];
		signed char choices[64];
		memset(counts, 0, sizeof(counts));
		s_actor_iterator iterator;
		actor_iterator_initialize(&iterator, false);
		s_actor_view *actor;
		while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (*(long *)((byte *)actor + 0x54) == tag_index && actor->unit_index != NONE)
			{
				signed char variant = *((signed char *)ai_object_get(actor->unit_index) + 0xb1);
				if (variant >= 0 && variant < 64)
					counts[variant]++;
			}
		}
		short choice_count = 0;
		short minimum = 32767;
		for (short i = 0; i < definition->count; i++)
		{
			s_actor_variant_entry *entry = &definition->entries[i];
			if (entry->value && entry->variant >= 0 && entry->variant < 64)
			{
				short count = counts[entry->variant];
				if (count < minimum)
				{
					choices[0] = (signed char)i;
					choice_count = 1;
					minimum = count;
				}
				else if (count == minimum)
					choices[choice_count++] = (signed char)i;
			}
		}
		if (choice_count > 0)
		{
			dword seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
			g_random_seeds->deterministic_seed = seed;
			short choice = (short)(((seed >> 16) * choice_count) >> 16);
			result = definition->entries[choices[choice]].value;
		}
	}
done:
	return result;
}

void swarm_set_team(long perception_index, short team);
void swarm_reset_orientations(long perception_index);

// Sets the team of the actor and of its unit or swarm.
// @retail 0x1e1150
void actor_assign_allegiance(long actor_index, short team)
{
 s_actor_view *actor = actor_get(actor_index);
 actor->team = team;
 if (actor->is_swarm)
  swarm_set_team(*(long *)actor->perception_index, team);
 else if (actor->unit_index != NONE)
  *(short *)((byte *)ai_object_get(actor->unit_index) + 0x138) = team;
}

// Stops all active actors when the ai is switched off: units get neutral controls, and the creatures of
// swarms have their orientation reset. The actors are marked for reactivation.
// @retail 0x1e3240
void actor_on_ai_disabled(void)
{
 s_actor_iterator iterator;
 actor_iterator_initialize(&iterator, true);
 while (actor_iterator_advance(&iterator))
 {
  s_actor_view *actor = actor_get(iterator.actor_index);
  if (actor->is_swarm && *(long *)actor->perception_index != NONE)
   swarm_reset_orientations(*(long *)actor->perception_index);
  else
   actor_neutralize_unit_controls(actor->unit_index);
  actor->needs_reactivation = 1;
 }
}

void actor_reset_movement_goal(long actor_index);

// Gives up the actor's firing position, a movement goal that is a firing position (types 4 to 6) and the
// last four positions, and tells the behaviors. With conditional set, goal and history lose only dynamic
// firing points (0x8000 in the second half of the reference).
// @retail 0x1e22d0
void actor_release_position_claims(long actor_index, bool conditional)
{
 s_actor_view *actor = actor_get(actor_index);
 actor_claim_firing_position(actor_index, g_firing_position_none);
 if (actor->goal_type == 4 || actor->goal_type == 5 || actor->goal_type == 6)
 {
  if (!conditional || (*(word *)((byte *)actor + 0x4ba) & 0x8000))
   actor_reset_movement_goal(actor_index);
 }
 byte *entry = (byte *)actor + 0x402;
 long count = 4;
 do
 {
  if (!conditional || (*(word *)(entry + 2) & 0x8000))
   *(s_reference *)entry = g_firing_position_none;
  entry += 6;
 } while (--count);
 for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
 {
  short type = actor->slots[slot_index].type;
  s_slot_handler volatile const *handler = g_actor_behavior_handler_table[type];
  t_slot_notify callback = handler->on_position_claims_released;
  if (callback)
   callback(actor_index, slot_index < 4 ? &actor->slots[slot_index] : NULL, conditional);
 }
}

void swarm_forget_prop(long perception_index, long index);

// Here object_index is a prop reference. Clears it from the actor's targets, threats, hazards, goals,
// aim and gaze, then notifies the swarm and active behaviors.
// @retail 0x1e2150
void actor_on_prop_removed(long actor_index, long object_index)
{
 s_actor_view *actor = actor_get(actor_index);
 if (*(long *)((byte *)actor + 0x338) == object_index)
  *(long *)((byte *)actor + 0x338) = NONE;
 if (*(long *)((byte *)actor + 0x32c) == object_index)
  *(long *)((byte *)actor + 0x32c) = NONE;
 if (actor->threat_prop_index == object_index)
  actor->threat_prop_index = NONE;
 if (actor->hazard_prop_index == object_index)
 {
  actor->hazard_prop_index = NONE;
  actor->hazard_type = 0;
 }
 if (*(short *)((byte *)actor + 0x722) == 1 && *(long *)((byte *)actor + 0x724) == object_index)
 {
  *(long *)((byte *)actor + 0x724) = NONE;
  *(short *)((byte *)actor + 0x722) = 0;
 }
 if (*(long *)((byte *)actor + 0x7e0) == object_index)
  *(long *)((byte *)actor + 0x7e0) = NONE;
 if (actor->surprise_prop_index == object_index)
  actor->surprise_prop_index = NONE;
 if (actor->goal_type == 7 && *(long *)((byte *)actor + 0x4b8) == object_index)
 {
  actor->goal_type = 0;
  actor->target_object_index = NONE;
 }
 if (*(short *)((byte *)actor + 0x688) == 1 && *(long *)((byte *)actor + 0x68c) == object_index)
  *(long *)((byte *)actor + 0x68c) = NONE;
 if (*(short *)((byte *)actor + 0x6a0) == 1 && *(long *)((byte *)actor + 0x6a4) == object_index)
  *(long *)((byte *)actor + 0x6a4) = NONE;
 if (*(short *)((byte *)actor + 0x6b0) == 1 && *(long *)((byte *)actor + 0x6b4) == object_index)
  *(long *)((byte *)actor + 0x6b4) = NONE;
 if (actor->is_swarm && *(long *)actor->perception_index != NONE)
  swarm_forget_prop(*(long *)actor->perception_index, object_index);
 for (short i = 0; i <= actor->current; ++i)
 {
  s_slot *slot = &actor->slots[i];
  t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_prop_removed;
  if (callback) callback(actor_index, i < 4 ? &actor->slots[i] : NULL, object_index);
 }
}

void swarm_creatures_clear_index20(long perception_index);

/* Keeps the loaded BSP but clears the leaf and cluster. */
PRIVATE inline void location_make_empty(s_location *location)
{
 location->leaf_index = NONE;
 location->cluster_index = NONE;
 location->bsp_index = g_scenario_loaded_structure;
}

/* The iterator in ai_clump_iterators.cpp visits the actor's prop references. */
struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

// Drops everything that belongs to a structure bsp: the actor's location and path, the locations of its
// props and its searches of mode 1, and tells the behaviors.
// @retail 0x1e23c0
void actor_clear_bsp_locations(long actor_index)
{
 s_actor_view *actor = actor_get(actor_index);
 location_make_empty(&((s_actor_datum *)actor)->location);
 actor->has_cached_location[0] = 0;
 actor->location.sector_index = NONE;
 actor_reset_state(actor_index);
 if (actor->goal_type == 2)
  actor->goal_sector_index = NONE;
 *(long *)((byte *)actor + 0x4fc) = NONE;
 if (actor->is_swarm && ((s_actor_datum *)actor)->perception_index != NONE)
  swarm_creatures_clear_index20(((s_actor_datum *)actor)->perception_index);
 for (short i = 0; i <= actor->current; ++i)
 {
  t_slot_proc callback = g_actor_behavior_handler_table[actor->slots[i].type]->on_bsp_locations_cleared;
  if (callback)
   callback(actor_index, i < 4 ? &actor->slots[i] : NULL);
 }
 s_iterator iterator;
 actor_prop_iterator_begin(actor_index, &iterator);
 s_prop_node_view *prop;
 while ((prop = (s_prop_node_view *)actor_advance_contact_walk(&iterator)) != NULL)
 {
  /* The pragma keeps the next call from being inlined, to match the original's code. */
#pragma inline_depth(0)
  s_actor_object_observation *prop_block = prop_state_get_from_ref((s_prop_datum *)prop);
#pragma inline_depth()
  s_prop_tracking_view *view = (s_prop_tracking_view *)prop_node_view(prop);
  location_make_empty(&prop_block->location);
  prop_block->sector_index = NONE;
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

bool actor_can_activate(long actor_index);
void squad_add_actor(long actor_index, short squad_index, bool keep_team);
void squad_remove_actor(long actor_index, bool keep_count);
void actor_add_to_unassigned_list(long actor_index);
void actor_remove_from_unassigned_list(long actor_index);

// Moves the actor to another squad, or to the unassigned list for a squad_index of -1. An actor that cannot
// be active now also goes to that list; +0x34 keeps the squad it is to join later.
// @retail 0x1e3400
void actor_reassign_squad_membership(long actor_index, short squad_index)
{
 s_actor_view *actor = actor_get(actor_index);
 actor_release_position_claims(actor_index, false);
 if (*((byte *)actor + 0xa))
  actor_remove_from_unassigned_list(actor_index);
 else if (*(long *)((byte *)actor + 0x30) != NONE)
  squad_remove_actor(actor_index, false);
 if (actor_can_activate(actor_index))
 {
  if (squad_index != NONE)
  {
   squad_add_actor(actor_index, squad_index, true);
   return;
  }
 }
 else
  *(long *)((byte *)actor + 0x34) = squad_index;
 actor_add_to_unassigned_list(actor_index);
}

void dynamic_firing_points_set_owner(long actor_index, long owner_index);
void command_script_forget_object(long actor_index, long object_index);

// Makes the actor forget an object that is deleted, such as its vehicle, the holder of its weapon or what
// blocks its path, and tells its behaviors and its command script.
// @retail 0x1e17d0
void actor_on_object_deleted(long actor_index, long object_index)
{
 const long *object_reference = &object_index;
 s_actor_view *actor = actor_get(actor_index);
 if (actor->vehicle_index == *object_reference)
 {
  actor->vehicle_index = NONE;
  *((byte *)actor + 0x266) = 0;
  *((byte *)actor + 0x267) = 0;
  *(short *)((byte *)actor + 0x270) = 0;
 }
 if (actor->weapon_holder_index == *object_reference)
 {
  actor->weapon_holder_index = NONE;
  actor->is_gunner = 0;
 }
 if (*(long *)((byte *)actor + 0x5ac) == *object_reference)
 {
  *(long *)((byte *)actor + 0x5ac) = NONE;
  *(short *)((byte *)actor + 0x5b0) = NONE;
 }
 if (*(long *)((byte *)actor + 0x348) == *object_reference)
  *(long *)((byte *)actor + 0x348) = NONE;
 if (*(long *)((byte *)actor + 0x300) == *object_reference)
 {
  *(long *)((byte *)actor + 0x300) = NONE;
  *(short *)((byte *)actor + 0x304) = 0;
 }
 if (*(long *)((byte *)actor + 0x2e8) == *object_reference)
  *(long *)((byte *)actor + 0x2e8) = NONE;
 if (*(long *)((byte *)actor + 0x7e4) == *object_reference)
  *(long *)((byte *)actor + 0x7e4) = NONE;
 if (*(long *)((byte *)actor + 0x3f8) == *object_reference)
  dynamic_firing_points_set_owner(actor_index, NONE);
 for (short i = 0; i <= actor->current; ++i)
 {
  s_slot *slot = &actor->slots[i];
  t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_object_deleted;
  if (callback) callback(actor_index, i < 4 ? &actor->slots[i] : NULL, *object_reference);
 }
 command_script_forget_object(actor_index, *object_reference);
}

void dynamic_firing_points_detach_actor(long actor_index);
void location_find_for_position(s_location *location, point3f const *point);
struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_actor_leaf_view
{
 short cluster;
 byte field_2[6];
};
struct s_actor_bsp_view
{
 byte field_0[0x30];
 s_actor_leaf_view *leaves;
};

bool actor_update_bsp_locations(long actor_index);

extern void *g_ai_assault_state;
void command_script_clear_queue(long actor_index);
void clump_detach_member(long clump_index, long actor_index);
void record_pool_release(s_record_pool *pool, long index);
void actor_on_actor_removed(long actor_index, long object_index);
void dynamic_firing_points_detach_actor(long actor_index);
void swarm_leader_detach(long actor_index);

/* Stops behaviors, leaves joints, squad and clump, releases props and firing positions and notifies other
   actors. Detaches the unit or swarm before freeing the actor. With value set, squad_remove_actor keeps
   the squad count and the assault records a casualty for characters with flag bit 3 set. */
/* The __stdcall declaration matches the original's code. */
// @retail 0x1e1a00 standard
void __stdcall actor_release_and_unlink(long actor_index, bool value)
{
	s_actor_view *actor = actor_get(actor_index);
	for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[actor->slots[slot_index].type];
		if (handler->stop)
			handler->stop(actor_index, slot_index < 4 ? &actor->slots[slot_index] : NULL);
	}
	actor->current = NONE;
	command_script_clear_queue(actor_index);
	for (short memory_index = 0; memory_index < 4; memory_index++)
	{
		if (actor->memory[memory_index].type != NONE)
		{
			s_actor_view *owner = actor_get(actor_index);
			s_slot_memory_entry *memory = &owner->memory[memory_index];
			byte *entry = g_joint_states->data + (memory->joint_index & 0xffff) * 0xbc;
			*(long *)(entry + *(short *)((byte *)memory + 2) * 12 + 4) = NONE;
			*(short *)(entry + *(short *)((byte *)memory + 2) * 12 + 8) = 1;
			owner->memory[memory_index].type = NONE;
		}
	}
	if (actor->is_unassigned[0])
		actor_remove_from_unassigned_list(actor_index);
	else
		squad_remove_actor(actor_index, value);
	if (actor->clump_object_index != NONE)
		clump_detach_member(actor->clump_object_index, actor_index);
	s_iterator prop_walk;
	actor_prop_iterator_begin(actor_index, &prop_walk);
	while (actor_advance_contact_walk(&prop_walk))
	{
		actor_on_prop_removed(actor_index, prop_walk.index);
		s_prop_node_view *node = prop_node_get(prop_walk.index);
		if (node->view_index != NONE)
			record_pool_release(g_prop_trackings, node->view_index);
		record_pool_release(g_prop_references, prop_walk.index);
	}
	actor->first_prop_index = NONE;
	s_record_pool_iterator prop_iterator;
	byte *prop;
	prop_iterator.data = g_props;
	prop_iterator.index = NONE;
	while ((prop = data_iterator_next_inlined(&prop_iterator)) != NULL)
	{
		if (*(long *)(prop + 0x1c) == actor_index)
			*(long *)(prop + 0x1c) = NONE;
	}
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, false);
	s_actor_view *other;
	while ((other = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (actor != other)
			actor_on_actor_removed(iterator.actor_index, actor_index);
	}
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (*(long *)((byte *)actor + 0x3f4) != NONE)
		dynamic_firing_points_detach_actor(actor_index);
	if (actor->is_swarm)
	{
		if (*(long *)((byte *)actor + 0x1c) != NONE)
			swarm_leader_detach(actor_index);
	}
	else
	{
		if (actor->unit_index != NONE)
		{
			byte *unit = (byte *)ai_object_get(actor->unit_index);
			/* The biped keeps the character index after its controller is removed. */
			if (*(byte *)(unit + 0xaa) == 0)
				*(long *)(unit + 0x3d8) = actor->character_index;
		}
		actor_unlink_from_unit(actor_index);
	}
	byte *definition = (byte *)character_general_settings_get(actor_get(actor_index)->character_index);
	bool counted = false;
	if (definition)
		counted = ((*(dword *)definition >> 3) & 1) != 0;
	if (counted)
	{
		byte *counts = (byte *)g_ai_assault_state;
		--*(short *)(counts + 6);
		if (value)
		{
			++*(short *)(counts + 8);
			*(long *)(counts + 0xc) = g_game_time_globals->game_time;
		}
		long i = 0;
		do
		{
			if (*(long *)(counts + 0x18 + i * 4) == actor_index)
			{
				*(long *)(counts + 0x18 + i * 4) = NONE;
				*(short *)(counts + 0x12 + i * 2) = 0;
			}
		} while (++i < 3);
	}
	s_actor_view *actor_view = actor_get(actor_index);
	if (actor_view->receives_updates)
	{
		actor_view->receives_updates = false;
		*(long *)((byte *)actor_view + 0x10) = g_game_time_globals->game_time;
		--*(short *)((byte *)g_ai_shared_state + 0x36a);
	}
	record_pool_release(g_actors, actor_index);
}

long __stdcall actor_create(long definition_index);
void actor_refresh_movement_state(long actor_index);

/* The behavior_class selects a default team when neither squad nor unit supplies one. */
extern short const g_actor_default_team_table[20];

// Creates an actor of the character entry_index for a unit and returns its index. Its team is that of the
// squad's definition, else that of the unit, else the default of its class. flag sets activity_mode to 0
// instead of 3. An actor without a cluster in the loaded bsp is removed again, and the result is -1.
// @retail 0x1e0160
long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag)
{
	long actor_index = NONE;
	long resolved_squad = squad_index;
	long const *unit_reference = &unit_index;
	bool const *flag_reference = &flag;
	byte *squad = NULL;
	if (squad_index != NONE)
		squad = g_squads->data + (squad_index & 0xffff) * 0x98;
	if (*unit_reference != NONE && entry_index != NONE)
	{
		actor_index = actor_create(entry_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			actor_take_control(actor_index, *unit_reference);
			if (squad_index == NONE)
				actor_add_to_unassigned_list(actor_index);
			else
			{
				if (!(squad_index & 0xffff0000))
					resolved_squad = (*(short *)squad << 16) | (squad_index & 0xffff);
				squad_add_actor(actor_index, (short)resolved_squad, false);
			}
			byte *unit = (byte *)ai_object_get(*unit_reference);
			short entry_team = 0;
			if (resolved_squad != NONE)
			{
				byte *entry = *(byte **)((byte *)g_scenario + 0x164) + (resolved_squad & 0xffff) * 0x74;
				if (entry)
					entry_team = *(short *)(entry + 0x24);
			}
			short unit_team;
			if (entry_team != 0)
				actor_assign_allegiance(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)(unit + 0x138)) != NONE && unit_team != 0)
				actor_assign_allegiance(actor_index, unit_team);
			else
				actor_assign_allegiance(actor_index, g_actor_default_team_table[actor->behavior_class]);
			if (squad && !squad[0x76] && actor->team != 0)
				squad[0x76] = (byte)actor->team;
			actor->activity_mode = *flag_reference ? 0 : 3;
			actor_refresh_movement_state(actor_index);
			if (*(short *)((byte *)actor + 0x254) == NONE)
			{
				if (*(long *)((byte *)actor + 0x1c) != NONE)
					swarm_leader_detach(actor_index);
				actor_release_and_unlink(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

void __stdcall swarm_leader_attach(long actor_index, long perception_index);

// Does the same as actor_initialize_unit_controller for a unit or, when unit_index is -1, for the swarm
// perception_index.
// @retail 0x1e02f0
long __stdcall actor_create_with_swarm_support(long entry_index, long squad_index, long unit_index, long perception_index, bool flag)
{
	long actor_index = NONE;
	long const *unit_reference = &unit_index;
	long const *perception_reference = &perception_index;
	bool const *flag_reference = &flag;
	byte *squad = NULL;
	if (squad_index != NONE)
		squad = g_squads->data + (squad_index & 0xffff) * 0x98;
	if ((*unit_reference != NONE || *perception_reference != NONE) && entry_index != NONE)
	{
		actor_index = actor_create(entry_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (*unit_reference != NONE)
				actor_take_control(actor_index, *unit_reference);
			else if (*perception_reference != NONE)
				swarm_leader_attach(actor_index, *perception_reference);
			if (squad_index == NONE)
				actor_add_to_unassigned_list(actor_index);
			else
			{
				if (!(squad_index & 0xffff0000))
					squad_index = (*(short *)squad << 16) | (squad_index & 0xffff);
				squad_add_actor(actor_index, (short)squad_index, false);
			}
			byte *unit = *unit_reference != NONE ? (byte *)ai_object_get(*unit_reference) : NULL;
			short entry_team = 0;
			if (squad_index != NONE)
			{
				byte *entry = *(byte **)((byte *)g_scenario + 0x164) + (squad_index & 0xffff) * 0x74;
				if (entry)
					entry_team = *(short *)(entry + 0x24);
			}
			short unit_team;
			if (entry_team != 0)
				actor_assign_allegiance(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)(unit + 0x138)) != NONE && unit_team != 0)
				actor_assign_allegiance(actor_index, unit_team);
			else
				actor_assign_allegiance(actor_index, g_actor_default_team_table[actor->behavior_class]);
			if (squad && !squad[0x76] && actor->team != 0)
				squad[0x76] = (byte)actor->team;
			actor->activity_mode = *flag_reference ? 0 : 3;
			actor_refresh_movement_state(actor_index);
			if (*(short *)((byte *)actor + 0x254) == NONE)
			{
				if (*(long *)((byte *)actor + 0x1c) != NONE)
					swarm_leader_detach(actor_index);
				actor_release_and_unlink(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

#include "unit_requests.h"

void unit_revive(long unit_index);
long character_vitality_settings_get(long tag_index);
void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);
bool game_has_team_alliance(short first, short second);
bool actor_change_activation(long actor_index, bool active);
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);

real random_draw_fraction(dword *seed);
long game_time_seconds_to_ticks(real seconds);
void *character_grenade_settings_get(long character_index, short key);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long flags);
void weapon_set_ammunition_fraction(long weapon_index, real fraction);
void weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds);

