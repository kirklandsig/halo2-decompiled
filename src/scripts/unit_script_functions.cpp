// @flags /O2 /Ob1 /arch:SSE /Gr
// The script evaluators in hs_game_evaluators.cpp use these functions to control units (bipeds and
// vehicles) and other objects. Start with object_set_health_and_shield for health,
// unit_is_in_vehicle_seat for riders and unit_start_scripted_animation for playback.
// Scripts also check weapons and change camouflage, movement, aiming, hit reactions and the rules
// for damage and dropped items. They can open and close a unit and check for a squad spawn request.
// unit_set_alive_value_exported can keep the object function "living" at zero.
// local_player_force_melee requests a strike from the first active local player's unit.
//
// A unit request asks a unit for one action, such as leaving a seat (see unit_requests.h).
// Variant children are the units that a unit's model variant attaches to it. They can have seats too.
// An animation graph lists the clips a unit can play. The base channel plays the whole-body pose.
// An overlay plays on top of it.

#include "unit_script_functions.h"
#include "layout_checks.h"
#include "unit_record.h"
#include "unit_object_type.h"
#include "unit_player_and_surface_entities.h"
#include "object_base_type.h"
#include "object_lifecycle.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "render_model_tag.h"
#include "animation_state.h"
#include "animation_graph_lookups.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "unit_request_ticks.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "globals.h"
#include "script_object_list.h"
#include "unit_requests.h"
#include "units.h"
#include "object_iterator.h"
#include "object_placement_flags.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "animation_blend_counter.h"
#include "object_queries.h"
#include "damage.h"
#include "simulation_entity_create.h"
#include "unit_active_camouflage.h"
#include "unit_seat_filters.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"
#include "unit_animation_control.h"
#include "object_transforms.h"
#include "render_model_nodes_and_permutations.h"
#include "matrix_products.h"
#include "unit_dual_wielding.h"
#include "unit_animation_access.h"
#include "object_regions.h"
#include <string.h>

/* The counter that blends a unit's aim between the raised and the lowered weapon pose.
   The blend functions read the ticks and curve of a fade as signed bytes. */
#define WEAPON_LOWERING_COUNTER(unit) ((s_blend_counter *)&((s_unit_animation_control *) \
	((byte *)(unit) + (unit)->animation_control_offset))->fades[_fade_weapon_lowering])

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	_script_melee_default_variant = 0, // The first of the four melee animations in s_unit_request
	_script_playback_bit = 4, // In the first word of s_unit_animation_control, set during scripted playback
	k_scripted_playback_flags = k_playing_impulse | (1 << _script_playback_bit),
	k_script_root_node = 0
};

#define k_script_frame_seconds (1.0f / k_animation_frames_per_second)

/* Sets the health and shield limits and resets both meters. A positive limit fills its meter and any
   other limit empties it. An object whose body is depleted, one that is dead or destroyed, keeps its old
   limits and meters. */
inline void object_set_maximum_vitality(long object_index, real maximum_body_vitality, real maximum_shield_vitality)
{
	if (object_index != NONE)
	{
		s_unit_record *object = UNIT_RECORD_AT(object_index);
		if (!TEST_FIELD_BIT(object->body_depleted))
		{
			object->maximum_body_vitality = maximum_body_vitality;
			object->maximum_shield_vitality = maximum_shield_vitality;
			object->body_vitality = maximum_body_vitality > 0.0f ? 1.0f : 0.0f;
			object->shield_vitality = maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
		}
	}
}

/* Sets health and shield limits for the list, skipping dead objects. Each meter starts full if its
   new limit is positive and empty otherwise. */
// @retail 0x11a220
void object_list_set_health_limits(long list_index, real maximum_body_vitality, real maximum_shield_vitality)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		object_set_maximum_vitality(object_index, maximum_body_vitality, maximum_shield_vitality);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Sets an object's health and shield from absolute values. The object keeps them as fractions of their maxima,
   capped at 1, and a nonpositive maximum gives zero. A drop from positive to zero or below marks the meter depleted.
   Body depletion also marks the shield depleted and can kill seated bipeds.
   Objects whose bodies are already depleted are skipped. */
