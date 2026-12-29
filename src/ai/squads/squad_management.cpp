// @flags /O2 /Gr /arch:SSE
// The AI's squads and groups of squads. This file creates them from the scenario, spawns their actors and vehicles,
// keeps their members, wakes and suspends them, and gives them orders, which name the areas to fight in.
// Groups pass orders down and collect statistics from below.
// Start at squad_update_all and squad_spawn, the last two functions. Each tick, ai_run_tick calls
// squad_update_all if the AI is active and enabled and this machine is not a distributed client, one that leaves
// the AI to the host of a network game.
//
// Some functions here concern individual actors:
// - Actors without a squad wait on the unassigned list. actor_update_squad_reassignment looks for a new squad, as after
//   an actor leaves its vehicle.
// - squad_get_character_substitution_chance and squad_roll_character_substitution decide whether another character
//   spawns in place of the squad's own.
// - actor_on_projectile_impact and actor_has_obstructed_fire detect blocked fire.
// - actor_blend_dialogue_animation blends a gesture into the animation of a speaker or listener.
//
// The words used here:
// The scenario is the map's description of squads, their starting locations and their orders.
// A structure BSP is a part of the level, one of which is in memory at a time. It consists of clusters, regions roughly
// like rooms.
// A zone groups firing areas in one section of the level. Each area holds positions actors can fight from.
// A swarm is a single actor that controls many small creatures.
// A prop is a record of an object that an actor knows about, such as its target.
// A tag is a definition stored in the map, such as the settings for a character or vehicle.
// A pool index can include a salt in its high word to distinguish successive occupants of the same slot.

#include "object_kinds.h"
#include "string_handles.h"
#include "ai_team_sides.h"
#include "bit_vector.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "scenario_object_placement.h"
#include "projectile_datum.h"
#include "vehicle_tag_definition.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "slot_handler.h"
#include "globals.h"
#include "squads.h"
#include "actor_behavior_choice.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include "object_iterator.h"
#include "unit_requests.h"
#include "vector_magnitudes.h"
#include "data_iterator.h"
#include "props.h"
#include "layout_checks.h"

#include "squad_management.h"
#include "object_transforms.h"
#include "path_node_bindings.h"
#include "character_tag_accessors.h"
#include "record_pool.h"
#include "actor_props.h"
#include "unit_animation_layers.h"
#include "actor_state_and_controls.h"
#include "command_scripts.h"
#include "actor_unit_management.h"
#include "game_allegiances.h"
#include "player_hint_state.h"
#include "player_hints.h"
#include "simulation_entity_create.h"
#include "unit_seat_filters.h"
#include "unit_request_ticks.h"
#include "actor_behavior_target_search.h"
#include "firing_position_ownership.h"
#include "ai_object_iterators.h"
#include "actor_location_and_unit_state.h"
#include "structure_location.h"
#include "structure_point_cluster.h"
#include "dynamic_firing_points.h"
#include "ai_triggers_and_scenes.h"
#include "squad_group_transitions.h"
#include "ai_clumps.h"
#include "ai_dialogue_requests.h"
#include "x87_round.h"
#include "object_creation.h"
#include "simulation_objects.h"
#include "euler_vector_conversion.h"
#include "squad_actor_placement.h"
#include "squad_initialization.h"
#include "actor_lifecycle.h"
#include "actor_path_movement.h"
#include "game_loop.h"
#include "hs_scheduler.h"
#include "hud_messages.h"
#include "object_placement_data.h"
#include "object_queries.h"
#include "path_point_positions.h"
#include "tag_links.h"
#include "port_differences.h"

enum
{
	k_maximum_squads = 335,
	k_dialogue_channel_count = 13, // the channels that unit_animation_channel_blend_set accepts
	k_short_impact_limit = 6, // Fire is obstructed while s_actor_view::short_impact_count is above this.
	k_short_impact_recovery = 2, // A shot that goes far enough or hits the target takes up to this much off the count.
	k_squad_reassignment_retry_seconds = 3,
	k_squad_area_visibility_seconds = 20, // how long an area in a visible cluster can wake an idle squad
	k_squad_group_update_offset_ticks = 10
};

enum
{
	// s_squad_placement_definition::flags
	k_squad_start_blind_flag = 0x100,
	k_squad_start_deaf_flag = 0x200,
	k_squad_spawn_at_start_bit = 12,
	k_squad_block_player_entry_flag = 0x2000,

	// s_vehicle_record::state_flags
	// The squad flag above sets _unit_block_player_entry_bit on the vehicle.
	k_vehicle_block_player_entry_flag = 1 << _unit_block_player_entry_bit,

	// s_squad_starting_location::flags
	k_preferred_location_flag = 8,

	// The spawn priority of a preferred location. The others have the number of their seat mode.
	k_preferred_location_priority = 100,

	// Number of 32-bit words in each mask of starting locations.
	k_squad_placement_mask_words = 1,

	// s_squad_placement_definition::substitution_mode. Any other value uses the default chances.
	k_substitution_chance_one = 1,
	k_substitution_chance_two = 2,
	k_substitution_disabled = 3,
	k_substitution_if_chance_positive = 4
};

enum
{
	// s_scenario_order::flags
	k_order_protected_flag = 1,
	k_order_keep_awake_bit = 1,

	// s_order_area_switch and its conditions
	k_order_any_trigger = 0,
	k_order_trigger_inverted_flag = 1,

	// the flags of squad_begin_area_search, one bit per area type. The types use bits 0 to 2 and none uses bit 3.
	k_all_area_types = 15,

	// s_firing_area::flags
	k_vehicle_area_flag = 1
};

#define k_short_impact_margin 0.5f // World units.
#define k_dialogue_blend_seconds 0.5f
#define k_area_distance_limit 3.402823466e+38F // The largest real, for no area found.
#define k_squad_search_distance 15.0f // World units.
#define k_other_team_distance_weight 1.333f // Squads of another team count as farther away.
#define k_reassignment_squad_weight 0.666f // The actor's saved return squad counts as nearer.
#define k_squad_area_refresh_seconds 2.0f
#define k_squad_suspension_delay_seconds 5.0f
#define k_unassigned_visibility_seconds 15.0f
#define k_squad_order_period_seconds 2.0f
#define k_squad_statistics_period_seconds 0.5f

// TABLE_ENTRY indexes the named scenario and pool arrays in bytes to match the original code.
// The field macros address members of orders, actors, starting locations, squads, groups and placements.
// These walks need byte addressing to keep the compiler's repeated loads.
// The type at each use gives the width and signedness of the access.
#define ORDER_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_scenario_order, field)))
#define ACTOR_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_actor_view, field)))
#define LOCATION_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_squad_starting_location, field)))
#define SQUAD_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_squad_datum, field)))
#define GROUP_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_squad_group_datum, field)))
#define PLACEMENT_FIELD(base, type, field) (*(type *)((byte *)(base) + offsetof(s_squad_placement_definition, field)))

// Returns the object index of the first vehicle in table order that matches this scenario placement, or NONE.
// @retail 0x201330
long squad_find_placed_vehicle(short placement_index)
{
	long result = NONE;
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	state.iterator.signature = k_object_iterator_signature;
	state.iterator.type_mask = k_object_vehicle_flag;
	state.iterator.flags = 0;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long index;
		if (scenario_find_placed_object(&((s_object_common_datum *)state.object)->placement_identifier, &index) &&
			index == placement_index)
		{
			result = state.iterator.object_index;
			break;
		}
	}
	return result;
}

// Gives the default team by character type (s_actor_creation_definition::type), or -1 for none. ai_team_sides.h names
// the teams.
// A squad uses it if its own team and that of its character's unit are zero. The creature's team counts only for a
// character without a unit. The two functions in actor_unit_management.cpp that create an actor use it if neither the
// scenario squad nor the unit has a team.
// Entries follow g_hs_actor_type_names in hs_evaluation.cpp.
extern __declspec(align(8)) short const g_actor_default_team_table[k_character_default_team_count] =
{
	k_ai_covenant_team, // elite
	k_ai_prophet_team,  // jackal
	k_ai_covenant_team, // grunt
	k_ai_covenant_team, // hunter
	k_ai_covenant_team, // engineer
	k_ai_covenant_team, // assassin
	k_ai_player_team,   // player
	k_ai_human_team,    // marine
	k_ai_human_team,    // crew
	k_ai_flood_team,    // combat_form
	k_ai_flood_team,    // infection_form
	k_ai_flood_team,    // carrier_form
	k_ai_sentinel_team, // monitor
	k_ai_sentinel_team, // sentinel
	NONE,               // none
	k_ai_covenant_team, // mounted_weapon
	k_ai_prophet_team,  // brute
	k_ai_prophet_team,  // prophet
	k_ai_prophet_team,  // bugger
	k_ai_flood_team,    // juggernaut
};

// Allocates a squad from its scenario definition. A squad with team zero takes the team of its character's unit
// or, for a character without a unit, of its creature. If that is zero too, it takes the character type's default.
// If the team is still zero, a missing character or settings or an out-of-range type leaves it zero.
// The type named none supplies NONE, stored as 255 in the team byte.
// @retail 0x200c20
void squad_create_from_definition(s_squad_placement_definition const *definition)
{
	long index = record_pool_allocate(g_squads);
	s_squad_datum *squad = squad_get(index);
	squad->flags = 0;
	if (definition->flags & k_squad_start_blind_flag)
		squad->is_blind = true;
	else
		squad->is_blind = false;
	if (definition->flags & k_squad_start_deaf_flag)
		squad->is_deaf = true;
	else
		squad->is_deaf = false;
	squad->first_actor_index = NONE;
	squad->first_vehicle_index = NONE;
	squad->activation_time = NONE;
	squad->inactive_ticks = 0;
	squad->maximum_alertness = 0;
	squad->order_index = NONE;
	squad->pending_order_index = NONE;
	squad->order_delay_ticks = NONE;
	squad->target_object_index = NONE;
	squad->order_start_time = NONE;
	squad->target_area_update_time = NONE;
	squad->spawn_count = 0;
	squad->uses_alternate_areas = 0;
	squad->parent_group_index = definition->parent;
	squad->next_squad_index = NONE;
	squad->bsp_index = NONE;
	memset(&SQUAD_FIELD(squad, dword, enabled_types), 0xff, sizeof(squad->enabled_types));
	SQUAD_FIELD(squad, byte, team_byte) = definition->team_byte;

	// Prefer the unit team, then the creature team if the character has no unit.
	if (!squad->team_byte)
	{
		short character_type_index = definition->character_type_index;
		s_loaded_scenario *scenario = g_scenario;
		if (character_type_index >= 0 && character_type_index < scenario->character_count)
		{
			s_tag_reference *character = &scenario->character_references[character_type_index];
			if (character->tag_index != NONE)
			{
				s_character_definition *character_definition = character_definition_get(character->tag_index);
				// The squad takes only the low byte of either tag's team short.
				long object_definition_index = character_definition->unit_definition_index;
				if (object_definition_index != NONE)
					squad->team_byte = g_tag_instances[object_definition_index & k_tag_index_mask].bytes[offsetof(s_unit_definition, unit.default_team)];
				else
				{
					object_definition_index = character_definition->creature_definition_index;
					if (object_definition_index != NONE)
						squad->team_byte = g_tag_instances[object_definition_index & k_tag_index_mask].bytes[offsetof(s_creature_definition, team)];
				}
				if (!squad->team_byte)
				{
					s_actor_creation_definition *properties = character_general_settings_get(character->tag_index);
					if (properties)
					{
						short type = properties->type;
						if (type >= 0 && type < k_character_default_team_count)
							squad->team_byte = (byte)g_actor_default_team_table[type];
					}
				}
			}
		}
	}
}

void squad_build_group_hierarchy(void);

// Empties both pools, creates the squads and groups that the scenario defines and links them into their
// hierarchy.
// @retail 0x200b30
void squad_load_scenario_definitions(void)
{
	s_loaded_scenario *scenario = g_scenario;
	g_squads->valid = true;
	record_pool_release_all(g_squads);
	g_squad_groups->valid = true;
	record_pool_release_all(g_squad_groups);
	for (short i = 0; i < scenario->squad_count; i++)
		squad_create_from_definition(&scenario->squads[i]);

	// Each group starts with its scenario parent but no child, squad or sibling links, order or counts.
	// squad_build_group_hierarchy clears those links again before it sets them.
	for (short i = 0; i < scenario->group_count; i++)
	{
		s_squad_tree_group_definition *definition = TABLE_ENTRY(s_squad_tree_group_definition, scenario->groups, i);
		long index = record_pool_allocate(g_squad_groups);
		s_squad_group_datum *group = squad_group_get(index);
		group->next_sibling_index = NONE;
		group->first_child_index = NONE;
		group->first_squad_index = NONE;
		group->order_index = NONE;
		group->unit_count = NONE;
		group->actor_count = NONE;
		group->in_combat = 0;
		group->initial_count = NONE;
		group->combatant_count = NONE;
		group->maximum_alertness = 0;
		group->orders_initialized = 0;
		group->parent_index = definition->parent;
		group->next_sibling_index = NONE;
	}
	squad_build_group_hierarchy();
}

/* The salt and flags of s_squad_datum with the active flag as a bit (k_squad_active_bit). */
struct s_squad_activity_flags
{
	short salt;
	word lower_flags : 7; // Blindness, deafness, combat and orders.
	word active : 1;
	word upper_flags : 8;
};

// Allocates the pools of the squads and squad groups and puts every behavior type in the default set.
// @retail 0x200930
void squad_storage_initialize(void)
{
	memset(&g_actor_behavior_default_types, 0xff, sizeof(g_actor_behavior_default_types));
	g_squads = data_new_inlined("squad", k_maximum_squads, sizeof(s_squad_datum), 0, g_game_state_allocator);
	g_squad_groups = data_new_inlined("squad group", k_maximum_squad_groups, sizeof(s_squad_group_datum), 0, g_game_state_allocator);
}

// Marks a group active if any squad or group below it is active, after doing the same for the groups below. It never
// clears the mark.
// @retail 0x202420
void __stdcall squad_group_propagate_activity(long group_index)
{
	// The group index stays on the stack across recursive calls to match the original's code.
	long const *group_reference = &group_index;
	s_squad_group_datum *group = squad_group_get(*group_reference);
	bool active = false;
	for (long child = group->first_child_index; child != NONE; )
	{
		squad_group_propagate_activity(child);
		s_squad_group_datum *child_group = squad_group_get(child);
		active |= child_group->active;
		child = child_group->next_sibling_index;
	}
	for (long index = group->first_squad_index; index != NONE; )
	{
		s_squad_datum *squad = squad_get(index);
		active |= (bool)((((dword)squad->signed_flags) >> k_squad_active_bit) & 1);
		index = squad->next_squad_index;
	}
	if (active && !group->active)
		squad_group_get(*group_reference)->active = true;
}

