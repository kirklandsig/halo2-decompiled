/* The records of what actors know about the objects around them. A prop (g_props, up to 256) is an object as
   a group of actors knows it. A prop_ref (g_prop_references, up to 1024) is one actor's own knowledge of a
   prop; an actor's prop_refs are chained from its first_prop_index. A tracking (g_prop_trackings, up to 100)
   is the detailed record of a prop that an actor follows closely. */

#ifndef PROPS_H
#define PROPS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_queries.h"
#include "actor_props.h"

/* What is known about a prop's object at the last look: where it is, how it moves and what it is doing. */
struct s_actor_object_observation
{
	long sample_ticks;
	point3f position;
	point3f torso_marker_point;
	vector3f velocity;
	union
	{
		s_location location;
		struct { long leaf_index; long cluster_and_bsp; };
	};
	point3f sight_point;
	long vehicle_index;
	long excluded_object_index;
	long sector_index;
	point3f path_point;
	short output_index;
	byte unknown56[2];
	bool is_path_location_valid;
	byte unknown59[3];
	short depleted_body_ticks;
	bool has_depleted_body;
	bool has_just_died;
	bool is_below_combat_stance;
	bool is_engaged_in_combat;
	bool has_combat_behavior;
	bool has_fired_recently;
	bool is_flying;
	bool is_vehicle_gunner;
	bool drives_collision_hazard;
	bool has_target_priority_bonus;
	byte has_perception_update;
	bool is_submerged;
	byte unknown6a[2];
};
typedef char assert_type_5cfb45_size[(sizeof(s_actor_object_observation) == 0x6c) ? 1 : -1];
typedef char assert_actor_object_observation_torso_marker_point[(offsetof(s_actor_object_observation, torso_marker_point) == 0x10) ? 1 : -1];
typedef char assert_actor_object_observation_velocity[(offsetof(s_actor_object_observation, velocity) == 0x1c) ? 1 : -1];
typedef char assert_actor_object_observation_location[(offsetof(s_actor_object_observation, location) == 0x28) ? 1 : -1];
typedef char assert_actor_object_observation_leaf_index[(offsetof(s_actor_object_observation, leaf_index) == 0x28) ? 1 : -1];
typedef char assert_actor_object_observation_cluster_and_bsp[(offsetof(s_actor_object_observation, cluster_and_bsp) == 0x2c) ? 1 : -1];
typedef char assert_actor_object_observation_location_cluster_index[(offsetof(s_actor_object_observation, location.cluster_index) == 0x2c) ? 1 : -1];
typedef char assert_actor_object_observation_sight_point[(offsetof(s_actor_object_observation, sight_point) == 0x30) ? 1 : -1];
typedef char assert_actor_object_observation_depleted_body_ticks[(offsetof(s_actor_object_observation, depleted_body_ticks) == 0x5c) ? 1 : -1];
typedef char assert_actor_object_observation_has_combat_behavior[(offsetof(s_actor_object_observation, has_combat_behavior) == 0x62) ? 1 : -1];

/* How an actor sees a prop that it tracks: sight ratings and times, the target score, and after the prop is
   lost the remembered position and the progress of the search. visibility is the rating of the line of sight,
   with 0 clear, 1 partly clear and 2 through 4 blocked. Times are in game ticks, with NONE for never. */