// @retail 0x11a320
void object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality)
{
	if (object_index != NONE)
	{
		s_unit_record *object = UNIT_RECORD_AT(object_index);
		if (!TEST_FIELD_BIT(object->body_depleted))
		{
			real shield;

			if (object->maximum_shield_vitality <= 0.0f)
				shield = 0.0f;
			else if (shield_vitality >= object->maximum_shield_vitality)
				shield = 1.0f;
			else
				shield = shield_vitality / object->maximum_shield_vitality;

			if (object->maximum_body_vitality <= 0.0f)
				body_vitality = 0.0f;
			else if (body_vitality >= object->maximum_body_vitality)
				body_vitality = 1.0f;
			else
				body_vitality = body_vitality / object->maximum_body_vitality;

			if (object->shield_vitality > 0.0f && shield <= 0.0f)
				object_mark_shield_depleted(object_index);
			object->shield_vitality = shield;

			if (object->body_vitality > 0.0f && body_vitality <= 0.0f)
				object_mark_body_depleted(object_index, g_damage_owner_none, true, false);
			object->body_vitality = body_vitality;
		}
	}
}

// Sets health and shield for objects in the list from the same absolute values, as
// object_set_health_and_shield does. Each object's own limits cap them, so the results can differ.
// Objects whose bodies are already depleted keep both values.
// @retail 0x11a430
void object_list_set_health_and_shield(long list_index, real body_vitality, real shield_vitality)
{
	long reference_index;
	long object_index = object_list_begin_walk_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		object_set_health_and_shield(object_index, body_vitality, shield_vitality);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Tells whether the unit holds a weapon of the given definition in either hand. NONE for either argument
   gives false. */
// @retail 0x11a4d0
bool unit_is_holding_weapon_type(long unit_index, long definition_index)
{
	bool result = false;

	if (unit_index != NONE && definition_index != NONE)
	{
		s_record_pool *headers = g_object_headers;
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		short weapon_slot = unit->primary_weapon_slot;
		if (weapon_slot != NONE)
		{
			long weapon_index = unit->weapon_object_indices[weapon_slot];
			if (weapon_index != NONE &&
				((s_object_header_datum *)headers->data)[weapon_index & k_object_pool_index_mask].object->definition_index == definition_index)
				result = true;
		}
		weapon_slot = unit->secondary_weapon_slot;
		if (weapon_slot != NONE)
		{
			long weapon_index = unit->weapon_object_indices[weapon_slot];
			if (weapon_index != NONE &&
				((s_object_header_datum *)headers->data)[weapon_index & k_object_pool_index_mask].object->definition_index == definition_index)
				result = true;
		}
	}
	return result;
}

/* Sets or clears, for every unit in a list, the flag that keeps damage from pushing the unit and from
   making it play a reaction. */
// @retail 0x11a570
void unit_list_set_hit_reactions_disabled(long list_index, bool disabled)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
		{
			if (disabled)
				unit->hit_reactions_disabled = true;
			else
				unit->hit_reactions_disabled = false;
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Makes every unit in a list delete the items it discards instead of tossing them (see unit_discard_object).
   This call can only set the flag. */
// @retail 0x11a680
void unit_list_set_delete_dropped_items(long list_index)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
			unit->delete_dropped_items = true;
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Sets or clears the unit's motion stopped flag. Either way the unit loses its linear velocity but keeps
// its angular velocity, and a biped no longer counts as airborne.
// @retail 0x11a770
void unit_set_motion_stopped(long unit_index, bool stopped)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		SET_FLAG(unit->state_flags, _unit_motion_stopped_bit, stopped);
		unit->linear_velocity = *g_real_math_zero_vector3d;
		if (unit->object_type == _object_kind_biped)
		{
			// The biped is looked up again after its velocity is cleared to match the original's code.
			s_biped_motion_flags *flags = &((s_biped_record *)UNIT_RECORD_AT(unit_index))->motion_flags;
			flags->is_airborne = false;
		}
	}
}

// Controls whether the object function "living" (_unit_function_living) reports that the unit is alive.
// An object function is a named value that drives effects, colors or sounds. While suppressed, "living" gives zero.
// @retail 0x11a7f0
void unit_set_alive_value_exported(long unit_index, bool exported)
{
	if (unit_index != NONE)
	{
		dword *flags = &UNIT_RECORD_AT(unit_index)->state_flags;
		SET_FLAG(*flags, _unit_suppress_living_function_bit, !exported);
	}
}