// A squad group as squad_group_aggregate_statistics reads it, with its links down and its totals.
// This second view of s_squad_group_datum preserves the recursive walk's loads to match the original's code.
struct s_squad_group_totals
{
	short salt;
	byte unknown02[2];
	long first_child_index;
	long first_squad_index;
	long next_sibling_index;
	byte parent_and_order_state[0x24 - 0x10]; // parent_index through orders_initialized in s_squad_group_datum
	short unit_count;
	short actor_count;
	byte in_combat;
	byte unknown29;
	short initial_count;
	short combatant_count;
	byte unknown2e[2];
	real average_vitality;
	short maximum_alertness;
	byte unknown36[2];
};

CHECK_SIZE(s_squad_group_totals, sizeof(s_squad_group_datum));
CHECK_OFFSET(s_squad_group_totals, in_combat, 0x28);
CHECK_OFFSET(s_squad_group_totals, maximum_alertness, 0x34);

// Adds up the units, actors and combatants of the group's squads and child groups, after doing the same for the groups
// below. Records whether any of these squads is in combat and their peak alertness.
// Average vitality counts a swarm as one actor and is zero without actors.
// @retail 0x202570
void __stdcall squad_group_aggregate_statistics(long group_index)
{
	s_squad_group_totals *group = (s_squad_group_totals *)squad_group_get(group_index);
	byte in_combat = 0;
	short unit_count = 0;
	short combatant_count = 0;
	group->maximum_alertness = 0;
	group->actor_count = 0;
	real weighted_sum = 0.0f;
	for (long child_index = group->first_child_index; child_index != NONE; )
	{
		squad_group_aggregate_statistics(child_index);
		s_squad_group_totals *child = (s_squad_group_totals *)squad_group_get(child_index);
		unit_count += child->unit_count;
		combatant_count += child->combatant_count;
		in_combat |= child->in_combat;
		if (child->maximum_alertness > group->maximum_alertness)
			group->maximum_alertness = child->maximum_alertness;
		group->actor_count += child->actor_count;
		if (child->actor_count > 0)
			weighted_sum += child->actor_count * child->average_vitality;
		child_index = child->next_sibling_index;
	}
	for (long squad_index = group->first_squad_index; squad_index != NONE; )
	{
		s_squad_datum *squad = squad_get(squad_index);
		unit_count += squad->unit_count;
		combatant_count += squad->combatant_count;
		in_combat |= (squad->signed_flags_low & k_squad_in_combat_flag) != 0;
		group->actor_count += squad->actor_count;
		if (squad->actor_count > 0)
			weighted_sum += squad->actor_count * squad->average_vitality;
		short maximum = SQUAD_FIELD(squad, signed char, maximum_alertness);
		if (maximum > group->maximum_alertness)
			group->maximum_alertness = maximum;
		squad_index = squad->next_squad_index;
	}
	group->average_vitality = group->actor_count > 0 ? weighted_sum / group->actor_count : 0.0f;

	// When combatants appear or return, store the previous unit count in initial_count, or the new count if there is
	// no previous one. This file only writes initial_count.
	if ((group->combatant_count == NONE || group->combatant_count == 0) && combatant_count > 0)
	{
		if (group->unit_count == NONE)
			group->initial_count = unit_count;
		else
			group->initial_count = group->unit_count;
	}
	group->unit_count = unit_count;
	group->combatant_count = combatant_count;
	group->in_combat = in_combat;
}

// A walk over all squad groups. It visits none while the AI is inactive.
struct s_group_datum_walk
{
	s_data_datum_iterator iterator;
	long group_index;
};

// Starts a walk over all squad groups. While the AI is inactive it leaves the walk alone.
static inline void group_datum_walk_new(s_group_datum_walk *walk)
{
	if (g_ai_shared_state->active)
	{
		walk->iterator.data = g_squad_groups;
		walk->iterator.index = NONE;
		walk->iterator.datum_index = NONE;
	}
}

/* Returns the next group or NULL at the end or if active is false.
   Pass the AI's activity state. If true, the walk must already be initialized. */
PRIVATE __forceinline s_squad_group_datum *group_datum_walk_next(s_group_datum_walk *walk, bool active)
{
	s_squad_group_datum *group = NULL;

	if (active)
	{
		if (data_datum_iterator_next_inlined(&walk->iterator))
			group = (s_squad_group_datum *)walk->iterator.datum;
		walk->group_index = walk->iterator.datum_index;
	}
	return group;
}

// Marks every group with an active squad or an active group below it. It never clears a mark, and does nothing while the
// AI is inactive.
// @retail 0x202370
void squad_update_group_activity(void)
{
	s_group_datum_walk groups;
	group_datum_walk_new(&groups);
	s_squad_group_datum *group;
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->parent_index == NONE)
			squad_group_propagate_activity(groups.group_index);
	}
}

// Updates the totals of every group, child groups first. Does nothing while the AI is inactive.
// @retail 0x2024c0
void squad_update_group_totals(void)
{
	s_group_datum_walk groups;
	group_datum_walk_new(&groups);
	s_squad_group_datum *group;
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->parent_index == NONE)
			squad_group_aggregate_statistics(groups.group_index);
	}
}

// Counts shots that fall short so actor_has_obstructed_fire can detect an obstacle.
// Only shots that are aimed straight (without aims_with_gravity) from a biped's current burst count, if the actor has
// not moved during the burst and still aims at a prop.
// A shot adds one if it ends at least half a unit short of the burst's aim distance, unless it hits the target or an
// object in the same tree of attached objects. The distance leaves out the step that hits. Any other of these shots
// subtracts two, down to zero.
// @retail 0x200240
void actor_on_projectile_impact(long projectile_index, long hit_object_index)
{
	s_projectile *projectile = (s_projectile *)OBJECT_DATUM_AT(projectile_index);
	s_projectile_definition *definition = (s_projectile_definition *)g_tag_instances[projectile->tag_index & k_tag_index_mask].bytes;
	if (!TEST_FIELD_BIT(definition->flag_bits.aims_with_gravity))
	{
		s_unit_record *shooter = (s_unit_record *)object_try_get(projectile->ignore_object_index, NONE);
		if (shooter && shooter->object_type == _object_kind_biped)
		{
			long actor_index = shooter->actor_index;
			if (actor_index != NONE)
			{
				byte *actor = g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view);
				if (!ACTOR_FIELD(actor, bool, has_moved_during_burst) &&
					ACTOR_FIELD(actor, long, burst_start_time) > 0 &&
					ACTOR_FIELD(actor, short, target_type) == k_actor_target_prop)
				{
					long target_prop_reference = ACTOR_FIELD(actor, long, target_prop_ref_index);
					if (target_prop_reference != NONE &&
						g_game_time_globals->game_time - ACTOR_FIELD(actor, long, burst_start_time) >= projectile->age_ticks)
					{
						long root;
						if (!(projectile->distance_traveled + k_short_impact_margin > ACTOR_FIELD(actor, real, burst_distance)) &&
							(!object_try_get(hit_object_index, NONE) ||
							(root = object_get_root(prop_node_get(target_prop_reference)->object_index), object_get_root(hit_object_index) != root)))
						{
							++ACTOR_FIELD(actor, short, short_impact_count);
						}
						else
						{
							ACTOR_FIELD(actor, short, short_impact_count) -= k_short_impact_recovery;
							if (ACTOR_FIELD(actor, short, short_impact_count) < 0)
								ACTOR_FIELD(actor, short, short_impact_count) = 0;
						}
					}
				}
			}
		}
	}
}

// Requests a half-second blend into one of 13 dialogue channels for a gesture that accompanies
// a spoken line and sets the actor's dialogue timer, even if the unit has no animation for the blend.
// Other channels do nothing.
// @retail 0x20d870
void actor_blend_dialogue_animation(long actor_index, short channel, short duration_ticks)
{
	s_actor_view *actor = actor_get(actor_index);
	if (channel >= 0 && channel < k_dialogue_channel_count)
	{
		unit_animation_channel_blend_set(actor->unit_index, channel, 1.0f, k_dialogue_blend_seconds);
		actor->dialogue_animation_ticks = duration_ticks;
	}
}

/* The start of s_squad_datum. squad_get_order_definition and squad_update_statistics read the order through this view to
   match the original's code. */
struct s_squad_order_view
{
	byte unknown00[0x2a];
	short order_index; /* The squad's order in the scenario, or NONE. */
};
CHECK_SIZE(s_squad_order_view, 0x2c);
CHECK_OFFSET(s_squad_order_view, order_index, offsetof(s_squad_datum, order_index));

// Starts a search for the areas in which a squad fights. squad_find_next_area then gives them one at a time.
// If the squad's order borrows the areas of another squad, that squad supplies them, and so on along the chain.
// The supplying squad's target areas come before everything else while it has a target. Without one the search uses the
// areas of its order or, without an order, its starting zone.
// Bit n of flags requests order areas of type n. A mode of k_vehicle_areas selects areas for vehicles,
// k_foot_and_vehicle_areas accepts both kinds and any other mode selects areas for troops on foot.
// The search is empty for a squad index of NONE. It is also empty, even with a target, if the supplying squad has no
// order and its starting zone is missing or has no areas.
// @retail 0x204ec0
void squad_begin_area_search(s_squad_area_search *iterator, short squad_index, short flags, short mode)
{
	s_squad_datum *squad;
	s_scenario_order *order;
	// Borrowed areas can lead through several squads.
	for (;;)
	{
		if (squad_index == NONE)
		{
			iterator->next = NONE;
			return;
		}
		squad = squad_get((word)squad_index);
		order = squad_get_order_definition((s_squad_order_view const *)squad);
		if (!order || !(order->low_flags & k_order_use_squad_areas_flag) || order->area_squad_index == NONE)
			break;
		squad_index = order->area_squad_index;
	}
	iterator->order = order;
	iterator->current = NONE;
	iterator->next = 0;
	iterator->squad_index = squad_index;
	if (order)
	{
		iterator->zone_index = NONE;
		// If the active list has no preferred areas (type 2) when requested, include default areas (type 0).
		if ((flags & k_area_type_preferred_flag) && !(flags & k_area_type_default_flag))
		{
			bool uses_alternate_areas = SQUAD_FIELD(squad, bool, uses_alternate_areas);
			long *count_slot;
			if (uses_alternate_areas)
				count_slot = &order->alternate_areas.count;
			else
				count_slot = &order->areas.count;
			bool found = false;
			for (short index = 0; index < *count_slot; index++)
			{
				s_order_area_selection *selection;
				if (!uses_alternate_areas)
					selection = &order->areas.entries[index];
				else
					selection = &order->alternate_areas.entries[index];
				if (selection->type == _area_type_preferred)
				{
					found = true;
					break;
				}
			}
			if (!found)
				flags |= k_area_type_default_flag;
		}
	}
	else
	{
		// An empty starting zone ends the search immediately.
		s_loaded_scenario *scenario = g_scenario;
		s_squad_placement_definition *squad_placement = &scenario->squads[(word)squad_index];
		iterator->zone_index = squad_placement->starting_zone;
		if (squad_placement->starting_zone == NONE)
			iterator->next = NONE;
		else
		{
			s_scenario_firing_zone *zone = &scenario->candidate_zones[(word)iterator->zone_index];
			if (zone->area_count > 0)
				iterator->next = 0;
			else
				iterator->next = NONE;
		}
	}
	// The search defaults to areas for troops on foot.
	iterator->flags = flags;
	iterator->unused_search_flag = false;
	iterator->uses_vehicle_areas = false;
	iterator->ignores_vehicle_filter = false;
	if (mode == k_foot_and_vehicle_areas)
		iterator->ignores_vehicle_filter = true;
	else if (mode == k_vehicle_areas)
		iterator->uses_vehicle_areas = true;
}

/* A vehicle that can let out an actor, as squad_can_spawn_from_vehicle reads it (s_unit_record). body_depleted marks a
   destroyed one. actions_offset leads to its s_squad_spawn_actions. */
struct s_squad_spawn_vehicle
{
	byte unknown000[0x10a];
	word lower_vitality_flags : 2;
	word body_depleted : 1;
	word upper_vitality_flags : 13;
	byte unknown10c[0x346 - 0x10c];
	short actions_offset;
};
CHECK_OFFSET(s_squad_spawn_vehicle, actions_offset, offsetof(s_unit_record, actions_offset));

/* Its entry in g_object_headers. */
struct s_squad_spawn_vehicle_header
{
	byte unknown00[8];
	s_squad_spawn_vehicle *object;
};

/* The object header as read by the squad's vehicle list. */
struct s_squad_vehicle_header
{
	byte unknown00[8];
	s_vehicle_record *object;
};