struct s_prop_tracking_view
{
	short threat_level;
	short object_priority;
	short extra_priority;
	short visibility;
	short visible_ticks;
	byte unknown0a[2];
	long last_detection_time;
	long last_seen_time;
	long first_seen_time;
	byte last_seen_position[0x28 - 0x18];
	short attacker_age_ticks;
	bool is_recent_attacker;
	byte unknown2b;
	vector3f direction_to_object;
	char unknown38;
	char facing_category;
	char unknown3a;
	byte unknown3b;
	real target_score;
	real interest;
	byte unknown44[0x4c - 0x44];
	bool has_search_failed;
	byte unknown4d[3];
	long unreachable_time;
	real enemy_attention;
	real weighted_damage_taken;
	real unknown5c;
	real strength_advantage;
	bool is_approaching;
	byte unknown65;
	short approach_ticks;
	bool is_joint_search_complete;
	bool is_search_complete;
	byte unknown6a[2];
	bool needs_search_restart;
	bool needs_joint_search_restart;
	byte unknown6e[2];
	short search_mode;
	byte unknown72[0x88 - 0x72];
	bool is_last_position_checked;
	byte unknown89;
	short last_position_detection;
	short last_position_visibility;
	short memory_remaining_ticks;
	short position_check_ticks;
	byte unknown92[2];
	vector3f search_direction;
	short lost_sight_grace_ticks;
	bool has_remembered_position;
	byte unknowna3;
	point3f remembered_position;
	long contact_lost_time;
};
typedef char assert_type_f95cd3_unknown3c[((long)&((s_prop_tracking_view *)0)->target_score == 0x3c) ? 1 : -1];
typedef char assert_prop_tracking_view_size[(sizeof(s_prop_tracking_view) == 0xb4) ? 1 : -1];
typedef char assert_prop_tracking_view_threat_level[(offsetof(s_prop_tracking_view, threat_level) == 0x0) ? 1 : -1];
typedef char assert_prop_tracking_view_object_priority[(offsetof(s_prop_tracking_view, object_priority) == 0x2) ? 1 : -1];
typedef char assert_prop_tracking_view_extra_priority[(offsetof(s_prop_tracking_view, extra_priority) == 0x4) ? 1 : -1];
typedef char assert_prop_tracking_view_visible_ticks[(offsetof(s_prop_tracking_view, visible_ticks) == 0x8) ? 1 : -1];
typedef char assert_prop_tracking_view_last_detection_time[(offsetof(s_prop_tracking_view, last_detection_time) == 0xc) ? 1 : -1];
typedef char assert_prop_tracking_view_attacker_age_ticks[(offsetof(s_prop_tracking_view, attacker_age_ticks) == 0x28) ? 1 : -1];
typedef char assert_prop_tracking_view_direction_to_object[(offsetof(s_prop_tracking_view, direction_to_object) == 0x2c) ? 1 : -1];
typedef char assert_prop_tracking_view_unknown38[(offsetof(s_prop_tracking_view, unknown38) == 0x38) ? 1 : -1];
typedef char assert_prop_tracking_view_unknown3a[(offsetof(s_prop_tracking_view, unknown3a) == 0x3a) ? 1 : -1];
typedef char assert_prop_tracking_view_target_score[(offsetof(s_prop_tracking_view, target_score) == 0x3c) ? 1 : -1];
typedef char assert_prop_tracking_view_interest[(offsetof(s_prop_tracking_view, interest) == 0x40) ? 1 : -1];
typedef char assert_prop_tracking_view_enemy_attention[(offsetof(s_prop_tracking_view, enemy_attention) == 0x54) ? 1 : -1];

/* A prop. state is shared by the actors that know the prop. An actor that tracks the prop has a state of its
   own in the tracking, except for the prop types of kind 1 (allies and projectiles). */