// Fades normal camouflage in or out. The given seconds, at least one tick, set the rate for a full change in
// strength. A partial change runs at the same rate and so needs no more ticks. Turning camouflage off
// also ends extended camouflage, a second fade with a fixed rate of its own (see unit_camouflage_update).
// @retail 0x11a830
void unit_set_camouflage_over_time(long unit_index, bool enabled, real seconds)
{
	if (unit_index != NONE)
	{
		real minimum = g_game_time_globals->seconds_per_tick;
		if (!(seconds > minimum))
			seconds = minimum;
		real rate = 1.0f / (seconds * k_unit_camouflage_fade_rate);
		if (enabled)
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			unit->state_flags |= FLAG(_unit_camouflage_active_bit);
			unit->camouflage_fade_rate = rate * k_unit_camouflage_fade_rate;
			long entity_index = UNIT_RECORD_AT(unit_index)->replication_entity_index;
			if (entity_index != NONE)
				simulation_entity_mark_changed(entity_index, k_unit_update_camouflage);
		}
		else
		{
			unit_end_active_camouflage(unit_index, rate);
		}
	}
}

// Requests the opening animation on the unit and its variant children.
// @retail 0x11a8c0
void unit_open(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_open;
	request.playback_options.finish_immediately = false;
	request.playback_options.should_hold_animation = false;
	unit_request_dispatch(unit_index, &request);
}

// Requests the closing animation on the unit and its variant children.
// @retail 0x11a910
void unit_close(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_close;
	unit_request_dispatch(unit_index, &request);
}

// Tells whether a living unit has an active squad spawn request, including while it opens.
// Such a request asks a vehicle to let out one member of a squad.
// @retail 0x11a960
bool unit_is_spawning_squad(long unit_index)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (!TEST_FIELD_BIT(unit->body_depleted))
			result = (UNIT_ACTIONS_GET(unit)->active[_unit_request_squad_spawn >> k_unit_request_word_shift] &
				k_unit_request_squad_spawn_flag) != 0;
	}
	return result;
}

// Blends the unit's aim toward the raised weapon pose, in which its actor (the AI that runs it) can fire.
// Both weapon poses take their duration in script ticks of 1/30 second.
// @retail 0x11aac0
void unit_aim_raise_weapon(long unit_index, short ticks)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		animation_blend_counter_set(WEAPON_LOWERING_COUNTER(unit), false, (real)ticks * k_script_frame_seconds);
	}
}

// Blends the unit's aim toward the lowered weapon pose, in which the actor holds fire.
// One game tick or less leaves the weapon raised.
// @retail 0x11ab10
void unit_aim_lower_weapon(long unit_index, short ticks)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		animation_blend_counter_set(WEAPON_LOWERING_COUNTER(unit), true, (real)ticks * k_script_frame_seconds);
	}
}