// Removes the vehicle from the squad's list and clears its squad index if found.
// @retail 0x201a50
void squad_unlink_vehicle_member(long squad_index, long object_index)
{
	long *link = &squad_get(squad_index)->first_vehicle_index;
	while (*link != NONE)
	{
		long vehicle_index = *link;
		s_vehicle_record *vehicle =
			((s_squad_vehicle_header *)g_object_headers->data)[vehicle_index & k_object_pool_index_mask].object;
		if (vehicle_index == object_index)
		{
			*link = vehicle->next_squad_vehicle_index;
			((s_squad_vehicle_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object->squad_index = NONE;
			break;
		}
		link = &vehicle->next_squad_vehicle_index;
	}
}

/* This view of s_unit_actions shows whether the vehicle has a pending squad spawn request.
   is_spawning is the k_unit_request_squad_spawn_flag bit in active[1].
   The request can end without spawning an actor. */
struct s_squad_spawn_actions
{
	byte flags_and_first_active_word[8];
	dword lower_request_bits : 18;
	dword is_spawning : 1;
	dword upper_request_bits : 13;
};

// Returns true if a member or an unassigned actor waiting to join the squad can activate
// in the loaded structure BSP, the part of the level in memory. squad_index is the squad's slot without its salt.
// While the AI is inactive, only the unassigned actors count.
// @retail 0x204390
bool squad_can_activate(long squad_index)
{
	bool result = false;
	s_squad_actor_iterator iterator;
	squad_actors_begin(&iterator, squad_index);
	while (squad_actors_next(&iterator))
	{
		if (actor_can_activate(iterator.actor_index))
		{
			result = true;
			goto done;
		}
	}
	for (long index = g_ai_shared_state->first_unassigned_actor_index; index != NONE; )
	{
		s_record_pool *actor_pool = g_actors;
		s_actor_datum *actor = &((s_actor_datum *)actor_pool->data)[index & k_record_pool_index_mask];
		long intended_squad = actor->intended_squad_index;
		if (intended_squad == squad_index && actor_can_activate(index))
		{
			result = true;
			goto done;
		}
		index = actor->next_actor_index;
	}
done:
	return result;
}

// Returns true if an obstacle seems to block the actor's fire: its firing line was blocked for more than one second's
// worth of ticks, or the count of shots falling short kept by actor_on_projectile_impact exceeds six.
// Only ticks on which the actor tests the line and finds it blocked count. A clear line resets them.
// @retail 0x2003a0
long actor_has_obstructed_fire(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	return actor->blocked_ticks > g_game_time_globals->ticks_per_second || actor->short_impact_count > k_short_impact_limit;
}

// Returns true if a vehicle can let out an actor: it is not destroyed and has no spawn request pending.
// @retail 0x2013c0
bool squad_can_spawn_from_vehicle(long object_index)
{
	bool result = true;
	s_squad_spawn_vehicle *vehicle = ((s_squad_spawn_vehicle_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	if (TEST_FIELD_BIT(vehicle->body_depleted) ||
		TEST_FIELD_BIT(((s_squad_spawn_actions *)((byte *)vehicle + vehicle->actions_offset))->is_spawning))
		result = false;
	return result;
}

/* Returns how early a starting location is used: the highest value first. Preferred locations get 100, the others the
   number of their seat mode. */
PRIVATE inline short placement_priority(s_squad_starting_location *location)
{
	return (LOCATION_FIELD(location, byte, flags) & k_preferred_location_flag) ?
		k_preferred_location_priority : LOCATION_FIELD(location, short, signed_vehicle_seat_mode);
}

/* Tests whether a starting location is in a set. */
static inline bool squad_is_placement_marked(dword const *bits, long index)
{
	return (bits[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask))) != 0;
}

/* Return the priority used to choose a starting location for a spawn.
   Preferred locations get 100. Other locations get their seat mode.
   This repeats placement_priority in another form to match the original's code. */
static inline short squad_get_placement_priority(s_squad_starting_location *location)
{
	if (LOCATION_FIELD(location, byte, flags) & k_preferred_location_flag)
		return k_preferred_location_priority;
	return LOCATION_FIELD(location, short, signed_vehicle_seat_mode);
}

// Picks a random unblocked starting location of the highest available priority and removes
// it from available. Refills available when no unblocked choices remain, unless all locations
// are blocked, in which case it returns NONE.
// @retail 0x2039d0
short squad_choose_spawn_placement(long squad_index, dword *available, dword const *blocked)
{
	short result = NONE;
	s_squad_placement_definition *definition;
	short highest_priority;
	short highest_priority_count;
	long index = squad_index & k_record_pool_index_mask;

	// Count ties at the highest priority. Refill only after exhausting the available locations.
	for (;;)
	{
		definition = &g_scenario->squads[index];
		highest_priority = NONE;
		highest_priority_count = 0;
		short available_count = 0;
		short blocked_count = 0;
		for (short i = 0; i < definition->count; i++)
		{
			if (squad_is_placement_marked(blocked, i))
				blocked_count++;
			else if (squad_is_placement_marked(available, i))
			{
				short priority = placement_priority(&definition->entries[i]);
				available_count++;
				if (priority > highest_priority)
				{
					highest_priority = priority;
					highest_priority_count = 1;
				}
				else if (priority == highest_priority)
					highest_priority_count++;
			}
		}
		if (blocked_count == definition->count)
			goto done;
		if (!available_count && definition->count > 0)
			memset(available, 0xff, ((definition->count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
		else
			break;
	}
	if (!highest_priority_count)
		goto done;

	// Break ties with one draw and remove the chosen location from the available set.
	short choice;
	if (highest_priority_count > 1)
	{
		// Keep the seed update and the draw separate for the compiler.
		g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * k_random_multiplier + k_random_increment;
		choice = (short)(((g_random_seeds->deterministic_seed >> k_random_result_shift) * highest_priority_count) >> (long)k_random_result_shift);
	}
	else
		choice = 0;
	short found = 0;
	for (short i = 0; i < definition->count; i++)
	{
		if (squad_is_placement_marked(available, i) && !squad_is_placement_marked(blocked, i) &&
			squad_get_placement_priority(&definition->entries[i]) == highest_priority)
		{
			if (found == choice)
			{
				available[i >> k_bit_vector_dword_shift] &= ~(1 << (i & k_bit_vector_dword_mask));
				result = i;
				goto done;
			}
			found++;
		}
	}
done:
	return result;
}

// Returns the next area's index within its zone and records the zone in the iterator,
// or returns NONE at the end. A squad with a target uses only its target areas. Without one it uses the areas of its
// order that have a requested type or, without an order, all areas of its starting zone.
// Whichever list it is, the search passes over areas for vehicles or for troops on foot unless it accepts both.
// @retail 0x205010
short squad_find_next_area(s_squad_area_search *iterator)
{
	short result = NONE;
	if (iterator->next != NONE)
	{
		s_squad_datum *squad = squad_get((word)iterator->squad_index);
		// A target area stores the zone in entry_index and the area within it in block_or_type.
		// Even a count of zero lets the search read the first slot. A negative count skips the list.
		if (squad->target_object_index != NONE)
		{
			if (SQUAD_FIELD(squad, signed char, target_area_count) >= 0)
			{
				while (iterator->next != NONE)
				{
					short zone_index = squad->target_areas[iterator->next].entry_index;
					short area_index = squad->target_areas[iterator->next].block_or_type;
					s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)zone_index];
					s_firing_area *area = &zone->areas[area_index];
					iterator->next++;
					if (iterator->next >= squad->target_area_count)
						iterator->next = NONE;
					if (iterator->ignores_vehicle_filter || (area->flags & k_vehicle_area_flag) == iterator->uses_vehicle_areas)
					{
						iterator->zone_index = zone_index;
						result = area_index;
						break;
					}
				}
			}
		}
		else
		{
			// Otherwise use the active list of the order, with its type filter.
			s_scenario_order *order = iterator->order;
			if (order)
			{
				long *count_slot;
				if (SQUAD_FIELD(squad, byte, uses_alternate_areas))
					count_slot = &order->alternate_areas.count;
				else
					count_slot = &order->areas.count;
				if (*count_slot > 0)
				{
					while (iterator->next != NONE)
					{
						s_order_area_selection *selection;
						if (!squad->uses_alternate_areas)
							selection = &order->areas.entries[iterator->next];
						else
							selection = &order->alternate_areas.entries[iterator->next];
						iterator->next++;
						if (iterator->next >= *count_slot)
							iterator->next = NONE;
						if (iterator->flags & (1 << selection->type))
						{
							short zone_index = selection->zone_index;
							s_loaded_scenario *scenario = g_scenario;
							if (zone_index >= 0 && zone_index < scenario->zone_count)
							{
								s_scenario_firing_zone *zone = &scenario->candidate_zones[(word)zone_index];
								short area_index = selection->entry_index;
								if (area_index >= 0 && area_index < zone->area_count)
								{
									s_firing_area *area = &zone->areas[area_index];
									if (iterator->ignores_vehicle_filter || (area->flags & k_vehicle_area_flag) == iterator->uses_vehicle_areas)
									{
										iterator->zone_index = zone_index;
										result = area_index;
										break;
									}
								}
							}
						}
					}
				}
			}
			else
			{
				// Without an order only the vehicle filter applies to areas in the starting zone.
				while (iterator->next != NONE)
				{
					s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)iterator->zone_index];
					short area_index = iterator->next;
					if (area_index < 0 || area_index >= zone->area_count)
					{
						iterator->next = NONE;
						result = NONE;
						break;
					}
					s_firing_area *area = &zone->areas[area_index];
					iterator->next++;
					zone = &g_scenario->candidate_zones[(word)iterator->zone_index];
					if (iterator->next >= zone->area_count)
						iterator->next = NONE;
					if (iterator->ignores_vehicle_filter || (area->flags & k_vehicle_area_flag) == iterator->uses_vehicle_areas)
					{
						result = area_index;
						break;
					}
				}
			}
		}
	}
	iterator->current = result;
	return result;
}

/* Returns index if it is that of a command script and the script name of the location or squad is not empty, otherwise
   NONE. The name is not compared, so it can be that of another script. */
PRIVATE __forceinline short squad_valid_command_script(s_loaded_scenario *scenario, short const &index, char const *name)
{
	if (index >= 0 && index < scenario->script_count)
	{
		char const *letter = name;
		unsigned long length = 0;
		while (length < sizeof(scenario->scripts[index].name) && *letter++)
			length++;
		if (length > 0 && scenario->scripts[index].type == _hs_script_command)
			return index;
	}
	return NONE;
}

// Tries to replace the actor's script queue with the first valid command script from
// the starting location or the squad. The old scripts can be lost even if allocation fails.
// @retail 0x201b70
void squad_start_placement_script(long squad_index, short location_index, long actor_index)
{
	s_squad_placement_definition *definition = &g_scenario->squads[squad_index & k_record_pool_index_mask];
	s_squad_starting_location *location = &definition->entries[location_index];
	short script_index = squad_valid_command_script(g_scenario, location->command_script_index, location->command_script_name);
	if (script_index == NONE)
		script_index = squad_valid_command_script(g_scenario, definition->command_script_index, definition->command_script_name);
	if (script_index != NONE)
		command_script_replace_queue(actor_index, script_index, NONE);
}

// Returns true if the starting location needs no placed vehicle or its vehicle is ready to let out an actor.
// An index outside the list also gives true. The caller checks the index before spawning.
// @retail 0x201400
bool squad_is_placement_available(long squad_index, short location_index)
{
	s_squad_placement_definition *definition = &g_scenario->squads[squad_index & k_record_pool_index_mask];
	bool result = true;
	if (location_index >= 0 && location_index < definition->count)
	{
		s_squad_starting_location *location = &definition->entries[location_index];
		if (location->placement_index != NONE)
		{
			long object_index = squad_find_placed_vehicle(location->placement_index);
			if (object_index != NONE)
				result = squad_can_spawn_from_vehicle(object_index);
			else
				result = false;
		}
	}
	return result;
}

// Marks the starting locations whose placed vehicle is missing or cannot let out an actor.
// @retail 0x201460
void squad_mark_unavailable_placements(long squad_index, dword *unavailable)
{
	s_squad_placement_definition *definition = &g_scenario->squads[squad_index & k_record_pool_index_mask];
	for (short i = 0; i < definition->count; i++)
	{
		s_squad_starting_location *location = &definition->entries[i];
		if (location->placement_index != NONE)
		{
			long object_index = squad_find_placed_vehicle(location->placement_index);
			if (object_index == NONE || !squad_can_spawn_from_vehicle(object_index))
				unavailable[i >> k_bit_vector_dword_shift] |= 1 << (i & k_bit_vector_dword_mask);
		}
	}
}

// Returns true if every member has reached its firing position. Reaching cover can also set the flag tested here.
// An empty squad or inactive AI gives true.
// @retail 0x203240
bool squad_is_in_position(long squad_index)
{
	bool result = true;
	s_squad_actor_iterator iterator;
	squad_actors_begin(&iterator, squad_index);
	s_actor_datum *actor;
	while (result && (actor = squad_actors_next(&iterator)) != NULL)
		// The test reads the flag as a bool. The squad iterator exposes it as a byte.
		result &= ((s_actor_view *)actor)->has_reached_firing_position;
	return result;
}

// Returns true if every squad member rides a vehicle or is itself a vehicle.
// An empty squad or inactive AI gives true.
// @retail 0x2032b0
bool squad_is_fully_mounted(long squad_index)
{
	bool result = true;
	s_squad_actor_iterator iterator;
	squad_actors_begin(&iterator, squad_index);
	s_actor_datum *actor;
	while (result && (actor = squad_actors_next(&iterator)) != NULL)
		result &= actor->vehicle_index != NONE;
	return result;
}

// Returns the squad's order in the scenario, or NULL without one.
// @retail 0x203330
s_scenario_order *squad_get_order_definition(s_squad_order_view const *squad)
{
	if (squad->order_index != NONE)
		return TABLE_ENTRY(s_scenario_order, g_scenario->orders, squad->order_index);
	return NULL;
}

// Removes the actor from its squad, if it has one, and marks the squad for a recount.
// The actor must be on that squad's list. keep_count preserves the actor count. Does nothing while the AI is inactive.
// @retail 0x203ed0
void squad_remove_actor(long actor_index, bool keep_count)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		if (actor->squad_index != NONE)
		{
			s_squad_datum *squad = squad_get(actor->squad_index);
			long *link = &squad->first_actor_index;
			long current = *link;
			while (current != actor_index)
			{
				link = &actor_datum_get(current)->next_actor_index;
				current = *link;
			}
			*link = actor->next_actor_index;
			if (!keep_count)
				squad->actor_count--;
			actor->next_actor_index = NONE;
			actor->squad_index = NONE;
			// The flag lies in the upper byte.
			squad->flags_high |= k_squad_update_statistics_flag >> CHAR_BIT;
		}
	}
}

// Puts the actor on the unassigned list, records now as the last time it was in a visible cluster and releases its
// claims on firing positions. Does nothing while the AI is inactive.
// @retail 0x203f60
void actor_add_to_unassigned_list(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		actor->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		g_ai_shared_state->first_unassigned_actor_index = actor_index;
		actor->is_unassigned = true;
		((s_actor_view *)actor)->last_active_cluster_time = g_game_time_globals->game_time;
		actor_release_position_claims(actor_index, false);
	}
}

// Returns true if a member can activate and its unit or a swarm creature has its root object
// in a marked cluster. Each bit represents a cluster, a region of the level roughly like a room.
// Different swarm creatures can pass the activation and location tests.
// @retail 0x202310
bool __stdcall squad_has_actor_in_clusters(long squad_index, dword const *clusters, long cluster_count)
{
	// The unused cluster count stays on the stack to match the original's code.
	long const *cluster_count_reference = &cluster_count;
	(void)cluster_count_reference;
	bool result = false;
	long actor_index = squad_get(squad_index)->first_actor_index;
	while (actor_index != NONE)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		result = actor_is_in_active_clusters(actor_index, clusters);
		if (result)
			break;
		actor_index = actor->next_actor_index;
	}
	return result;
}