struct s_ai_prop
{
	short salt;
	short type;
	short awareness_state;
	byte unknown06[2];
	long object_index;
	short shared_priority;
	byte unknown0e[2];
	long priority_override_end_time;
	long next_index;
	long first_node_index;
	long actor_index;
	short team;
	union { bool is_swarm; byte swarm_flag; };
	union { bool is_hostile; byte hostile_flag; };
	bool has_been_friendly;
	union { bool is_player_controlled; byte player_controlled_flag; };
	union { bool is_ignored; byte ignored_flag; };
	byte unknown27;
	real damage_taken;
	real damage_dealt;
	byte unknown30;
	byte unknown31;
	bool was_search_start_announced;
	bool was_report_announced;
	bool was_search_outcome_announced;
	byte was_attacker_announced;
	bool is_body_claimed;
	byte unknown37;
	long last_attack_callout_time;
	bool is_allegiance_announcement_pending;
	byte unknown3d[0x58 - 0x3d];
	s_actor_object_observation state;
};
typedef char assert_type_76cf92_team[((long)&((s_ai_prop *)0)->team == 0x20) ? 1 : -1];
typedef char assert_type_76cf92_size[(sizeof(s_ai_prop) == 0xc4) ? 1 : -1];
typedef char assert_ai_prop_type[(offsetof(s_ai_prop, type) == 0x2) ? 1 : -1];
typedef char assert_ai_prop_awareness_state[(offsetof(s_ai_prop, awareness_state) == 0x4) ? 1 : -1];
typedef char assert_ai_prop_object_index[(offsetof(s_ai_prop, object_index) == 0x8) ? 1 : -1];
typedef char assert_ai_prop_shared_priority[(offsetof(s_ai_prop, shared_priority) == 0xc) ? 1 : -1];
typedef char assert_ai_prop_next_index[(offsetof(s_ai_prop, next_index) == 0x14) ? 1 : -1];
typedef char assert_ai_prop_first_node_index[(offsetof(s_ai_prop, first_node_index) == 0x18) ? 1 : -1];
typedef char assert_ai_prop_actor_index[(offsetof(s_ai_prop, actor_index) == 0x1c) ? 1 : -1];
typedef char assert_ai_prop_swarm_flag[(offsetof(s_ai_prop, swarm_flag) == 0x22) ? 1 : -1];
typedef char assert_ai_prop_hostile_flag[(offsetof(s_ai_prop, hostile_flag) == 0x23) ? 1 : -1];
typedef char assert_ai_prop_player_controlled_flag[(offsetof(s_ai_prop, player_controlled_flag) == 0x25) ? 1 : -1];
typedef char assert_ai_prop_is_ignored[(offsetof(s_ai_prop, is_ignored) == 0x26) ? 1 : -1];
typedef char assert_ai_prop_ignored_flag[(offsetof(s_ai_prop, ignored_flag) == 0x26) ? 1 : -1];
typedef char assert_ai_prop_damage_taken[(offsetof(s_ai_prop, damage_taken) == 0x28) ? 1 : -1];
typedef char assert_ai_prop_damage_dealt[(offsetof(s_ai_prop, damage_dealt) == 0x2c) ? 1 : -1];
typedef char assert_ai_prop_unknown31[(offsetof(s_ai_prop, unknown31) == 0x31) ? 1 : -1];
typedef char assert_ai_prop_state_sample_ticks[(offsetof(s_ai_prop, state.sample_ticks) == 0x58) ? 1 : -1];

/* A prop_ref. Its state is 0 while the actor has not noticed the prop, 1 while it perceives it, 2 for a
   moment after it lost it, 3 while it remembers it and 4 while it is finding it again. Detection normally
   builds notice_progress to 1, but shared awareness can skip the wait. Detection levels run from 0 to 3. */