// Returns the unit tag that lists the seats and their labels.
inline s_unit_definition *scripted_unit_get_definition(s_unit_record *unit)
{
	return (s_unit_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
}

// A walk over all units. unit points to the current unit, or is NULL at the end. The cursor holds its index.
// The pointer stands in this record to match the original's code.
struct s_scripted_unit_iterator
{
	s_unit_record *unit;
	s_object_table_cursor iterator;
};

// Starts a walk over all bipeds and vehicles.
inline void unit_iterator_new(s_scripted_unit_iterator *iterator)
{
	object_iterator_new(&iterator->iterator, k_object_unit_mask, 0);
}

// Advance to the next unit and return true if the iterator now holds its pointer and object index.
// Return false at the end.
inline bool unit_iterator_next(s_scripted_unit_iterator *iterator)
{
	iterator->unit = (s_unit_record *)object_advance_walk(&iterator->iterator);
	return iterator->unit != NULL;
}

/* List up to maximum_count seats and return the number listed. Search the unit first, then the
   children that its model variant attaches to it. A dead unit contributes no seats of its own,
   but the search still visits its children. */
inline long object_get_seats(long object_index, s_object_seat *seats, short maximum_count)
{
	short count = 0;
	unit_collect_seats(object_index, seats, &count, maximum_count);
	return count;
}

// Returns true if the unit occupies a seat with the given label on the vehicle or its variant children.
// NONE matches any seat label. Only the first k_unit_seat_search_limit seats found count, and a dead
// vehicle or variant child contributes none of its own.
// @retail 0x11ab60
bool unit_is_in_vehicle_seat(long vehicle_index, long label, long unit_index)
{
	bool result = false;
	if (vehicle_index != NONE && unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (object_try_get(vehicle_index, k_object_unit_mask))
		{
			short seat_count = 0;
			s_object_seat seats[k_unit_seat_search_limit];
			unit_collect_seats(vehicle_index, seats, &seat_count, k_unit_seat_search_limit);
			for (long i = 0; i < seat_count; i++)
			{
				if ((label == NONE || label == seats[i].definition->label) &&
					unit->parent_index == seats[i].object_index && unit->parent_seat_index == seats[i].seat_index)
				{
					result = true;
					goto done;
				}
			}
		}
	}
done:
	return result;
}

// Returns true if any listed unit occupies a seat with the given label on the vehicle or its
// variant children. NONE matches any seat label. The search has the limits of unit_is_in_vehicle_seat.
// @retail 0x11ac30
bool vehicle_seat_has_unit_from_list(long vehicle_index, long label, long list_index)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[k_unit_seat_search_limit];
		long count = object_get_seats(vehicle_index, seats, k_unit_seat_search_limit);
		for (long i = 0; i < count; i++)
		{
			long seat_index = seats[i].seat_index;
			long object_index = seats[i].object_index;
			if (label == NONE || label == seats[i].definition->label)
			{
				// Find this seat's occupant before searching the script list.
				s_scripted_unit_iterator iterator;
				unit_iterator_new(&iterator);
				while (unit_iterator_next(&iterator))
				{
					if (iterator.unit->parent_index == object_index && iterator.unit->parent_seat_index == seat_index)
					{
						long reference_index;
						long list_object_index = object_list_begin_walk(list_index, &reference_index);
						while (list_object_index != NONE && iterator.iterator.object_index != list_object_index)
							list_object_index = object_list_advance_reference_inlined(&reference_index);
						if (iterator.iterator.object_index == list_object_index)
							result = true;
						break;
					}
				}
			}
		}
	}
	return result;
}

/* Requests entry into the vehicle's first free, compatible seat with the given nonzero label. The seats of
   variant children are not tried. unit_is_seat_compatible decides whether the unit fits.
   A living rider first requests immediate exit, even if no new seat fits. A unit that still has a parent
   after that requests no entry. If the entry request fails, the unit tries no other seat. */
// @retail 0x11ade0
void unit_enter_seat_with_label(long unit_index, long vehicle_index, long label)
{
	if (unit_index != NONE && vehicle_index != NONE && label)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (!TEST_FIELD_BIT(unit->body_depleted))
		{
			if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
				unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
			if (unit->parent_index == NONE)
			{
				s_unit_definition *definition = scripted_unit_get_definition(UNIT_RECORD_AT(vehicle_index));
				for (long seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
				{
					if (label == ((s_unit_seat_definition *)definition->unit.seats.address)[seat_index].label &&
						unit_seat_find_seated_child(vehicle_index, seat_index) == NONE &&
						unit_is_seat_compatible(unit_index, vehicle_index, seat_index))
					{
						s_unit_request request;
						request.type = _unit_request_vehicle_entry;
						request.vehicle_entry.object_index = vehicle_index;
						request.vehicle_entry.seat_index = seat_index;
						request.vehicle_entry.skips_entry_animation = false;
						request.vehicle_entry.forces_seat_entry = false;
						unit_request_dispatch(unit_index, &request);
						break;
					}
				}
			}
		}
	}
}

// Requests that the rider board the target seat specified by its current seat. Boarding tries to dislodge
// the occupant of that seat. The given nonzero label only needs to exist somewhere on the vehicle.
// @retail 0x11af10
void unit_board_seat_of_current_vehicle(long unit_index, long label)
{
	if (label)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (unit->parent_index != NONE)
		{
			s_unit_record *parent = UNIT_RECORD_AT(unit->parent_index);
			if (parent->object_type == _object_kind_vehicle)
			{
				s_unit_definition *definition = scripted_unit_get_definition(parent);
				for (long seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
				{
					if (label == ((s_unit_seat_definition *)definition->unit.seats.address)[seat_index].label)
					{
						unit_request_by_type(unit_index, _unit_request_vehicle_board);
						break;
					}
				}
			}
		}
	}
}