// Takes the actor off the unassigned list, on which it must be, and clears its flag for scripts.
// Does nothing while the AI is inactive.
// @retail 0x203fb0
void actor_remove_from_unassigned_list(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long *link = &g_ai_shared_state->first_unassigned_actor_index;
		long current = *link;
		while (current != actor_index)
		{
			link = &actor_datum_get(current)->next_actor_index;
			current = *link;
		}
		*link = actor->next_actor_index;
		actor->is_unassigned = false;
		actor->next_actor_index = NONE;
		actor->unassigned_actor_flag = false;
	}
}

void squad_group_append_squad(long group_index, long squad_index);

// Links the groups and squads into trees by the parents that the scenario gives them. The children of a group follow
// one another in scenario order.
// @retail 0x2009d0
void squad_build_group_hierarchy(void)
{
	s_loaded_scenario *scenario = g_scenario;
	s_record_pool *groups = g_squad_groups;
	s_record_pool *squads = g_squads;
	short i;
	for (i = 0; i < scenario->group_count; i++)
	{
		s_squad_group_datum *group = &((s_squad_group_datum *)groups->data)[(word)i];
		group->first_child_index = NONE;
		group->first_squad_index = NONE;
		group->next_sibling_index = NONE;
		group->parent_index = scenario->groups[(word)i].parent;
	}
	for (i = 0; i < scenario->squad_count; i++)
	{
		s_squad_datum *squad = (&((s_squad_datum *)squads->data)[(word)i]);
		squad->next_squad_index = NONE;
		squad->parent_group_index = scenario->squads[(word)i].parent;
	}
	for (i = 0; i < scenario->group_count; i++)
	{
		s_squad_group_datum *group = &((s_squad_group_datum *)groups->data)[(word)i];
		if (group->parent_index != NONE)
		{
			// The unused lookup stands so that the compiler retains the parent access.
			s_squad_group_datum *unused_parent_lookup = squad_group_get(group->parent_index);
			s_squad_group_datum *parent = squad_group_get(group->parent_index);
			long child = parent->first_child_index;
			if (child == NONE)
				parent->first_child_index = i;
			else
			{
				s_squad_group_datum *last;
				do
				{
					last = &((s_squad_group_datum *)groups->data)[child & k_record_pool_index_mask];
					child = last->next_sibling_index;
				} while (child != NONE);
				last->next_sibling_index = i;
			}
		}
	}
	for (i = 0; i < scenario->squad_count; i++)
	{
		s_squad_datum *squad = squad_get(i);
		if (squad->parent_group_index != NONE)
		{
			// The unused lookup stands so that the compiler retains the parent access.
			s_squad_group_datum *unused_group_lookup = squad_group_get(squad->parent_group_index);
			#pragma inline_depth(0)
			squad_group_append_squad(squad->parent_group_index, i);
			#pragma inline_depth()
		}
	}
}

// Adds a squad at the end of the list of a squad group.
// @retail 0x205280
void squad_group_append_squad(long group_index, long squad_index)
{
	s_squad_group_datum *group = squad_group_get(group_index);
	long index = group->first_squad_index;
	if (index == NONE)
	{
		group->first_squad_index = squad_index;
	}
	else
	{
		s_squad_datum *squad;
		do
		{
			squad = squad_get(index);
			index = squad->next_squad_index;
		} while (index != NONE);
		squad->next_squad_index = (short)squad_index;
	}
}

// Returns true if the squad belongs to the group or to a group below it. group_index is a slot without its salt.
// @retail 0x2052d0
bool squad_is_in_group(long squad_index, long group_index)
{
	bool result = false;
	long index = squad_get(squad_index)->parent_group_index;
	while (index != NONE)
	{
		if (index == group_index)
		{
			result = true;
			break;
		}
		index = squad_group_get(index)->parent_index;
	}
	return result;
}

/* Returns the next squad or NULL at the end or while the AI is inactive.
   Leaves the iterator's squad_index alone, and the whole iterator while the AI is inactive. */
PRIVATE __forceinline s_squad_datum *next_squad_record(s_squad_pool_iterator *iterator)
{
	s_squad_datum *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *records = iterator->records.data;
		long index = data_next_absolute_index_inlined(records, iterator->records.index + 1);
		if (index != NONE)
		{
			result = (s_squad_datum *)(records->data + records->size * index);
			iterator->records.index = index;
		}
		iterator->squad = result;
	}
	return result;
}

// Clears the target of each squad tracking the deleted object. Does nothing while the AI is inactive.
// @retail 0x205320
void __stdcall squad_on_object_deleted(long object_index)
{
	// The object index stays on the stack during the squad walk to match the original's code.
	long const *object_reference = &object_index;
	s_squad_pool_iterator iterator;
	if (g_ai_shared_state->active)
	{
		iterator.records.data = g_squads;
		iterator.records.index = NONE;
	}
	s_squad_datum *squad;
	while ((squad = next_squad_record(&iterator)) != NULL)
	{
		if (SQUAD_FIELD(squad, long, target_object_index) == *object_reference)
			squad->target_object_index = NONE;
	}
}

// Moves the vehicle to the head of the given squad's list or unlinks it for NONE.
// If the index lacks a salt in its high word, the vehicle takes it from the squad's record.
// @retail 0x201ad0
void squad_assign_vehicle(long squad_index, long object_index)
{
	s_vehicle_record *vehicle = (s_vehicle_record *)object_get(object_index);
	if (vehicle->squad_index != NONE)
		squad_unlink_vehicle_member(vehicle->squad_index, object_index);
	if (squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(squad_index);
		((s_vehicle_record *)object_get(object_index))->next_squad_vehicle_index = squad_get(squad_index)->first_vehicle_index;
		squad->first_vehicle_index = object_index;
		if (!(squad_index & k_squad_identifier_mask))
			vehicle->squad_index = (squad->salt << k_record_pool_salt_shift) | squad_index;
		else
			vehicle->squad_index = squad_index;
	}
}

/* Clears the name of the location and moves the position to the origin. */
PRIVATE __forceinline void reset_actor_position(s_actor_spawn_placement *state)
{
	state->location_name = _string_id_none;
	state->position = *g_real_math_origin3d;
}

// Starts with an empty placement at the origin.
// @retail 0x200e60
s_actor_spawn_placement::s_actor_spawn_placement() : location_name(_string_id_none)
{
	// The constructor uses a separate pointer and clears volatile location_name twice to match the original's code.
	s_actor_spawn_placement *state = this;
	reset_actor_position(state);
	state->binding_index = NONE;
	state->yaw = 0.0f;
	state->pitch = 0.0f;
	state->flags = 0;
	state->character_type_index = NONE;
	state->primary_weapon_index = NONE;
	state->secondary_weapon_index = NONE;
	state->vehicle_type_index = NONE;
	state->vehicle_seat_mode = NONE;
	state->grenade_type = NONE;
	state->creature_count = 0;
	state->variant = 0;
	state->vehicle_variant = 0;
	state->movement_distance = 0.0f;
	state->movement_mode = 0;
	state->placement_index = NONE;
	state->command_script_index = NONE;
	state->command_script_name[0] = 0;
}

// Rolls for a substitute for the squad's character and returns true if the roll selects one.
// Each balance tracks actual substitutions minus expected substitutions over past rolls, one for the squad and one
// for all squads. The larger in magnitude of the squad balance and one third of the global balance is subtracted from
// the chance, the squad balance on a tie. Both balances then add the result (0 or 1) minus the original chance.
// A run of successful rolls can make the next substitution less likely.
// Forced substitutions do not come here and leave both balances alone.
// @retail 0x203900
bool squad_roll_character_substitution(short squad_index, real probability)
{
	s_squad_datum *squad = squad_get((word)squad_index);
	real *global_balance = &g_ai_shared_state->substitution_balance;
	real delta = *global_balance * (-1.0f / 3.0f);
	real correction = -squad->substitution_balance;
	real adjustment = fabs(delta) > fabs(correction) ? delta : correction;
	bool result = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0) < adjustment + probability;
	real change = (real)result - probability;
	squad->substitution_balance += change;
	*global_balance += change;
	return result;
}

// Clears the squad's active flag and, while the AI is active, puts its awake members to sleep.
// Each member put to sleep records the time and reduces the global count of awake actors.
// @retail 0x203cc0
void squad_suspend_members(long squad_index)
{
	s_squad_activity_flags *squad = (s_squad_activity_flags *)squad_get(squad_index);
	squad->active = false;
	s_squad_actor_iterator iterator;
	squad_actors_begin(&iterator, squad_index);
	s_actor_datum *actor;
	while ((actor = squad_actors_next(&iterator)) != NULL)
	{
		// is_awake is tested before and after the second actor lookup to match the original's code.
		if (ACTOR_FIELD(actor, bool, is_awake))
		{
			actor = actor_datum_get(iterator.actor_index);
			if (ACTOR_FIELD(actor, bool, is_awake))
			{
				ACTOR_FIELD(actor, bool, is_awake) = false;
				ACTOR_FIELD(actor, long, deactivation_time) = g_game_time_globals->game_time;
				g_ai_shared_state->awake_actor_count--;
			}
		}
	}
}

/* The chances in the character tag that a substitute spawns in the character's place, one per difficulty in each set.
   The squad's substitution_mode selects the set. k_substitution_if_chance_positive only tests the mode two set, and
   k_substitution_disabled uses none. Nothing here reads unknown00. */
struct s_character_substitution_chances
{
	long unknown00;
	real mode_one_substitution_chances[k_game_difficulty_count];
	real default_substitution_chances[k_game_difficulty_count];
	real mode_two_substitution_chances[k_game_difficulty_count];
};

// Finds the substitution chance for the difficulty and the squad's substitution mode.
// If it sets enabled, the caller passes probability to squad_roll_character_substitution, and forced keeps its value.
// Otherwise forced says whether the substitute spawns. Ignore probability, which may already have changed.
// Outside the campaign the chances for Normal apply. Without chance tables there is no substitute.
// The campaign modifier overrides all of this and always selects the substitute.
// @retail 0x2036c0
void squad_get_character_substitution_chance(long character_tag_index, short mode, bool *enabled, bool *forced, real *probability)
{
	s_character_substitution_chances *chances = (s_character_substitution_chances *)character_get_substitution_chances(character_tag_index);
	if (chances)
	{
		short difficulty = g_current_game->game_mode == _game_mode_campaign_level ? g_current_game->difficulty : _game_difficulty_normal;
		switch (mode)
		{
		case k_substitution_if_chance_positive:
			if (chances->mode_two_substitution_chances[difficulty] > 0.0f)
			{
				*enabled = false;
				*forced = true;
			}
			else
			{
				*enabled = true;
				*probability = 0.0f;
			}
			break;
		case k_substitution_chance_one:
			*enabled = true;
			*probability = chances->mode_one_substitution_chances[difficulty];
			break;
		case k_substitution_chance_two:
			*enabled = true;
			*probability = chances->mode_two_substitution_chances[difficulty];
			break;
		case k_substitution_disabled:
			*enabled = false;
			*forced = false;
			break;
		default:
			*enabled = true;
			*probability = chances->default_substitution_chances[difficulty];
			break;
		}
	}
	else
	{
		*enabled = false;
		*forced = false;
	}
	if (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_force_substitution])
	{
		*enabled = false;
		*forced = true;
	}
}

// Writes the area's world center to out and returns out. A valid object node moves
// the center with it. Otherwise the stored coordinates stand.
// The transform is inline here so that the compiler keeps the two orders of the sum of squares below.
PRIVATE __forceinline point3f *squad_area_get_world_point(s_path_node_position const *point, point3f *out)
{
	if (point->binding_index != NONE)
	{
		if (!path_node_point_to_world(point->binding_index, &point->point, out))
			*out = point->point;
	}
	else
	{
		*out = point->point;
	}

	return out;
}

// Returns the distance from a position to the center of an area.
PRIVATE __forceinline real squad_area_distance_to_center(s_path_node_position const *center, point3f const *position)
{
	real distance_squared;

	if (center->binding_index == NONE)
	{
		vector3f offset;
		vector3d_from_points3d(&center->point, position, &offset);
		distance_squared = (offset.k * offset.k + offset.i * offset.i) + offset.j * offset.j;
	}
	else
	{
		point3f point;
		vector3f offset;
		squad_area_get_world_point(center, &point);
		vector3d_from_points3d(&point, position, &offset);
		distance_squared = (offset.i * offset.i + offset.k * offset.k) + offset.j * offset.j;
	}

	return (real)sqrt(distance_squared);
}

// Returns the distance from the actor to the edge of the squad's nearest area, or zero inside one.
// mode is the same as for squad_begin_area_search. The largest real means the squad is not bound
// to the loaded structure BSP, the actor's team is hostile to the squad's team or no area qualifies.
// @retail 0x204950
real squad_get_nearest_area_distance(long squad_index, long actor_index, short mode)
{
	real result = k_area_distance_limit;
	s_actor_view *actor = actor_get(actor_index);
	if (SQUAD_FIELD(squad_get(squad_index), short, bsp_index) == g_scenario_loaded_structure &&
		!game_is_team_hostile(actor->team, (signed char)SQUAD_FIELD(squad_get(squad_index), byte, team_byte)))
	{
		s_squad_area_search iterator;
		squad_begin_area_search(&iterator, (short)squad_index, k_all_area_types, mode);
		while (squad_find_next_area(&iterator) != NONE)
		{
			s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)iterator.zone_index];
			s_firing_area *area = TABLE_ENTRY(s_firing_area, zone->areas, iterator.current);
			real distance = squad_area_distance_to_center(&area->center, &actor->position) -
				area->radius;
			real clamped = 0.0f;
			if (distance > 0.0f)
				clamped = distance;
			if (clamped < result)
				result = clamped;
		}
	}
	return result;
}

// This walk finds the next allocated squad. The declaration allows inlining before the definition below.
PRIVATE __forceinline s_squad_datum *squad_find_next_allocated(s_squad_pool_iterator *iterator);

/* Returns the slot of the active squad with the lowest weighted area distance below 15 units, or NONE.
   Skips a squad if its team or the actor's is hostile to the other. The distance is multiplied by 1.333 for a squad of
   another team and by 0.666 for the squad saved for the actor's return when it entered a vehicle. Both factors can
   apply. mode is the same as for squad_begin_area_search. */