struct s_prop_datum
{
	short salt;
	byte unknown02[2];
	long actor_index;
	long prop_index;
	short sight_check_priority;
	byte unknown0e[2];
	real notice_progress;
	long tracking_index;
	short type;
	short tracking_priority;
	short recent_event_type;
	short event_remaining_ticks;
	long object_index;
	short state;
	char detection_level;
	char visual_detection_level;
	real distance;
	long next_index;
	long previous_index;
	long next_for_prop;
	long previous_for_prop;
};
typedef char assert_prop_datum_size[(sizeof(s_prop_datum) == 0x3c) ? 1 : -1];
typedef char assert_prop_datum_actor_index[(offsetof(s_prop_datum, actor_index) == 0x4) ? 1 : -1];
typedef char assert_prop_datum_prop_index[(offsetof(s_prop_datum, prop_index) == 0x8) ? 1 : -1];
typedef char assert_prop_datum_tracking_index[(offsetof(s_prop_datum, tracking_index) == 0x14) ? 1 : -1];
typedef char assert_prop_datum_recent_event_type[(offsetof(s_prop_datum, recent_event_type) == 0x1c) ? 1 : -1];
typedef char assert_prop_datum_event_remaining_ticks[(offsetof(s_prop_datum, event_remaining_ticks) == 0x1e) ? 1 : -1];
typedef char assert_prop_datum_object_index[(offsetof(s_prop_datum, object_index) == 0x20) ? 1 : -1];
typedef char assert_prop_datum_state[(offsetof(s_prop_datum, state) == 0x24) ? 1 : -1];
typedef char assert_prop_datum_visual_detection_level[(offsetof(s_prop_datum, visual_detection_level) == 0x27) ? 1 : -1];
typedef char assert_prop_datum_distance[(offsetof(s_prop_datum, distance) == 0x28) ? 1 : -1];
typedef char assert_prop_datum_next_index[(offsetof(s_prop_datum, next_index) == 0x2c) ? 1 : -1];
typedef char assert_prop_datum_previous_index[(offsetof(s_prop_datum, previous_index) == 0x30) ? 1 : -1];
typedef char assert_prop_datum_next_for_prop[(offsetof(s_prop_datum, next_for_prop) == 0x34) ? 1 : -1];
typedef char assert_prop_datum_previous_for_prop[(offsetof(s_prop_datum, previous_for_prop) == 0x38) ? 1 : -1];

/* The same record under the name that prop_view_get_from_node takes. */
struct s_prop_node : s_prop_datum
{
};

/* A tracking: the actor's own state of the prop, and how the actor sees it. */
struct s_prop_tracking
{
	short salt;
	byte unknown02[2];
	s_actor_object_observation state;
	s_prop_tracking_view view;
};

typedef char assert_prop_tracking_size[(sizeof(s_prop_tracking) == 0x124) ? 1 : -1];
typedef char assert_prop_tracking_state[(offsetof(s_prop_tracking, state) == 0x4) ? 1 : -1];
typedef char assert_prop_tracking_view[(offsetof(s_prop_tracking, view) == 0x70) ? 1 : -1];

/* A prop type, indexed by s_prop_datum::type. sight_priority_increment is the priority gained on ticks
   without a full sight check. A tracking_mode of 2 marks the types that need a tracking. */
struct s_prop_type_entry
{
	short id;
	short sight_priority_increment;
	short awareness_sharing_mode;
	short kind;
	short tracking_mode;
	short unknowna[3];
};

extern s_prop_type_entry g_ai_prop_types_table[9];

/* The fields of an actor (an element of g_actors) that the prop code reads. */
struct s_actor_prop_view
{
	byte unknown000[9];
	bool can_update_perception;
	byte unknown00a[0x44 - 0xa];
	bool is_tracking_update_due;
	byte unknown045[0x48 - 0x45];
	bool can_run_sight_check;
	byte unknown049[0x50 - 0x49];
	short sight_check_threshold;
	byte unknown052[0x58 - 0x52];
	long first_prop_index;
	long tracked_prop_indices[8];
	long clump_index;
	byte unknown080[0x338 - 0x80];
	long prop_index;
	byte unknown33c[0x34c - 0x33c];
	bool has_detected_threat;
	byte unknown34d[0x350 - 0x34d];
	long lost_contact_ticks;
	byte unknown354[0x684 - 0x354];
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_target_index;
	byte unknown690[0x888 - 0x690];
};

/* A macro and not a function, to match the original's code in actor_find_known_prop,
   actor_resolve_object_prop and clump_on_object_deleted. */
#define prop_get(prop_index) ((s_ai_prop *)(g_props->data + ((prop_index) & 0xffff) * sizeof(s_ai_prop)))

inline s_prop_datum *prop_ref_get(long prop_ref_index)
{
	return (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * sizeof(s_prop_datum));
}

inline s_prop_tracking *tracking_get(long tracking_index)
{
	return (s_prop_tracking *)(g_prop_trackings->data + (tracking_index & 0xffff) * sizeof(s_prop_tracking));
}

inline s_actor_prop_view *actor_prop_view_get(long actor_index)
{
	return (s_actor_prop_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_prop_view));
}

s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum);

#endif