// Requests a normal or hurried exit, or ejection with or without death.
// Neither ejection mode initializes eject_immediately. If that byte is nonzero,
// the handler finishes the ejection using the previously stored death request.
// @retail 0x11af90
void unit_leave_seat_by_mode(long unit_index, short mode)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_request request;
			if (mode == _seat_exit_normal)
			{
				unit_request_by_type(unit_index, _unit_request_vehicle_exit);
			}
			else if (mode == _seat_exit_eject)
			{
				request.type = _unit_request_vehicle_ejection;
				request.vehicle_ejection.request_death = false;
				unit_request_dispatch(unit_index, &request);
			}
			else if (mode == _seat_exit_eject_and_kill)
			{
				request.type = _unit_request_vehicle_ejection;
				request.vehicle_ejection.request_death = true;
				unit_request_dispatch(unit_index, &request);
			}
			else if (mode == _seat_exit_hurried)
			{
				request.type = _unit_request_vehicle_exit;
				request.dismount.hurried = true;
				unit_request_dispatch(unit_index, &request);
			}
		}
	}
}

/* Asks the listed units to take free seats of the vehicle and its variant children and returns the number accepted.
   Each unit tries the compatible seats in turn until one accepts it. A rider with a parent requests immediate
   exit before each attempt. A dead vehicle takes nobody, even on its variant children.
   filter_range selects the scenario's seat filters (see unit_seat_is_allowed). They apply to the first
   k_unit_seat_search_limit seats found. */
// @retail 0x11b0c0
short vehicle_load_units_from_list(long vehicle_index, long filter_range, long list_index)
{
	long result = 0;
	if (vehicle_index != NONE && !TEST_FIELD_BIT(UNIT_RECORD_AT(vehicle_index)->body_depleted))
	{
		// Collect the empty seats once for the whole list.
		s_object_seat seats[k_unit_seat_search_limit];
		long seat_count = unit_collect_filtered_seats(vehicle_index, filter_range, _seat_filter_any_controls,
			_seat_filter_empty, seats, k_unit_seat_search_limit);
		if (seat_count > 0)
		{
			long reference_index;
			// The pragmas prevent inlining of object_list_begin_walk to match the original's code.
#pragma inline_depth(0)
			long object_index = object_list_begin_walk(list_index, &reference_index);
#pragma inline_depth()

			// Give each rider the first compatible seat that accepts its entry request.
			while (object_index != NONE)
			{
				s_unit_record *unit = UNIT_RECORD_AT(object_index);
				if ((1 << unit->object_type) & k_object_unit_mask)
				{
					for (long i = 0; i < seat_count; i++)
					{
						s_object_seat *seat = &seats[i];
						if (seat->object_index != NONE &&
							unit_is_seat_compatible(object_index, seat->object_index, seat->seat_index))
						{
							s_unit_request request;
							if (unit->parent_index != NONE)
								unit_request_by_type(object_index, _unit_request_vehicle_exit_immediate);
							request.type = _unit_request_vehicle_entry;
							request.vehicle_entry.object_index = seat->object_index;
							request.vehicle_entry.seat_index = seat->seat_index;
							request.vehicle_entry.skips_entry_animation = false;
							request.vehicle_entry.forces_seat_entry = false;
							if (unit_request_dispatch(object_index, &request))
							{
								// Reserve this seat so the next rider cannot take it.
								seat->object_index = NONE;
								result++;
								break;
							}
						}
					}
				}
				object_index = object_list_advance_reference_inlined(&reference_index);
			}
		}
	}
	return (short)result;
}

/* Requests normal exits from filtered seats on the vehicle and its variant children and returns
   the number of successful requests. The filters apply as in vehicle_load_units_from_list, but a dead
   vehicle's variant children still count. */
// @retail 0x11b2b0
short vehicle_unload_riders(long vehicle_index, long filter_range)
{
	short result = 0;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[k_unit_seat_search_limit];
		long seat_count = unit_collect_filtered_seats(vehicle_index, filter_range, _seat_filter_any_controls,
			_seat_filter_occupied, seats, k_unit_seat_search_limit);
		for (long i = 0; i < seat_count; i++)
		{
			s_object_seat *seat = &seats[i];
			if (seat->object_index != NONE)
			{
				long occupant = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
				if (occupant != NONE)
				{
					s_unit_request request;
					memset(&request, 0, sizeof(request));
					request.type = _unit_request_vehicle_exit;
					if (unit_request_dispatch(occupant, &request))
						result++;
				}
			}
		}
	}
	return result;
}