// @retail 0x204b20
long actor_find_nearby_squad(long actor_index, short mode)
{
	s_actor_view *actor = actor_get(actor_index);
	real best = k_squad_search_distance;
	long result = NONE;
	s_squad_pool_iterator iterator;
	if (g_ai_shared_state->active)
	{
		iterator.records.data = g_squads;
		iterator.records.index = NONE;
	}
	for (;;)
	{
		s_squad_datum *squad = squad_find_next_allocated(&iterator);
		if (!squad)
			break;
		long squad_index = iterator.squad_index;
		if (!(squad->flags_low & k_squad_active_flag))
			continue;
		short team = (signed char)squad->team_byte;
		short actor_team = actor->team;
		real weight;
		if (team == actor_team)
			weight = 1.0f;
		else if (game_is_team_hostile(team, actor_team))
			continue;
		else
			weight = k_other_team_distance_weight;
		real distance = squad_get_nearest_area_distance(squad_index, actor_index, mode);
		if (distance < k_area_distance_limit)
		{
			if (squad_index == actor->return_squad_index)
				weight *= k_reassignment_squad_weight;
			distance *= weight;
			if (distance < best)
			{
				result = squad_index;
				best = distance;
			}
		}
	}
	return result;
}

// Returns the record of an object from its index, which it does not check.
PRIVATE inline byte *squad_get_object_unchecked(long index)
{
	return (byte *)((s_object_header_datum *)g_object_headers->data)[index & k_object_pool_index_mask].object;
}

/* Puts a unit in a seat of an object at once, without the animation, and returns whether that worked. The
   result is recorded for the local player who controls the unit. */
PRIVATE __forceinline bool squad_transfer_request(long unit_index, long object_index, short seat)
{
	s_unit_request request;
	request.type = _unit_request_vehicle_entry;
	request.vehicle_entry.object_index = object_index;
	request.vehicle_entry.seat_index = seat;
	request.vehicle_entry.skips_entry_animation = true;
	request.vehicle_entry.forces_seat_entry = false;
	s_unit_request_definition *definition = g_unit_request_definition_table[_unit_request_vehicle_entry];
	object_wake_with_parents(unit_index);
	bool result = definition->perform(unit_index, &request);
	if (unit_index != NONE)
	{
		byte *const &object = squad_get_object_unchecked(unit_index);
		long player_index = ((s_unit_record *)object)->controlling_player;
		if (player_index != NONE)
		{
			byte *const &player = g_player_records->data + (player_index & k_record_pool_index_mask) * sizeof(s_player_datum);
			short user_index = ((s_player_datum *)player)->user_index;
			if (user_index != NONE)
			{
				// The inlined seat request records its result with a call to match the original's code.
#pragma inline_depth(0)
				player_request_history_record(g_player_hint_globals->players[user_index].requests,
					(short)request.type, result);
#pragma inline_depth(255)
			}
		}
	}
	return result;
}

/* Returns the next actor of a squad walk, or NULL. actor_index of the iterator is not set. */
PRIVATE inline s_actor_datum *squad_transfer_next_actor(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

// Tries to load the other squad's vehicles, then its actors, into seats of this squad's transports or of the units that
// a transport's model variant attaches to it. Does nothing if either index is NONE.
// An actor that rides in a vehicle outside its own squad gets an immediate exit request, even without a free seat.
// For a mount that a model variant attached to a vehicle, that vehicle's squad decides.
// @retail 0x204010
void squad_board_transport_vehicles(long squad_index, long other_squad_index)
{
	// other_squad_index stays on the stack to match the original's code.
	(void)&other_squad_index;
	if (other_squad_index != NONE && squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(squad_index);
		// Match each vehicle to a transport seat of the right type.
		for (long vehicle_index = squad_get(other_squad_index)->first_vehicle_index; vehicle_index != NONE; )
		{
			s_vehicle_record *vehicle = (s_vehicle_record *)squad_get_object_unchecked(vehicle_index);
			s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
			for (long target = squad->first_vehicle_index; target != NONE; )
			{
				s_vehicle_record *target_vehicle = (s_vehicle_record *)squad_get_object_unchecked(target);
				short mode = definition->ai_hazard_rank != 0 ? k_large_cargo_seat : k_small_cargo_seat;
				long seat_owner_index = NONE;
				short seat = squad_find_available_seat(target, mode, &seat_owner_index, NULL);
				if (seat != NONE && squad_transfer_request(vehicle_index, seat_owner_index, seat))
					break;
				target = target_vehicle->next_squad_vehicle_index;
			}
			vehicle_index = vehicle->next_squad_vehicle_index;
		}

		// Only actors without a parent after any exit request can board.
		s_squad_actor_iterator iterator;
		squad_begin_member_walk(&iterator, other_squad_index);
		s_actor_datum *actor;
		while ((actor = squad_transfer_next_actor(&iterator)) != NULL)
		{
			long unit_index = actor->unit_index;
			s_object_common_datum *unit = (s_object_common_datum *)squad_get_object_unchecked(unit_index);
			long parent_index = unit->parent_index;
			if (parent_index != NONE)
			{
				s_vehicle_record *parent = (s_vehicle_record *)squad_get_object_unchecked(object_get_controlling_parent(parent_index));
				if (parent->object_type == _object_kind_vehicle && (parent->squad_index & k_record_pool_index_mask) != (other_squad_index & k_record_pool_index_mask))
					unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
			}
			if (unit->parent_index == NONE)
			{
				for (long target = squad->first_vehicle_index; target != NONE; )
				{
					long seat_owner_index = NONE;
					s_vehicle_record *target_vehicle = (s_vehicle_record *)squad_get_object_unchecked(target);
					short seat = squad_find_available_seat(target, k_actor_seat, &seat_owner_index, NULL);
					if (seat != NONE && squad_transfer_request(actor->unit_index, seat_owner_index, seat))
						break;
					target = target_vehicle->next_squad_vehicle_index;
				}
			}
		}
	}
}

/* Chooses the squad's target areas, up to ten areas around its target, and releases its members' claims elsewhere.
   For an order that targets players, the target first becomes the unit of the last player who has one, or NONE.
   Without a target, only the update time changes.
   The areas come from the order's active list or, if that is empty, from the starting zone. The first ten whose centers
   are closer to the target than their radius plus the order's reach are taken, or the one with the nearest center if
   none qualifies. A list without a valid area leaves the squad with no target areas.
   A member keeps its claim only on a fixed position in one of those areas. Otherwise it loses the claim and its arrival
   flag. */
// @retail 0x204450
void squad_select_target_areas(long order_index, long squad_index)
{
	s_squad_datum *squad = squad_get(squad_index);
	s_scenario_order *order = &g_scenario->orders[order_index];
	point3f point;
	if (order->low_flags & k_order_target_player_flag)
	{
		// The distance limit never changes, so the last qualifying player wins.
		long target = NONE;
		s_data_datum_iterator players;
		players.data = g_player_records;
		players.index = NONE;
		while (data_datum_iterator_next_inlined(&players))
		{
			long unit_index = ((s_player_datum *)players.datum)->unit_index;
			if (unit_index != NONE)
			{
				object_get_world_position(unit_index, &point);
				vector3f difference;
				vector3d_from_points3d(&point, &SQUAD_FIELD(squad, point3f, position), &difference);
				if (sqrt(length_sq3f(&difference)) < k_area_distance_limit)
					target = unit_index;
			}
		}
		SQUAD_FIELD(squad, long, target_object_index) = target;
	}
	if (SQUAD_FIELD(squad, long, target_object_index) != NONE)
	{
		s_reference best = g_ai_area_reference_none;
		real nearest = k_area_distance_limit;
		SQUAD_FIELD(squad, byte, target_area_count) = 0;
		object_get_world_position(squad->target_object_index, &point);
		s_order_area_selection_list *areas = SQUAD_FIELD(squad, byte, uses_alternate_areas) ?
			&ORDER_FIELD(order, s_order_area_selection_list, alternate_areas) : &ORDER_FIELD(order, s_order_area_selection_list, areas);

		// Explicit areas take precedence. Both indices must be in range.
		if (areas->count > 0)
		{
			for (short i = 0; i < areas->count && (signed char)squad->target_area_count < k_maximum_squad_target_areas; i++)
			{
				s_order_area_selection *selection = !squad->uses_alternate_areas ?
					&order->areas.entries[i] : &order->alternate_areas.entries[i];
				s_loaded_scenario *scenario = g_scenario;
				if (selection->zone_index >= 0 && selection->zone_index < scenario->zone_count)
				{
					s_scenario_firing_zone *zone = &scenario->candidate_zones[(word)selection->zone_index];
					if (selection->entry_index >= 0 && selection->entry_index < zone->area_count)
					{
						s_firing_area *area = &zone->areas[selection->entry_index];
						real distance = path_point_world_distance(&area->center, &point);
						if (area->radius + order->area_reach > distance)
						{
							squad->target_areas[(signed char)squad->target_area_count].entry_index = selection->zone_index;
							squad->target_areas[(signed char)squad->target_area_count].block_or_type = selection->entry_index;
							++squad->target_area_count;
						}
						else if (distance < nearest)
						{
							nearest = distance;
							// The two area loops store the fields of best in opposite
							// orders to match the original's code.
							best.block_or_type = selection->entry_index;
							best.entry_index = selection->zone_index;
						}
					}
				}
			}
		}
		else
		{
			s_loaded_scenario *scenario = g_scenario;
			// With no explicit areas, the squad searches its starting zone.
			s_squad_placement_definition *scenario_squad =
				TABLE_ENTRY(s_squad_placement_definition, scenario->squads, squad_index & k_record_pool_index_mask);
			short zone_index = scenario_squad->starting_zone;
			if (zone_index >= 0 && zone_index < scenario->zone_count)
			{
				s_scenario_firing_zone *zone =
					TABLE_ENTRY(s_scenario_firing_zone, scenario->candidate_zones, (word)zone_index);
				for (short i = 0; i < zone->area_count && (signed char)squad->target_area_count < k_maximum_squad_target_areas; i++)
				{
					s_firing_area *area = &zone->areas[i];
					real distance = path_point_world_distance(&area->center, &point);
					if (area->radius + order->area_reach > distance)
					{
						squad->target_areas[(signed char)squad->target_area_count].entry_index = PLACEMENT_FIELD(scenario_squad, short, starting_zone);
						squad->target_areas[(signed char)squad->target_area_count].block_or_type = i;
						++squad->target_area_count;
					}
					else if (distance < nearest)
					{
						nearest = distance;
						best.entry_index = PLACEMENT_FIELD(scenario_squad, short, starting_zone);
						best.block_or_type = i;
					}
				}
			}
		}

		// The closest center is the fallback if no area was in reach.
		if (!squad->target_area_count && !REFERENCE_EQUAL(best, g_ai_area_reference_none))
		{
			SQUAD_FIELD(squad, s_reference, target_areas) = best;
			squad->target_area_count = 1;
		}
		s_squad_actor_iterator iterator;
		squad_actors_begin(&iterator, squad_index);
		s_actor_datum *actor;
		while ((actor = squad_actors_next(&iterator)) != NULL)
		{
			s_reference reference = ((s_actor_view *)actor)->claimed_firing_position;
			bool valid = false;
			if (!REFERENCE_EQUAL(reference, g_firing_position_none) &&
				!(reference.block_or_type & k_dynamic_firing_position_flag))
			{
				long entry_index = reference.entry_index;
				s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)reference.block_or_type];
				if (entry_index >= 0 && entry_index < zone->count)
				{
					s_firing_position_definition_view *position = &zone->positions[entry_index];
					if (position)
					{
						for (short i = 0; i < (signed char)squad->target_area_count; i++)
						{
							if (squad->target_areas[i].entry_index == reference.block_or_type &&
								squad->target_areas[i].block_or_type == position->area_index)
							{
								valid = true;
								break;
							}
						}
					}
				}
			}
			if (!valid)
			{
				actor_claim_firing_position(iterator.actor_index, g_firing_position_none);
				// Direct assignment through s_actor_datum changes the code for this loop.
				ACTOR_FIELD(actor, byte, reached_firing_position_flag) = 0;
			}
		}
	}
	SQUAD_FIELD(squad, long, target_area_update_time) = g_game_time_globals->game_time;
}

/* Wakes a squad bound to the loaded structure BSP and returns true if the squad is active afterward.
   Only a sleeping squad tries to wake its members. Actors that fail to wake go to the unassigned
   list and remember the squad. */
// @retail 0x203bf0
bool squad_wake_members(long squad_index)
{
	s_squad_datum *squad = squad_get(squad_index);
	// The return test reads the flags through this pointer so it sees the active bit set after the member walk.
	// Taking the member address directly changes the code for this walk.
	short *flags = (short *)((byte *)squad + offsetof(s_squad_datum, signed_flags));

	// Check the binding before waking any members.
	if (squad_get(squad_index)->bsp_index == g_scenario_loaded_structure)
	{
		if (!(*flags & k_squad_active_flag))
		{
			s_squad_actor_iterator iterator;
			squad_begin_member_walk(&iterator, squad_index);
			s_actor_datum *actor;
			while ((actor = squad_actors_next(&iterator)) != NULL)
			{
				long actor_index = iterator.actor_index;
				if (!actor_change_activation(actor_index, true))
				{
					actor->intended_squad_index = squad_index;
					squad_remove_actor(actor_index, false);
					#pragma inline_depth(0)
					actor_add_to_unassigned_list(actor_index);
					#pragma inline_depth()
				}
			}
		}
		SQUAD_FIELD(squad, long, activation_time) = g_game_time_globals->game_time;
		squad->flags |= k_squad_active_flag;
	}
	return (bool)((((dword)*flags) >> k_squad_active_bit) & 1);
}