// Requests a melee strike from the unit of the first active local player, if that player has one.
// @retail 0x11b350
void local_player_force_melee(void)
{
	long local_player_index = first_user_with_a_player();
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		long unit_index = ((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask].unit_index;
		if (unit_index != NONE)
		{
			s_unit_request request;
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_melee;
			request.melee_animation.animation_variant = _script_melee_default_variant;
			unit_request_dispatch(unit_index, &request);
		}
	}
}

// Controls whether a stationary biped can play its turning animations.
// @retail 0x11b3e0
void biped_set_stationary_turn_disabled(long unit_index, bool disabled)
{
	if (unit_index != NONE)
	{
		dword *flags = &UNIT_RECORD_AT(unit_index)->state_flags;
		SET_FLAG(*flags, _unit_suppress_idle_turn_bit, disabled);
	}
}

// Controls whether players can enter the vehicle.
// @retail 0x11b420
void vehicle_set_player_entry_allowed(long unit_index, bool allowed)
{
	if (unit_index != NONE)
	{
		dword *flags = &UNIT_RECORD_AT(unit_index)->state_flags;
		SET_FLAG(*flags, _unit_block_player_entry_bit, !allowed);
	}
}

// Control whether units outside the players' team can hurt this unit in campaign.
// The attacker's gunner supplies the team if present. Damage without a unit owner skips the test.
// @retail 0x11b460
void unit_set_only_hurt_by_player_team(long unit_index, bool only_player_team)
{
	if (unit_index != NONE)
	{
		dword *flags = &UNIT_RECORD_AT(unit_index)->state_flags;
		SET_FLAG(*flags, _unit_only_hurt_by_player_team_bit, only_player_team);
	}
}

// The first word of s_unit_animation_control with the scripted playback bit named.
// Starting a clip sets several flags in one word. Ending it clears the active bit separately.
struct s_unit_scripted_playback_flags
{
	word : _script_playback_bit;
	word active : 1;
	word : 11;
};
CHECK_SIZE(s_unit_scripted_playback_flags, sizeof(word));

// The object flags with the always-active bit as a bit field, for unit_end_scripted_animation.
// An always active object stays active wherever the players are.
struct s_unit_object_flags_view
{
	byte unknown000[offsetof(s_object_common_datum, object_flags)];
	dword : _object_always_active_bit;
	dword is_always_active : 1;
	dword : 30;
};

// Starts a scripted base animation or overlay and returns true if playback starts. A failed start
// can still end the previous script. The unit is marked always active, so it keeps updating wherever
// the players are. With an attachment, the unit leaves its parent and starts at the origin.
// unit_adjust_root_matrix then places and turns it relative to the attached object while that exists.
// @retail 0x11b520
bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool interpolate,
	long attached_object_index, bool loop)
{
	bool result = false;

	if (unit_index != NONE && animation_graph_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		bool hold_last_pose = g_object_globals->holds_final_pose;
		if (unit_animation_play_from_graph(animation_graph_index, unit_index, animation_name, loop, hold_last_pose))
		{
			// This looks up the same unit again to match the original's code.
			s_unit_record *object = UNIT_RECORD_AT(unit_index);
			s_unit_animation_control *animation =
				(s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);
			/* Written this way to match the original's code. */
			if (!(bool)((*(dword volatile *)&object->object_flags >> _object_always_active_bit) & 1))
			{
				object->object_flags |= FLAG(_object_always_active_bit);
				object_wake_with_parents(unit_index);
				object_make_active(unit_index);
			}

			// The script decides whether to blend out of the previous pose.
			if (interpolate)
				object_blend_node_orientations(unit_index, k_action_blend_seconds);
			else
				object_cancel_pose_blend(unit_index);
			*(word *)animation |= (long)k_scripted_playback_flags;
			animation->attached_object_index = attached_object_index;
			if (attached_object_index != NONE)
			{
				// Relative motion starts without the old parent or physics transform.
				object_detach_by_type(unit_index);
				// The bit field reads _unit_physics_active_bit in the rigid body flags to match the original's code.
				if (TEST_FIELD_BIT(unit->physics_active))
					object_physics_remove_from_world(unit_index);
				object_set_position_and_axes(unit_index, g_real_math_origin3d, g_real_math_forward3d,
					g_real_math_up3d, NULL, false);
				object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
				object_wake_with_parents(unit_index);

				// Clear the flag that keeps the unit out of the world and add the unit to the map's clusters if needed.
				// The separate visibility flag stays unchanged.
				s_object_placement_flags_view *placed = object_placement_flags_get(unit_index);
				placed->is_removed_from_world = false;
				if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && g_object_globals->structure_loaded)
					object_add_to_clusters(unit_index, 0);
				object_make_active(unit_index);
			}
			object_set_physics_at_rest(unit_index, true);
			object_refresh_nodes_and_bounds(unit_index);
			result = true;
		}
	}

	return result;
}