// Updates unit and combatant counts, average health per actor, position and alertness.
// Only actors with a current target prop contribute to peak alertness. They signal combat at level 7 or higher.
// Orders that follow players or borrow areas request target areas initially and after more than two seconds.
// @retail 0x203360
void squad_update_statistics(long squad_index)
{
	s_squad_datum *squad = squad_get(squad_index);
	// Each creature counts as a unit. The whole swarm contributes one share of vitality.
	bool has_nonallied_prop = false;
	SQUAD_FIELD(squad, word, flags) &= ~k_squad_in_combat_flag;
	squad->combatant_count = 0;
	squad->swarm_creature_count = 0;
	squad->unit_count = 0;
	squad->average_vitality = 0.0f;
	squad->maximum_alertness = 0;
	s_squad_actor_iterator iterator;
	squad_actors_begin(&iterator, squad_index);
	s_actor_datum *actor;
	// An actor with neither a unit nor a swarm reuses the last count. If it is the first
	// actor in the walk, the console still has the squad index in the count register.
	PORT_ONLY(word count = (word)squad_index;)
	while ((actor = squad_actors_next(&iterator)) != NULL)
	{
		real health = 0.0f;
		CONSOLE_ONLY(word count;)  /* An actor without a unit or swarm leaves count unset. */
		if (actor->unit_index != NONE)
		{
			health = object_get(actor->unit_index)->body_vitality;
			count = 1;
		}
		else if (actor->swarm_index != NONE)
		{
			s_swarm *swarm = swarm_get(actor->swarm_index);
			health = (real)swarm->creature_count / (real)swarm->initial_creature_count;
			count = swarm->creature_count;
		}
		squad->unit_count += count;
		squad->swarm_creature_count += actor->is_swarm * count;
		squad->average_vitality += health;
		// The combat test stays out of line to match the original's code.
#pragma inline_depth(0)
		squad->combatant_count += actor_is_engaged_in_combat(iterator.actor_index) * count;
#pragma inline_depth()
		long prop_ref_index = ((s_actor_view *)actor)->current_target_prop_ref_index;
		if (prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(prop_ref_index);
			if (!game_has_team_alliance(((s_actor_view *)actor)->team, prop_get(node->prop_index)->team))
				has_nonallied_prop = true;
			// The combat test runs again for an actor with a target, as in the original. Its result is not used.
			actor_is_engaged_in_combat(iterator.actor_index);
			if (actor->alert_state > (signed char)squad->maximum_alertness)
				squad->maximum_alertness = (byte)actor->alert_state;
			if (actor->alert_state >= k_actor_combat_alertness)
				squad->flags |= k_squad_in_combat_flag;
		}
	}
	if (has_nonallied_prop)
		squad->flags &= ~k_squad_clear_on_nonallied_prop_flag;
	if (squad->actor_count > 0)
	{
		real health = squad->average_vitality / (real)squad->actor_count;
		squad->average_vitality = health < 0.0f ? 0.0f : health;
	}
	squad->flags &= ~k_squad_update_statistics_flag;

	// The squad position is meant as the center of the squad. As in the original, the sum of the actor positions is
	// multiplied by the unit count instead of averaged, so it is not the center (docs/notes/original_faults.md).
	s_squad_actor_iterator position_iterator;
	squad_actors_begin(&position_iterator, squad_index);
	point3f *position = &squad->position;
	*position = *g_real_math_origin3d;
	while ((actor = squad_actors_next(&position_iterator)) != NULL)
	{
		position->x += actor->position.x;
		position->y += actor->position.y;
		position->z += actor->position.z;
	}
	real scale = (real)squad->unit_count;
	position->x *= scale;
	position->y *= scale;
	position->z *= scale;

	// Orders that follow a player or borrow another squad's areas need periodic updates.
	short order_index = ((s_squad_order_view *)squad)->order_index;
	if (order_index != NONE)
	{
		s_scenario_order *definition = &g_scenario->orders[order_index];
		if ((definition->flags & k_order_target_player_flag) ||
			((definition->flags & k_order_use_squad_areas_flag) && definition->area_squad_index != NONE))
		{
			long last_update = SQUAD_FIELD(squad, long, target_area_update_time);
			if (last_update == NONE ||
				(g_game_time_globals->game_time - last_update) * g_game_time_globals->seconds_per_tick > k_squad_area_refresh_seconds)
				squad_select_target_areas(order_index, squad_index);
		}
	}
}

// Adds the actor to the squad and gives it the squad's team unless keep_team is set.
// An actor that can activate binds the squad to the loaded BSP. If that actor is awake, it also wakes a sleeping squad.
// A change of binding sends all previous members to the unassigned list. Does nothing while the AI is inactive.
// @retail 0x203d70
void squad_add_actor(long actor_index, short squad_index, bool keep_team)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		s_squad_datum *squad = squad_get((word)squad_index);
		if (actor_can_activate(actor_index))
		{
			if (squad_get((word)squad_index)->bsp_index != g_scenario_loaded_structure)
			{
				s_squad_actor_iterator iterator;
				squad_begin_member_walk(&iterator, squad_index);
				s_actor_datum *previous;
				while ((previous = squad_actors_next(&iterator)) != NULL)
				{
					long previous_index = iterator.actor_index;
					previous->intended_squad_index = squad_index;
					squad_remove_actor(previous_index, false);
					#pragma inline_depth(0)
					actor_add_to_unassigned_list(previous_index);
					#pragma inline_depth()
				}
				squad_get((word)squad_index)->bsp_index = g_scenario_loaded_structure;
			}
			if (actor->is_awake && !(SQUAD_FIELD(squad, byte, flags_low) & k_squad_active_flag))
				squad_wake_members(squad_index);
		}
		actor->intended_squad_index = NONE;
		actor->next_actor_index = squad->first_actor_index;
		squad->first_actor_index = actor_index;
		actor->squad_index = squad_index;
		actor_change_activation(actor_index, (bool)((((dword)SQUAD_FIELD(squad, short, signed_flags)) >> k_squad_active_bit) & 1));
		short team = (signed char)squad->team_byte;
		if (((s_actor_view *)actor)->team != team && !keep_team)
			actor_assign_allegiance(actor_index, team);
		squad->actor_count++;
		squad->flags |= k_squad_update_statistics_flag;
	}
}

/* A walk over all squads. walk_index is the slot of the current one, without the salt. */
struct s_squad_datum_walk
{
	s_data_datum_iterator iterator;
	long walk_index;
};

/* Returns the next squad of the walk, or NULL at the end or while the AI is inactive. */
PRIVATE __forceinline s_squad_datum *squad_datum_walk_next(s_squad_datum_walk *walk, bool active)
{
	s_squad_datum *squad = NULL;
	if (active)
	{
		if (data_datum_iterator_next_inlined(&walk->iterator))
			squad = (s_squad_datum *)walk->iterator.datum;
		walk->walk_index = walk->iterator.datum_index & k_record_pool_index_mask;
	}
	return squad;
}

// Wakes or suspends squads and unassigned actors. Each call advances squad timers by one second.
// In the loaded BSP, an always-active flag, a keep-awake order or a visible member able to
// activate resets inactivity. Different swarm creatures can pass the activation and visibility tests.
// A successful wake test resets the suspension delay to five seconds. On failure, an active squad
// loses one second of delay if more than one remains. Otherwise it suspends.
// @retail 0x201ea0
void squad_update_activation(void)
{
	long elapsed = real_to_long((real)g_game_time_globals->ticks_per_second);
	s_structure_bsp_tag *structure = g_loaded_level_section;
	dword const *clusters = g_current_game->visible_clusters;
	s_squad_datum_walk squads;
	s_location location;
	if (g_ai_shared_state->active)
	{
		squads.iterator.data = g_squads;
		squads.iterator.index = NONE;
	}
	s_squad_datum *squad;
	while ((squad = squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
	{
		long squad_index = squads.walk_index;
		bool wake = false;

		// Only squads bound to the loaded BSP can wake here.
		if (squad_get(squad_index)->bsp_index == g_scenario_loaded_structure)
		{
			wake = (bool)((squad->flags >> k_squad_always_active_bit) & 1);
			if (!wake || squad->activation_time == NONE)
				wake |= squad_has_actor_in_clusters(squad_index, clusters, k_game_cluster_mask_words * k_bit_vector_dword_bits);
			if (!wake)
			{
				short order_index = squad->order_index;
				if (order_index != NONE)
				{
					s_scenario_order *definition = TABLE_ENTRY(s_scenario_order, g_scenario->orders, order_index);
					if (definition)
						wake = (bool)((definition->flags >> k_order_keep_awake_bit) & 1);
				}
			}
			if (wake)
				squad->inactive_ticks = 0;
			else
				squad->inactive_ticks += elapsed;

			// For under 20 seconds of inactivity, an area overlapping a visible cluster can wake a squad with an order.
			// The search supplies target areas or borrowed areas too. This wake leaves inactive_ticks running, but the
			// suspension delay below starts again.
			if (!wake && squad->inactive_ticks < g_game_time_globals->ticks_per_second * k_squad_area_visibility_seconds &&
				squad->order_index != NONE)
			{
				s_squad_area_search areas;
				squad_begin_area_search(&areas, (short)squad_index, k_all_area_types, k_foot_and_vehicle_areas);
				// The local location is free here. To match the original's code its leaf_index holds the address of
				// the iterator and then each word of the overlap.
				location.leaf_index = (long)&areas;
				while (squad_find_next_area(&areas) != NONE)
				{
					if (wake)
						break;
					s_scenario_firing_zone *zone = &g_scenario->candidate_zones[(word)areas.zone_index];
					s_firing_area *area = TABLE_ENTRY(s_firing_area, zone->areas, areas.current);
					long words = (structure->cluster_count + (long)k_cluster_bit_mask) >> (long)k_cluster_word_shift;
					bool overlap = false;
					while (--words >= 0)
					{
						// This byte address of area->clusters keeps the original code for the overlap test.
						location.leaf_index = clusters[words] & ((dword *)((byte *)area + offsetof(s_firing_area, clusters)))[words];
						if (location.leaf_index)
							overlap = true;
					}
					wake |= overlap;
				}
			}
		}
		if (wake)
		{
			// The grace period restarts even if the squad is already awake.
			squad->suspension_delay_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_squad_suspension_delay_seconds);
			if (!(squad->flags_low & k_squad_active_flag))
				squad_wake_members(squad_index);
		}
		else if ((squad->flags & k_squad_active_flag) && squad->suspension_delay_ticks > elapsed)
			squad->suspension_delay_ticks -= elapsed;
		else if (squad->flags & k_squad_active_flag)
			squad_suspend_members(squad_index);
	}

	// Unassigned actors that can activate wake in visible clusters. While one follows a valid path,
	// a visible point just above its destination can keep it awake for less than 15 seconds after it
	// joins the list or last passes the cluster test, whichever comes later.
	long actor_index = g_ai_shared_state->first_unassigned_actor_index;
	long current_time = g_game_time_globals->game_time;
	while (actor_index != NONE)
	{
		s_actor_view *actor = (s_actor_view *)actor_datum_get(actor_index);
		long current = actor_index;
		actor_index = actor->next_actor_index;
		bool wake = false;
		if (actor_can_activate(current))
		{
			wake = actor_is_in_active_clusters(current, clusters);
			if (wake)
				actor->last_active_cluster_time = current_time;
			else if (actor->awake_flag && current_time - actor->last_active_cluster_time <
				real_to_long((real)g_game_time_globals->ticks_per_second * k_unassigned_visibility_seconds))
			{
				// The second lookup supplies the route flags. The first supplies the destination.
				s_actor_view *movement = (s_actor_view *)actor_datum_get(current);
				if (movement->has_valid_path && movement->route_status == k_route_following)
				{
					point3f point;
					path_point_get_world_position(&actor->destination, &point);
					point3f raised;
					raised.x = point.x + g_real_math_up3d->i * k_cluster_probe_height;
					raised.y = point.y + g_real_math_up3d->j * k_cluster_probe_height;
					raised.z = point.z + g_real_math_up3d->k * k_cluster_probe_height;
					location_find_for_position(&location, &raised);
					if (location.cluster_index != NONE)
						wake = (clusters[location.cluster_index >> k_cluster_word_shift] &
							(1 << (location.cluster_index & k_cluster_bit_mask))) != 0;
				}
			}
		}
		actor_change_activation(current, wake);
	}
}

// Updates the statistics of squads marked for a recount when members join or leave. Does nothing while the AI is
// inactive.
// @retail 0x201df0
void squad_update_pending_statistics(void)
{
	s_squad_pool_iterator iterator;
	if (g_ai_shared_state->active)
	{
		iterator.records.data = g_squads;
		iterator.records.index = NONE;
	}
	while (squad_find_next_allocated(&iterator))
	{
		if (iterator.squad->flags & k_squad_update_statistics_flag)
			squad_update_statistics(iterator.squad_index);
	}
}

// Counts down the wait of an actor that needs a new squad and then searches for a nearby one. Any winner ends the
// search, even the current squad. The actor joins a new squad or waits unassigned until it can activate.
// The search mode is 1 (k_vehicle_areas) for an actor that rides a vehicle or is one.
// Other actors use 0 (areas for troops on foot).
// If no squad qualifies, the actor waits three seconds' worth of updates before retrying. Its dynamic firing points
// can lengthen the wait or end it (dynamic_firing_points_update_actor).
// @retail 0x204ca0
void actor_update_squad_reassignment(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->awaiting_squad_flag)
	{
		if (actor->reassignment_ticks > 0)
			--actor->reassignment_ticks;
		if (!actor->reassignment_ticks)
		{
			long squad_index = actor_find_nearby_squad(actor_index, actor->vehicle_index != NONE);
			if (squad_index != NONE)
			{
				if (squad_index != actor->squad_index)
					actor_reassign_squad_membership(actor_index, squad_index);
				actor->awaiting_squad_flag = false;
				if (actor->dynamic_firing_set_owner_index != NONE)
					dynamic_firing_points_set_owner(actor_index, NONE);
			}
			else
				actor->reassignment_ticks = g_game_time_globals->ticks_per_second * k_squad_reassignment_retry_seconds;
		}
	}
}

// Gives the squad its own or an inherited order. NONE clears it and restores the default set of behaviors.
// Even a repeated order restarts the timer, cancels pending changes and restores the first area list.
// Only a change of order or ownership updates actors, starts the order's script and applies its behavior style.
// @retail 0x202e90
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order)
{
	// The part of a style tag that says which behaviors it allows.
	struct s_style_mask
	{
		byte unknown00[0x38];
		s_behavior_type_set enabled_types;
	};
	long current_time = g_game_time_globals->game_time;
	s_squad_datum *squad = squad_get(squad_index);
	squad->order_start_time = current_time;
	squad->pending_order_index = NONE;
	squad->order_delay_ticks = NONE;
	squad->uses_alternate_areas = false;

	// Pass changes of order or ownership to the members.
	if (SQUAD_FIELD(squad, short, order_index) != (short)order_index ||
		((((dword)SQUAD_FIELD(squad, short, signed_flags)) >> k_squad_own_order_bit) & 1) != (byte)is_own_order)
	{
		s_scenario_order *order = NULL;
		if ((short)order_index >= 0 && (short)order_index < g_scenario->order_count)
			order = &g_scenario->orders[(short)order_index];
		squad->order_index = (short)order_index;
		if ((byte)is_own_order)
			SQUAD_FIELD(squad, word, flags) |= k_squad_own_order_flag;
		else
			SQUAD_FIELD(squad, word, flags) &= ~k_squad_own_order_flag;
		SQUAD_FIELD(squad, long, target_object_index) = NONE;
		s_squad_actor_iterator iterator;
		squad_actors_begin(&iterator, squad_index);
		s_actor_datum *actor;
		while ((actor = squad_actors_next(&iterator)) != NULL)
			actor_apply_squad_orders(iterator.actor_index, order);
		if (order)
		{
			if (order->low_flags & k_order_target_player_flag)
				squad_select_target_areas((short)order_index, squad_index);
			ai_order_start_script((short)order_index, squad_index & k_record_pool_index_mask);
			short style_index = order->style_index;

			// NONE sets every bit of the squad's mask. An invalid style index or missing tag leaves the mask alone.
			// Vehicle and character styles can restrict the mask further (actor_behavior_get_allowed_types).
			if (style_index == NONE)
			{
				memset(&SQUAD_FIELD(squad, dword, enabled_types), 0xff, sizeof(squad->enabled_types));
			}
			else if (style_index >= 0 && style_index < g_scenario->style_count)
			{
				s_tag_reference const *const &style = (s_tag_reference const *)g_scenario->styles + style_index;
				long style_tag_index = style->tag_index;
				if (style_tag_index != NONE)
					SQUAD_FIELD(squad, s_behavior_type_set, enabled_types) = ((s_style_mask const *)g_tag_instances[style_tag_index & k_tag_index_mask].bytes)->enabled_types;
			}

			// Reset each clump, a group of nearby teammates, and recheck its alertness from its members' threat levels.
			if (order->minimum_alertness > 0)
			{
				long last_clump_index = NONE;
				squad_begin_member_walk(&iterator, squad_index);
				s_actor_datum *clump_member;
				while ((clump_member = squad_actors_next(&iterator)) != NULL)
				{
					long clump_index = clump_member->clump_index;
					if (clump_index != NONE && clump_index != last_clump_index)
					{
						s_clump *clump = (s_clump *)g_clumps->data + (clump_index & k_record_pool_index_mask);
						clump->state = _clump_idle;
						clump->state_time = 0;
						clump_evaluate_alertness(clump_member->clump_index);
						last_clump_index = clump_member->clump_index;
					}
				}
			}
		}
		else
			SQUAD_FIELD(squad, s_behavior_type_set, enabled_types) = g_actor_behavior_default_types;
	}
}

// Returns the next squad of the walk, or NULL at the end or while the AI is inactive.
// In the iterator, records.datum_index becomes the squad's full index with the salt in the high word, and squad_index the
// slot alone. A squad has the same slot in g_squads as in the scenario.
// The search is written out here to match the original's code.
PRIVATE __forceinline s_squad_datum *squad_find_next_allocated(s_squad_pool_iterator *iterator)
{
	s_squad_datum *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *pool = iterator->records.data;
		long next_index = data_find_index(pool, iterator->records.index + 1);
		if (next_index != NONE)
		{
			result = (s_squad_datum *)(pool->data + pool->size * next_index);
			iterator->records.index = next_index;
			iterator->records.datum_index = (result->salt << k_record_pool_salt_shift) | next_index;
		}
		else
		{
			iterator->records.index = pool->maximum_count;
			iterator->records.datum_index = NONE;
		}
		iterator->squad_index = iterator->records.datum_index & k_record_pool_index_mask;
		iterator->squad = result;
	}
	return result;
}

// Spawns the squads that are there from the start of the map.
// @retail 0x200d80
void squad_spawn_on_map_start(void)
{
	s_squad_pool_iterator iterator;
	if (g_ai_shared_state->active)
	{
		iterator.records.data = g_squads;
		iterator.records.index = NONE;
	}
	while (squad_find_next_allocated(&iterator))
	{
		long candidate_index = iterator.squad_index;
		dword definition_flags = g_scenario->squads[candidate_index & k_record_pool_index_mask].flags;
		if ((bool)((definition_flags >> k_squad_spawn_at_start_bit) & 1))
			squad_spawn(NONE, candidate_index, NONE, false, false);
	}
}

// Sets up a group's first order and marks its bit in handled_groups on completion.
// The group is marked initialized before the visit to its parent, so the parent can already pass an order down.
// A valid scenario order takes precedence. Otherwise the group takes its parent's order here only if both groups
// already have orders. A protected order that the group owns stands against that.
// @retail 0x201100
void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups)
{
	s_squad_tree_group_definition *definition =
		TABLE_ENTRY(s_squad_tree_group_definition, g_scenario->groups, group_index & k_record_pool_index_mask);
	s_record_pool *group_pool = g_squad_groups;
	s_squad_group_datum *group =
		TABLE_ENTRY(s_squad_group_datum, group_pool->data, group_index & k_record_pool_index_mask);
	if (!group->orders_initialized)
	{
		dword mask = 1 << (group_index & k_record_pool_bit_mask);
		dword *bits = &handled_groups[group_index >> k_record_pool_word_shift];
		if (!(*bits & mask))
		{
			long parent_index = definition->parent;
			s_squad_group_datum *parent = NULL;
			group->orders_initialized = true;
			if (parent_index != NONE)
			{
				parent = TABLE_ENTRY(s_squad_group_datum, group_pool->data, parent_index & k_record_pool_index_mask);
				if (!parent->orders_initialized)
					squad_group_initialize_orders(parent_index, handled_groups);
			}
			short order_index = definition->order_index;
			if (order_index >= 0 && order_index < g_scenario->order_count)
				squad_group_propagate_orders(group_index, order_index, true);
			else if (group->order_index != NONE && parent && parent->orders_initialized)
			{
				short const *inherited = &parent->order_index;
				long inherited_order_index = *inherited;
				if (*inherited != NONE)
					squad_group_propagate_orders(group_index, inherited_order_index, false);
			}
			*bits |= mask;
		}
	}
}

// Sets the group's order and passes it down to initialized groups and squads as an inherited order.
// A group's own protected order shields its subtree from an inherited change.
// Individual squads keep protected orders even when inherited.
// @retail 0x203120
void __stdcall squad_group_propagate_orders(long group_index, short order_index, long is_own_order)
{
	// The group and order indices stay on the stack across recursive calls to match the original's code.
	long const *group_reference = &group_index;
	short const *order_reference = &order_index;
	s_squad_group_datum *group = squad_group_get(*group_reference);
	// The order's protection flag is stored in a byte on the stack to match the original's code.
	byte protected_order;
	byte *protected_order_reference = &protected_order;
	if (!(byte)is_own_order && GROUP_FIELD(group, byte, has_own_order) && GROUP_FIELD(group, short, order_index) != NONE)
	{
		s_scenario_order *current_order = TABLE_ENTRY(s_scenario_order, g_scenario->orders, group->order_index);
		if (current_order)
		{
			*protected_order_reference = current_order->low_flags & k_order_protected_flag;
			if (*protected_order_reference)
				return;
		}
	}
	squad_group_set_orders((short)*order_reference, *group_reference, (byte)is_own_order);
	for (long child_index = GROUP_FIELD(group, long, first_child_index); child_index != NONE; )
	{
		s_squad_group_datum *child = squad_group_get(child_index);
		if (GROUP_FIELD(child, byte, orders_initialized))
			squad_group_propagate_orders(child_index, *order_reference, false);
		child_index = GROUP_FIELD(child, long, next_sibling_index);
	}
	for (long squad_index = GROUP_FIELD(group, long, first_squad_index); squad_index != NONE; )
	{
		s_squad_datum *squad = squad_get(squad_index);
		if (squad->flags_low & k_squad_orders_initialized_flag)
		{
			s_scenario_order *squad_order = NULL;
			short squad_order_index = SQUAD_FIELD(squad, short, order_index);
			if (squad_order_index != NONE)
				squad_order = TABLE_ENTRY(s_scenario_order, g_scenario->orders, squad_order_index);
			if (!squad_order || !(squad_order->low_flags & k_order_protected_flag))
				squad_set_orders(squad_index, *order_reference, false);
		}
		squad_index = SQUAD_FIELD(squad, short, next_squad_index);
	}
}

/* Return the next actor, or NULL at the end or while the AI is inactive.
   Save its index and the index of the following actor in the iterator.
   This repeats squad_actors_next inline in squad_evaluate_orders to match the original's code. */