/* Try to start the scripted animation on each unit in the list and return true if all starts succeed.
   The first failure makes the result false and prevents later units from starting. */
// @retail 0x11a9a0
bool unit_list_play_scripted_animation(long list_index, long animation_graph_index, long animation_name, bool interpolate)
{
	bool result = true;
	long reference_index;
	long object_index = object_list_begin_walk_inlined(list_index, &reference_index);

	while (object_index != NONE)
	{
		if (object_try_get(object_index, k_object_unit_mask))
			result = result && unit_start_scripted_animation(object_index, animation_graph_index,
				animation_name, interpolate, NONE, false);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}

	return result;
}

/* Start a scripted animation and return true if playback starts, even if the frame cannot be set.
   Then try to set the requested frame, counted at 30 frames per second, on the base channel.
   This applies even when the new animation is an overlay that plays on top of the base animation. */
// @retail 0x11b4a0
bool unit_start_scripted_animation_at_frame(long unit_index, long animation_graph_index, long animation_name,
	bool interpolate, short frame)
{
	bool result = false;

	if (unit_start_scripted_animation(unit_index, animation_graph_index, animation_name, interpolate, NONE, false))
	{
		real seconds = (real)frame * k_script_frame_seconds;
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		s_animation_state *animation = UNIT_ANIMATION_STATE(unit);
		bool valid = animation->graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].animation_id.index != NONE;
		if (valid)
			animation->channels[_animation_channel_base].set_frame_position(seconds * k_animation_frames_per_second);
		result = true;
	}

	return result;
}

// The rigid body flags with the bit that keeps an object out of the physics world when it detaches from its parent.
struct s_unit_placement_flags_view
{
	byte unknown000[offsetof(s_object_common_datum, rigid_body_flags)];
	word : 7;
	word skips_physics_on_detach : 1;
};

/* Look up an object by index through the same unit record view as UNIT_RECORD_AT.
   The weapon lookups below use only definition_index, which all objects share. */