PRIVATE __forceinline s_actor_datum *squad_actor_next_inline(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

// Applies or schedules order changes and tests the first switch to alternate areas.
// A group change takes precedence unless the squad owns a protected order.
// An inherited order allows the area switch but no transitions of the squad's own.
// @retail 0x202be0
void squad_evaluate_orders(long group_order_index, long squad_index)
{
	s_squad_datum *squad = squad_get(squad_index);
	// The protection test reads a word starting one byte before the flags, to match the original's code.
	if (group_order_index != NONE && (!(SQUAD_FIELD(squad, byte, flags_low) & k_squad_own_order_flag) ||
		SQUAD_FIELD(squad, short, order_index) == NONE ||
		!(*(word *)((g_scenario->order_data + SQUAD_FIELD(squad, short, order_index) * (long)sizeof(s_scenario_order)) +
			offsetof(s_scenario_order, flags) - 1) & (k_order_protected_flag << CHAR_BIT))))
		squad_set_orders(squad_index, (short)group_order_index, false);
	else if ((SQUAD_FIELD(squad, byte, flags_low) & k_squad_own_order_flag) && SQUAD_FIELD(squad, short, order_index) != NONE)
	{
		short dialogue_type = NONE;
		short delay_ticks;
		word pending = SQUAD_FIELD(squad, word, pending_order);
		word next_order_index = (word)NONE;

		// Finish a pending delay before asking the triggers for another transition.
		if (pending != (word)NONE)
		{
			if (SQUAD_FIELD(squad, short, order_delay_ticks) <= 0)
			{
				next_order_index = pending;
				dialogue_type = SQUAD_FIELD(squad, short, dialogue_type);
			}
		}
		else
		{
			next_order_index = ai_order_choose_transition(SQUAD_FIELD(squad, short, order_index),
				squad_index, NONE, &delay_ticks, &dialogue_type);
			if (next_order_index != (word)NONE && delay_ticks > 0)
			{
				SQUAD_FIELD(squad, short, order_delay_ticks) = delay_ticks;
				SQUAD_FIELD(squad, word, pending_order) = next_order_index;
				SQUAD_FIELD(squad, short, dialogue_type) = (short)dialogue_type;
				next_order_index = (word)NONE;
			}
		}
		if (next_order_index != (word)NONE)
		{
			squad_set_orders(squad_index, (short)next_order_index, true);
			if ((short)dialogue_type != NONE)
				ai_dialogue_request_squad_line(squad_index, (short)dialogue_type);
		}
	}

	// While no change is pending, test whether to switch to the alternate areas.
	if (SQUAD_FIELD(squad, short, pending_order_index) == NONE && !SQUAD_FIELD(squad, byte, uses_alternate_areas))
	{
		s_scenario_order *order = SQUAD_FIELD(squad, short, order_index) != NONE ?
			TABLE_ENTRY(s_scenario_order, g_scenario->orders, SQUAD_FIELD(squad, short, order_index)) : NULL;
		if (order && order->alternate_areas.count > 0 && order->switch_count > 0)
		{
			s_order_area_switch *area_switch = order->switches;
			long true_count = 0;
			short needed_count;
			if (area_switch->combine_mode == k_order_any_trigger)
				needed_count = 1;
			else
				needed_count = area_switch->short_count;
			for (short condition_index = 0; condition_index < area_switch->count; condition_index++)
			{
				s_ai_order_trigger_reference *condition = &area_switch->entries[condition_index];
				word trigger_index = condition->unsigned_trigger_index;
				if (trigger_index != (word)NONE &&
					ai_trigger_is_true((short)trigger_index, squad_index, NONE) != ((condition->flags & k_order_trigger_inverted_flag) != 0))
				{
					true_count++;
					if ((short)true_count >= (short)needed_count)
					{
						// Refresh every actor before requesting the line for this switch.
						short switch_dialogue = area_switch->dialogue;
						short switch_dialogue_type = switch_dialogue == k_no_order_dialogue ? (short)NONE : (short)(switch_dialogue + k_order_dialogue_base);
						s_squad_actor_iterator iterator;
						squad->uses_alternate_areas = true;
						squad_begin_member_walk(&iterator, squad_index);
						while (squad_actor_next_inline(&iterator) != NULL)
							actor_apply_squad_orders(iterator.actor_index, order);
						if (switch_dialogue_type != NONE)
							ai_dialogue_request_squad_line(squad_index, switch_dialogue_type);
						break;
					}
				}
			}
		}
	}
}

// Evaluates order changes for this group and its following siblings, passing each change to child groups
// and squads. Each group accepts a parent change unless it owns a protected order.
// @retail 0x202a00
void __stdcall squad_group_evaluate_orders(long group_index, long parent_order_index)
{
	while (group_index != NONE)
	{
		long new_order_index = NONE;
		s_squad_group_datum *current_group = squad_group_get(group_index);
		// A protected order blocks inheritance only when the group owns it.
		if (parent_order_index != NONE && (!GROUP_FIELD(current_group, byte, has_own_order) ||
			GROUP_FIELD(current_group, short, order_index) == NONE ||
			!(g_scenario->orders[GROUP_FIELD(current_group, short, order_index)].low_flags & k_order_protected_flag)))
		{
			s_squad_group_datum *group = squad_group_get(group_index);
			GROUP_FIELD(group, short, order_index) = (short)parent_order_index;
			group->has_own_order = false;
			GROUP_FIELD(group, long, order_start_time) = g_game_time_globals->game_time;
			GROUP_FIELD(group, short, pending_order_index) = NONE;
			GROUP_FIELD(group, short, order_delay_ticks) = NONE;
			if ((short)parent_order_index != NONE)
				ai_order_start_script((short)parent_order_index, (group_index & k_record_pool_index_mask) | k_squad_group_reference_flag);
			new_order_index = parent_order_index;
		}
		else if (GROUP_FIELD(current_group, byte, has_own_order) && GROUP_FIELD(current_group, short, order_index) != NONE)
		{
			short dialogue_type = NONE;
			short delay_ticks;
			word pending = GROUP_FIELD(current_group, word, pending_order);
			word next_order_index = (word)NONE;

			// Finish a pending delay before asking the triggers for another transition.
			if (pending != (word)NONE)
			{
				if (GROUP_FIELD(current_group, short, order_delay_ticks) <= 0)
				{
					next_order_index = pending;
					dialogue_type = GROUP_FIELD(current_group, short, dialogue_type);
				}
			}
			else
			{
				next_order_index = ai_order_choose_transition(GROUP_FIELD(current_group, short, order_index),
					NONE, group_index, &delay_ticks, &dialogue_type);
				if (next_order_index != (word)NONE && delay_ticks > 0)
				{
					GROUP_FIELD(current_group, short, order_delay_ticks) = delay_ticks;
					GROUP_FIELD(current_group, word, pending_order) = next_order_index;
					GROUP_FIELD(current_group, short, dialogue_type) = dialogue_type;
					next_order_index = (word)NONE;
				}
			}
			if (next_order_index != (word)NONE)
			{
				new_order_index = (short)next_order_index;
				squad_group_set_orders((short)new_order_index, group_index, true);
				if (dialogue_type != NONE)
					vocalization_request(dialogue_type, NONE, NONE, (group_index & k_record_pool_index_mask) | k_squad_group_reference_flag, NONE, NULL);
			}
			else
			{
				new_order_index = NONE;
			}
		}

		// Descendants get only the change made on this pass.
		if (GROUP_FIELD(current_group, long, first_child_index) != NONE)
			squad_group_evaluate_orders(GROUP_FIELD(current_group, long, first_child_index), new_order_index);
		for (long squad_index = GROUP_FIELD(current_group, long, first_squad_index); squad_index != NONE; )
		{
			s_squad_datum *squad = squad_get(squad_index);
			squad_evaluate_orders(new_order_index, squad_index);
			squad_index = squad->next_squad_index;
		}
		group_index = GROUP_FIELD(current_group, long, next_sibling_index);
	}
}

// Subtracts two seconds from each positive order delay per call, then evaluates groups
// and their squads from the top down, followed by squads without a group.
// @retail 0x202720
void squad_advance_order_timers(void)
{
	s_group_datum_walk groups;
	s_squad_datum_walk squads;
	s_squad_group_datum *group;
	s_squad_datum *squad;
	group_datum_walk_new(&groups);
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->order_delay_ticks > 0)
		{
			real elapsed_ticks = (real)g_game_time_globals->ticks_per_second * k_squad_order_period_seconds;
			long whole_ticks;
			whole_ticks = real_to_long(elapsed_ticks);
			group->order_delay_ticks -= (short)whole_ticks;
		}
	}
	if (g_ai_shared_state->active)
	{
		squads.iterator.data = g_squads;
		squads.iterator.index = NONE;
	}
	while ((squad = squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
	{
		if (squad->order_delay_ticks > 0)
		{
			real elapsed_ticks = (real)g_game_time_globals->ticks_per_second * k_squad_order_period_seconds;
			long whole_ticks;
			whole_ticks = real_to_long(elapsed_ticks);
			squad->order_delay_ticks -= (short)whole_ticks;
		}
	}
	group_datum_walk_new(&groups);
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->parent_index == NONE)
			squad_group_evaluate_orders(groups.group_index, NONE);
	}
	if (g_ai_shared_state->active)
	{
		squads.iterator.data = g_squads;
		squads.iterator.index = NONE;
	}
	while ((squad = squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
	{
		if (squad->parent_group_index == NONE)
			squad_evaluate_orders(NONE, squads.walk_index);
	}
}

// Updates the squads each AI tick. ai_run_tick calls this while the AI is active and enabled,
// except on a distributed client.
// Checks activity once a second and updates group totals and orders every two seconds at tick offset 10.
// Updates each active squad's statistics every half second on a tick determined by its index.
// Recounts marked squads before the activity check and at the end of each call.
// @retail 0x201c80
void squad_update_all(void)
{
	long current_time = g_game_time_globals->game_time;
	long activation_period = real_to_long((real)g_game_time_globals->ticks_per_second);
	long order_period = real_to_long((real)g_game_time_globals->ticks_per_second * k_squad_order_period_seconds);
	long statistics_period = real_to_long((real)g_game_time_globals->ticks_per_second * k_squad_statistics_period_seconds);
	if (current_time % activation_period == 0)
	{
		squad_update_pending_statistics();
		squad_update_activation();
		squad_update_group_activity();
	}
	if (current_time % order_period == k_squad_group_update_offset_ticks)
	{
		squad_update_group_totals();
		squad_advance_order_timers();
	}
	s_squad_datum_walk squad_walk;
	if (g_ai_shared_state->active)
	{
		squad_walk.iterator.data = g_squads;
		squad_walk.iterator.index = NONE;
	}
	s_squad_datum *squad;
	while ((squad = squad_datum_walk_next(&squad_walk, g_ai_shared_state->active)) != NULL)
	{
		long squad_slot = squad_walk.walk_index;
		if (((squad_slot & k_record_pool_index_mask) + current_time) % statistics_period == 0 && (squad->flags_low & k_squad_active_flag))
			squad_update_statistics(squad_slot);
	}
	squad_update_pending_statistics();
}

// Spawns squad members and vehicles from starting locations. Does nothing while the AI is inactive.
// actor_count is the number of tries. NONE uses the scenario's count for the difficulty, which is Normal outside the
// campaign. A specific location allows one try, or none if its placed vehicle cannot let out an actor.
// A placed vehicle can take over a try. A closing vehicle requests opening before its spawn animation.
// An accepted request skips further direct spawns and initialization, but later tries can still ask other vehicles.
// The vehicle calls back with from_vehicle set when its positive spawn countdown expires, unless it is destroyed
// by then. That call skips the test of the vehicle and spawns directly.
// If no vehicle accepts, the squad initializes its orders if needed and updates activity for all squads.
// Even a failed spawn can advance other squads' activation timers.
// collect_garbage requests a cleanup of unused objects before each actor.
// @retail 0x201520
void squad_spawn(short actor_count, long squad_index, short location_index, bool from_vehicle, bool collect_garbage)
{
	if (!g_ai_shared_state->active)
		return;
	s_squad_datum *squad = squad_get(squad_index);
	s_squad_placement_definition *definition = &g_scenario->squads[squad_index & k_record_pool_index_mask];
	long first_new_vehicle = NONE;
	bool deferred_to_vehicle = false;
	if (location_index != NONE)
		actor_count = 1;
	s_scenario_order *order;
	if (squad->order_index != NONE)
		order = &g_scenario->orders[squad->order_index];
	else
		order = NULL;

	// Easy uses the Normal count. Heroic takes the average of Normal and Legendary.
	if (actor_count == NONE)
	{
		long difficulty = g_current_game->game_mode == _game_mode_campaign_level ? g_current_game->difficulty : _game_difficulty_normal;
		switch ((short)difficulty)
		{
		case _game_difficulty_easy:
		case _game_difficulty_normal:
			actor_count = PLACEMENT_FIELD(definition, short, normal_count);
			break;
		case _game_difficulty_heroic:
			actor_count = (short)((PLACEMENT_FIELD(definition, short, normal_count) + PLACEMENT_FIELD(definition, short, legendary_count)) / 2);
			break;
		case _game_difficulty_legendary:
			actor_count = PLACEMENT_FIELD(definition, short, legendary_count);
			break;
		}
	}

	// Each mask holds 32 locations. All count as available at first. As in the original, that fill takes the
	// number of locations from the scenario unchecked, and only the first word of blocked is cleared.
	dword available[k_squad_placement_mask_words];
	dword blocked[k_squad_placement_mask_words];
	memset(available, 0xff,
		((g_scenario->squads[(word)squad_index].count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	blocked[0] = 0;
	if (location_index == NONE)
		squad_mark_unavailable_placements(squad_index, blocked);
	else if (!from_vehicle && !squad_is_placement_available(squad_index, location_index))
		actor_count = 0;

	// An attempt counts even if no unblocked location is available.
	for (short attempt = 0; attempt < actor_count; attempt++)
	{
		short chosen_location;
		if (location_index == NONE)
			chosen_location = squad_choose_spawn_placement(squad_index, available, blocked);
		else
			chosen_location = location_index;
		if (chosen_location >= 0 && chosen_location < definition->count)
		{
			s_squad_starting_location *location = &definition->entries[chosen_location];
			long placed_vehicle = NONE;
			short vehicle_placement_index = location->placement_index;

			// A placed vehicle can take over the spawn and call back when ready.
			if (vehicle_placement_index != NONE)
			{
				placed_vehicle = squad_find_placed_vehicle(vehicle_placement_index);
				if (!from_vehicle && placed_vehicle != NONE)
				{
					s_unit_request request;
					request.type = _unit_request_squad_spawn;
					request.squad_spawn.squad_index_bits = (word)squad_index;
					request.squad_spawn.signed_starting_location_index = chosen_location;

					// Once a vehicle accepts the request, all remaining attempts skip direct spawning
					// and this call skips squad initialization.
					if (unit_request_dispatch(placed_vehicle, &request))
						deferred_to_vehicle = true;
				}
			}
			if (!deferred_to_vehicle)
			{
				long vehicle_type_index = LOCATION_FIELD(location, short, vehicle_type_index);
				if (vehicle_type_index == NONE)
					vehicle_type_index = PLACEMENT_FIELD(definition, short, vehicle_type_index);
				long vehicle_index = NONE;
				short seat = NONE;
				if (vehicle_type_index != NONE && location->vehicle_seat_mode != k_spawn_actor_only)
				{
					// Looks for a seat in a matching vehicle spawned by this call. k_driver_seat and
					// k_spawn_vehicle_only always give NONE, so they create a new vehicle.
					vehicle_index = squad_choose_vehicle_for_seat(first_new_vehicle, (short)vehicle_type_index,
						location->vehicle_seat_mode, &seat);
					if (vehicle_index == NONE)
					{
						// The location's vehicle variant overrides the squad's if set. Without either the vehicle
						// keeps its default.
						s_object_placement_data creation;
						object_placement_set_defaults(&creation,
							((s_scenario_palette_entry *)g_scenario->vehicle_palette)[vehicle_type_index].tag_index,
							NONE, NULL);
						path_point_get_world_position(&LOCATION_FIELD(location, s_path_node_position const, position),
							&creation.position);
						yaw_pitch_get_forward_and_up(&creation.forward, &creation.up,
							&LOCATION_FIELD(location, vector2f const, facing));
						long vehicle_variant = LOCATION_FIELD(location, long, vehicle_variant);
						if (!vehicle_variant)
							vehicle_variant = PLACEMENT_FIELD(definition, long, vehicle_variant);
						if (vehicle_variant)
							creation.model_variant_override = vehicle_variant;
						seat = NONE;

						vehicle_index = object_new_from_placement(&creation);
						if (vehicle_index != NONE)
						{
							s_vehicle_record *vehicle = (s_vehicle_record *)squad_get_object_unchecked(vehicle_index);
							vehicle->squad_index = squad_index;
							vehicle->next_squad_vehicle_index = first_new_vehicle;
							vehicle->starting_location_name = location->location_name;
							first_new_vehicle = vehicle_index;
							// A squad without a team can inherit the vehicle's default.
							if (!SQUAD_FIELD(squad, byte, team_byte))
							{
								s_unit_definition *vehicle_tag_record = (s_unit_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
								if (vehicle_tag_record->unit.default_team)
									squad->team_byte = (byte)vehicle_tag_record->unit.default_team;
							}
							else
								vehicle->team = (signed char)squad->team_byte;
							simulation_object_create_entities(vehicle_index);
							// A child of the new vehicle may own the seat.
							if (location->vehicle_seat_mode != k_spawn_vehicle_only)
							{
								long seat_owner_index = NONE;
								seat = squad_find_available_seat(vehicle_index, location->vehicle_seat_mode, &seat_owner_index, NULL);
								if (seat != NONE)
									vehicle_index = seat_owner_index;
							}
						}
					}
					if (vehicle_index != NONE && (PLACEMENT_FIELD(definition, dword, flags) & k_squad_block_player_entry_flag))
					{
						s_vehicle_record *vehicle = (s_vehicle_record *)squad_get_object_unchecked(vehicle_index);
						dword *flags = &vehicle->state_flags;
						*flags |= k_vehicle_block_player_entry_flag;
					}
				}
				if (location->vehicle_seat_mode != k_spawn_vehicle_only)
				{
					// The actor takes the squad's order, if it has one already, and asks for its seat before a placement
					// script is queued. If no vehicle takes over, the squad looks for its first order
					// at the end of this function unless it has already done so.
					long spawned = squad_spawn_actor_at_location(placed_vehicle, chosen_location, (short)squad_index, collect_garbage);
					if (spawned != NONE)
					{
						++SQUAD_FIELD(squad, short, spawn_count);
						if (order)
							actor_apply_squad_orders(spawned, order);
						if (vehicle_index != NONE && seat != NONE)
						{
							s_actor_view *actor_view = actor_get(spawned);
							s_unit_request request;
							request.type = _unit_request_vehicle_entry;
							request.vehicle_entry.object_index = vehicle_index;
							request.vehicle_entry.seat_index = seat;
							request.vehicle_entry.skips_entry_animation = true;
							request.vehicle_entry.forces_seat_entry = false;
							if (unit_request_dispatch(actor_view->unit_index, &request))
							{
								s_vehicle_record *vehicle = (s_vehicle_record *)squad_get_object_unchecked(vehicle_index);
								vehicle->team = actor_view->team;
							}
						}
						squad_start_placement_script(squad_index, chosen_location, spawned);
					}
				}
			}
		}
	}

	// New vehicles join the squad even when a deferred spawn skips initialization.
	if (first_new_vehicle != NONE)
	{
		long next = first_new_vehicle;
		do
		{
			long moved_vehicle = next;
			next = ((s_vehicle_record *)squad_get_object_unchecked(moved_vehicle))->next_squad_vehicle_index;
			s_squad_datum *owner = squad_get(squad_index);
			((s_vehicle_record *)squad_get_object_unchecked(moved_vehicle))->next_squad_vehicle_index = owner->first_vehicle_index;
			owner->first_vehicle_index = moved_vehicle;
		}
		while (next != NONE);
	}
	if (!deferred_to_vehicle)
		squad_initialize_orders_and_activity(squad_index);
}