inline s_unit_record *scripted_unit_get(long object_index)
{
	return ((s_unit_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].unit;
}

// Ends scripted playback, tries to restore the model's animation graph and requests idle. mode_name is the
// mode (the stance or seat) for idle, and _string_id_current selects _animation_mode_after_script.
// A unit that played a base clip relative to an object returns to physics where the clip left it. It does not
// if g_object_globals->holds_final_pose was set when the clip started or if the unit has a parent by now.
// The always-active flag is cleared even if it was set before playback.
// @retail 0x11b710
void unit_end_scripted_animation(long unit_index, long mode_name)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = scripted_unit_get(unit_index);
		// A separate unit lookup supplies the physics flag cleared on release to match the original's code.
		s_unit_placement_flags_view *object = (s_unit_placement_flags_view *)scripted_unit_get(unit_index);
		s_unit_animation_control *animation =
			(s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);
		if (TEST_FIELD_BIT(((s_unit_scripted_playback_flags *)animation)->active))
		{
			// Save the attachment before releasing the script's control of this unit.
			long attached_object_index = animation->attached_object_index;
			bool releases_on_end = TEST_FIELD_BIT(animation->releases_on_end);
			((s_unit_scripted_playback_flags *)animation)->active = false;
			animation->releases_on_end = false;
			animation->attached_object_index = NONE;

			// Release the unit from being kept active and return to its own animation graph.
			s_unit_object_flags_view *flags = (s_unit_object_flags_view *)scripted_unit_get(unit_index);
			if (TEST_FIELD_BIT(flags->is_always_active))
				((s_unit_object_flags_view *)scripted_unit_get(unit_index))->is_always_active = false;
			unit_animation_restore_model_graph(unit_index);
			if (mode_name == _string_id_current)
				mode_name = _animation_mode_after_script;

			// Request idle with the primary weapon's class and type. Dual wielding uses _animation_dual_weapon_class.
			// An empty hand passes _string_id_current for both, which stands for the names in use or, if the graph
			// change cleared them, for the defaults.
			bool dual_wielding = unit_is_dual_wielding(unit_index);
			long weapon_class = _string_id_current;
			long weapon_type = _string_id_current;
			if (unit->primary_weapon_slot != NONE)
			{
				long weapon_index = unit->weapon_object_indices[unit->primary_weapon_slot];
				if (weapon_index != NONE)
				{
					s_weapon_definition const *definition =
						(s_weapon_definition const *)g_tag_instances[scripted_unit_get(weapon_index)->definition_index & k_tag_index_mask].bytes;
					weapon_class = dual_wielding ? _animation_dual_weapon_class : definition->animation_weapon_class;
					weapon_type = definition->animation_weapon_type;
				}
			}
			s_animation_state *animation_state = UNIT_ANIMATION_STATE(unit);
			// Only the low byte changes when the unit resumes normal playback.
			*(byte *)&animation_state->flags &= ~(long)k_animation_state_is_frozen_flag;
			unit_animation_base_change(unit_index, mode_name, weapon_class, weapon_type, _animation_idle, 0.0f, true,
				k_animation_set_tries_default_set_flag);

			// Request the other hand's weapon animation after the base pose. The graph may not accept it.
			if (unit->secondary_weapon_slot != NONE)
			{
				long weapon_index = unit->weapon_object_indices[unit->secondary_weapon_slot];
				if (weapon_index != NONE)
				{
					s_weapon_definition const *definition =
						(s_weapon_definition const *)g_tag_instances[scripted_unit_get(weapon_index)->definition_index & k_tag_index_mask].bytes;
					long secondary_weapon_class = dual_wielding ? _animation_dual_weapon_class : definition->animation_weapon_class;
					unit_animation_set_weapon(unit_index, definition->animation_weapon_type, secondary_weapon_class, false);
				}
			}

			// Remove the root node's original position and orientation in the model from its
			// current position and orientation in the world. This gives the unit's world transform.
			if (releases_on_end && attached_object_index != NONE)
			{
				transform4x3f matrix;
				object_cancel_pose_blend(unit_index);
				s_render_model_tag_view *model = (s_render_model_tag_view *)model_get_render_model(
					((s_object_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes)->model_tag_index);
				matrix4x3_concatenate(object_node_transform(unit_index, k_script_root_node),
					&model->nodes[k_script_root_node].inverse, &matrix);
				object->skips_physics_on_detach = false;
				if (unit->parent_index == NONE)
				{
					object_set_position_and_axes(unit_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
					object_change_velocities_and_wake(unit_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
					object_physics_add_to_world(unit_index);
				}
			}
		}
	}
}

// Returns the seconds from the current frame to the end of the scripted base clip at 30 frames per second,
// or zero without one. Playback speed, freezing and looping do not count.
// @retail 0x11b6b0
real unit_scripted_animation_get_time_left(long unit_index)
{
	real result = 0.0f;
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		s_animation_state *animation = UNIT_ANIMATION_STATE(unit);
		if (animation->graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].animation_id.index != NONE &&
			animation->current_set == _animation_scripted)
		{
			real duration;
			real elapsed = unit_animation_get_elapsed_time(unit_index, &duration);
			result = duration - elapsed;
		}
	}
	return result;
}

// Returns true if the base channel holds a clip of _animation_scripted, the set that scripted playback uses,
// even when it is frozen. An overlay alone does not count.
// @retail 0x11b930
bool unit_has_scripted_base_animation(long unit_index)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		s_animation_state *animation = UNIT_ANIMATION_STATE(unit);
		long current_set = NONE;
		if (animation->graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].graph_tag_index != NONE &&
			animation->channels[_animation_channel_base].animation_id.index != NONE)
			current_set = animation->current_set;
		result = current_set == _animation_scripted;
	}
	return result;
}
