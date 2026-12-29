/* The parts that the behaviors of actors, the characters the game controls, are built from.
   g_actor_behavior_handler_table holds handlers shared by all actors. Some behavior indices have no handler.
   Start at s_slot_handler. A trigger (kind 0) suggests a behavior or acts directly. A group (1)
   chooses a child. An action (2) controls the actor. Joint groups and actions can involve several
   actors. Each actor stacks one s_slot (actor_behavior_slots.h) per running behavior.
   The records after the handlers are what the code of the behaviors reads: joints, a character's
   vehicle settings, props, objects and a search for nearby actors. A prop is the record of an
   object or swarm that nearby teammates (a clump) share. Each actor keeps its own prop references
   (s_prop_node_view). The functions at the end look these records up by index. */

#ifndef SLOT_HANDLER_H
#define SLOT_HANDLER_H

#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "real_math_types.h"
#include "matrix_transform.h"
#include "globals.h"
#include "actor_behavior_slots.h"
#include "unit_requests.h"
#include "path_point_positions.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include "actor_path_movement.h"
#include <math.h>
#include "actor_props.h"
#include "bit_vector.h"
#include "game_allegiances.h"
#include "x87_round.h"
#include "ai_clumps.h"
#include "layout_checks.h"
#include "port_differences.h"

/* Behavior types index the table of handlers and a set with one bit for each allowed type.
   actor_behavior.h lists them. */
enum
{
	k_slot_type_count = 0x83,
	k_maximum_joint_participants = 10
};

/* Scales a random number of 16 bits to the range from 0 to 1. */
#define k_slot_random_scale (1.f / 65535.f)

/* A running behavior's s_slot starts with this header. actor_behavior_slots.h explains the fields.
   The behavior's own state follows. */
struct s_slot_header
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time; /* game tick when the behavior started */
};

/* Returns how much the actor wants the behavior. 0 is no. The first child above 1 wins.
   The first at 1 is a fallback if no child continues or names an eligible replacement. */
typedef short (__stdcall *t_slot_priority)(long actor_index);
/* An evaluator decides what happens to the running child. s_slot_handler lists its answers.
   The candidate slot is an empty s_slot in which it can prepare the state of a replacement.
   The command script evaluator ignores this argument. For the script's child, the console passes
   only the low byte of the slot's address. The port passes it whole through t_slot_evaluate_argument. */
typedef short (__stdcall *t_slot_evaluate)(long actor_index, s_slot *slot, bool candidate_slot_byte);
typedef bool (__stdcall *t_slot_start)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_proc)(long actor_index, s_slot *slot);
/* Tells a behavior that the actor gave up its claim on a firing position, so that the behavior can forget
   the position in its slot. With dynamic_only set, it forgets only a position created around an object while
   the game runs. The claim itself is gone in either case. */
typedef void (__stdcall *t_slot_notify)(long actor_index, s_slot *slot, bool dynamic_only);
/* Removal callbacks receive the removed index. Joint callbacks use the same word for the joint address. */
typedef void (__stdcall *t_slot_release)(long actor_index, s_slot *slot, long index_or_joint);

/* Sets the controls of one participant in a joint action. All joint behaviors share the participant
   list. Only formations use the steering fields after it. */
struct s_joint_control_view;
typedef void (__stdcall *t_slot_list)(long actor_index, s_slot *slot, s_joint_control_view *list);

/* The caller passes the candidate slot's address as the last argument of a choose callback.
   On PC a bool would preserve only one byte of the address that some evaluators need. */
typedef PORT_OR_CONSOLE(long, bool) t_slot_choice_argument;
typedef short (__stdcall *t_slot_choose)(long actor_index, short level, t_slot_choice_argument candidate_slot);

/* Two kinds of callbacks share this declaration, which uses 32-bit argument slots and omits return values.
   After actor_index, choose_child takes the level, candidate slot (bool) and joint address and returns a
   behavior choice. The port converts the slot address to bool. gather takes the joint index, behavior and
   invitation request instead and returns the candidate count. See the signatures in ai_joint_behaviors.cpp. */
typedef void (__stdcall *t_slot_proc4)(long actor_index, long stack_level_or_joint_index,
	long candidate_or_behavior, long joint_or_request);
typedef short (__stdcall *t_slot_trigger)(long actor_index, s_slot *slot);

/* The usual chooser passes the candidate slot to triggers through query and to evaluators
   through evaluate_argument. For example, a driver who has reached an ally (vehicle collect) fills
   it with its own vehicle for the behavior that lets the ally in (vehicle enter). */
typedef short (__stdcall *t_slot_query)(long actor_index, long candidate_slot);
typedef short (__stdcall *t_slot_evaluate_argument)(long actor_index, s_slot *slot, long candidate_slot);

/* A trigger (kind 0) proposes a behavior for the chooser to check, or returns NONE.
   Grenade triggers plan the throw themselves and always return NONE. */
struct s_slot_trigger_handler
{
	short index; /* behavior type */
	short kind; /* _slot_trigger (actor_behavior.h) */
	long mask; /* states in which it may run, as in s_slot_handler */
	long disabled_decision_stamp; /* skip this type during that decision */
	long running_stamp; /* last scan that found this type on the stack */
	union
	{
		t_slot_trigger trigger;
		t_slot_query query;
	};
};

/* At startup each initializer copies its mask into the zero-initialized handler field. */
struct c_slot_mask_initializer
{
	c_slot_mask_initializer(long &mask, long allowed_states)
	{
		mask = allowed_states;
	}
};

/* The callbacks of one behavior type. Every group and action handler starts with this record.
   Triggers share only the first five fields. A running child of a command script needs an evaluator.
   A zero or missing priority offers no choice. evaluate returns -2 to continue, NONE to stop, -3 to
   end the group or a replacement type. The usual chooser continues a child without an evaluator.
   A true or missing start accepts the behavior before its predecessors stop. */
struct s_slot_handler
{
	short index; /* behavior type */
	short kind; /* _slot_group or _slot_action (actor_behavior.h) */
	long mask; /* alertness and movement states in which it may run, see actor_behavior_get_state_mask */
	long disabled_decision_stamp; /* skip this type during that decision */
	long running_stamp; /* last scan that found this type on the stack */
	t_slot_priority priority;
	union
	{
		t_slot_evaluate evaluate;
		t_slot_evaluate_argument evaluate_argument;
	};
	t_slot_start start;
	t_slot_proc stop;
	/* The group to look for as a parent. The behavior starts right below it or below a command script on the
	   stack, whichever is deeper, or at level 1 without either. NONE starts it below the group that chose it. */
	short wanted_type;
	byte unknown22[2];
	t_slot_release on_actor_removed; /* Another actor is removed from the game. */
	t_slot_release on_prop_reference_removed; /* The actor loses or forgets one of its prop references. */
	t_slot_release on_object_deleted;
	t_slot_proc on_bsp_locations_cleared; /* Locations in the loaded section of the level (BSP) no longer hold. */
	t_slot_notify on_position_claims_released;
	long unknown38;
	long is_joint_behavior;
};

/* One child in a group's list. The chooser reads it as s_child_node (actor_behavior_choice.h) and
   links the actor's requests to run other behaviors to it through next and order. A nonzero low byte
   of flags lets the child interrupt another. */
struct s_slot_child
{
	short type;
	short flags;
	short timer_index; /* NONE skips the timer, -2 allows only the group start tick, 0 to 13 index actor timers */
	byte unknown6[2];
	/* More than this must pass since the actor timer was last set. An unset timer allows the first check
	   at once. Each check restarts the timer, even if the child loses. */
	real delay_seconds;
	/* Points to the first request linked to this child. It counts only while actor_behavior_get_children
	   reports requests, since a link from an earlier decision can remain. */
	long next;
	long order; /* For a linked request, the low short puts it before the child (0), in its place (1) or after it (2). */
};

/* A group (kind 1) chooses a child. It can use its list and actor requests, a command script or its own rules. */
struct s_slot_group_handler
{
	s_slot_handler head;
	t_slot_choose choose;
	long child_count;
	s_slot_child *children;
};

/* A joint group chooses a child for each participant. create returns the index of the
   joint the actor joins or starts, or NONE on failure. For callback return types see
   s_joint_group_definition in ai_joint_behaviors.cpp. */
struct s_slot_joint_group_handler
{
	s_slot_group_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_proc4 choose_child;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};

/* An action (kind 2) is a behavior without children. It makes decisions and controls the actor directly. */
struct s_slot_action_handler
{
	s_slot_handler head;
	t_slot_start on_decision; /* False fails this action for the current decision. */
	t_slot_proc on_behavior_tick;
	t_slot_proc on_control_update;
};

/* A joint action can involve several actors or just the leader. create returns the index
   of the joint the actor joins or starts, or NONE on failure. update returns true to continue.
   For callback return types see s_joint_behavior_definition in ai_joint_behaviors.cpp. */
struct s_slot_joint_action_handler
{
	s_slot_action_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_release update;
	t_slot_release tick;
	t_slot_list update_controls;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
	long pad_6c;
};

/* s_slot_joint_action_handler without the last four bytes. They are only padding behind the other handlers of this
   kind, but behind g_actor_behavior_vehicle_enter the next handler, g_actor_behavior_vehicle_exit, starts there. */
struct s_slot_joint_action_handler_unpadded
{
	s_slot_action_handler base;
	t_slot_proc create;
	t_slot_release leave;
	t_slot_release update;
	t_slot_release tick;
	t_slot_list update_controls;
	t_slot_proc4 gather;
	short minimum_participants;
	short maximum_participants;
	real invitation_seconds;
};
CHECK_SIZE(s_slot_joint_action_handler_unpadded, 0x6c);

/* Walks the actor's unexpired invitations to one behavior type, which is in reference.block_or_type.
   reference.entry_index is NONE before the first one. */
struct s_slot_entry_iterator
{
	long actor_index;
	s_reference reference;
};

/* One place in a joint, read from four bytes before its joint_participant (ai_joint_behaviors.h).
   The first entry starts with the joint's salt (which distinguishes successive uses of its slot) and
   state. Later entries start with the preceding participant's score. */
struct s_joint_participant_view
{
	long header_or_previous_score;
	long actor_index;
	short status; /* _participant_invited to _participant_accepted */
	short priority;
};

/* A joint as the formation code and the control callbacks read it: the participants, then the mode, the
   route and the readiness of a formation. It is joint_state (ai_joint_behaviors.h) read through the
   overlapping entries above. The steering data starts at 0x80 where s_actor_joint_state reads the
   shared target. */
struct s_joint_control_view
{
	union
	{
		struct
		{
			short salt;
			short state;
		};
		s_joint_participant_view entries[k_maximum_joint_participants];
	};
	real last_score;
	short participant_count; /* the leader and guests who accepted, also those turned away until they leave */
	byte unknown7e[2];
	/* Set once all accepted followers pass the position and facing tests. A scripted route also tests the leader. */
	bool is_ready_to_advance;
	byte unknown81;
	short mode; /* line (0), modes without a placement rule (1 through 4) or wedge (5) */
	/* The heading runs from the first script point to the second. Without both, the leader's own is used. */
	long start_point_index;
	long end_point_index;
};

/* The character tag stores one set of driving and flight settings per vehicle definition.
   Radii and distances are in world units. */
struct s_character_vehicle_entry
{
	byte unknown00[4];
	long vehicle_definition_index; /* tag of the vehicle these settings are for */
	byte unknown08[4];
	/* The style limits the behaviors allowed in this vehicle. With NONE or in a boarding seat, the character's
	   own style applies, if there is one. */
	long style_tag_index;
	byte flags_low; /* Bit 0 requests a return to the former squad when the exit code checks squad membership. */
	byte unknown11[0x14 - 0x11];
	real clearance_radius;
	real arrival_radius;
	real slowdown_radius;
	real turn_radius;
	real minimum_tangent_distance;
	real waypoint_turn_radius;
	byte unknown2c[0x30 - 0x2c];
	real maximum_yaw; /* degrees, also limits pitch in flight */
	real maximum_yaw_change; /* degrees per tick, also limits pitch changes in flight */
	real yaw_scale;
	byte unknown3c[0x44 - 0x3c];
	/* On approach, a flyer that can hover switches to hovering within this horizontal distance of its waypoint.
	   A strafing vehicle approaching its waypoint uses the goal's facing override within this full distance
	   unless it uses its aim. */
	real goal_facing_distance;
	real lookahead_distance; /* How far ahead a flyer looks for obstacles. It avoids none if this is not positive. */
	real minimum_flight_turn_scale;
	real maximum_throttle;
	/* The lowest factors for the speed along a path (actor_get_path_speed_scale): at the end of the path, before
	   a sharp turn, and while the vehicle faces a quarter turn or more away from the facing it wants. */
	real minimum_approach_scale;
	real minimum_turn_scale;
	real minimum_facing_scale;
	real maximum_throttle_increase; /* per tick, no limit if not positive */
	real previous_throttle_weight; /* share of the last tick's throttle that a flyer keeps */
	real full_throttle_speed; /* the speed that full throttle stands for */
	real correction_gain; /* how strongly the throttle makes up for a speed that is too low or too high */
	real aiming_angle; /* radians */
	/* If the predicted distance is below this range, a charge starts only at a target within 60 degrees
	   of straight ahead. A positive override replaces the range. */
	real alignment_range;
	real alignment_range_override;
	real charge_cooldown_time; /* seconds */
	real closing_speed_scale; /* turns the closing speed into the distance by which the gap is about to shrink */
	/* A charge starts or goes on only within these ranges. Zero sets no limit. */
	real charge_start_range;
	real charge_continuation_range;
	real ram_time; /* seconds */
	real ram_recovery_time; /* seconds */
	real cover_damage_threshold;
	real preferred_range; /* The target is too far beyond this distance, 20 world units if not positive. */
	real distance_grace_time; /* seconds in a row that the target may be beyond preferred_range */
	real minimum_boost_distance;
	real crouch_damage_threshold;
	real minimum_crouch_time; /* seconds */
	real maximum_crouch_time; /* seconds */
	short obstacle_ignore_priority; /* When enabled, the driver skips classified obstacles of positive priority
	                                   up to this limit. */
	byte unknownb2[0xb4 - 0xb2];
};
CHECK_OFFSET(s_character_vehicle_entry, flags_low, 0x10);
CHECK_OFFSET(s_character_vehicle_entry, clearance_radius, 0x14);
CHECK_OFFSET(s_character_vehicle_entry, arrival_radius, 0x18);
CHECK_OFFSET(s_character_vehicle_entry, slowdown_radius, 0x1c);
CHECK_OFFSET(s_character_vehicle_entry, turn_radius, 0x20);
CHECK_OFFSET(s_character_vehicle_entry, minimum_tangent_distance, 0x24);
CHECK_OFFSET(s_character_vehicle_entry, waypoint_turn_radius, 0x28);
CHECK_OFFSET(s_character_vehicle_entry, maximum_yaw, 0x30);
CHECK_OFFSET(s_character_vehicle_entry, maximum_yaw_change, 0x34);
CHECK_OFFSET(s_character_vehicle_entry, yaw_scale, 0x38);
CHECK_OFFSET(s_character_vehicle_entry, goal_facing_distance, 0x44);
CHECK_OFFSET(s_character_vehicle_entry, lookahead_distance, 0x48);
CHECK_OFFSET(s_character_vehicle_entry, minimum_flight_turn_scale, 0x4c);
CHECK_OFFSET(s_character_vehicle_entry, maximum_throttle, 0x50);
CHECK_OFFSET(s_character_vehicle_entry, minimum_approach_scale, 0x54);
CHECK_OFFSET(s_character_vehicle_entry, minimum_turn_scale, 0x58);
CHECK_OFFSET(s_character_vehicle_entry, minimum_facing_scale, 0x5c);
CHECK_OFFSET(s_character_vehicle_entry, maximum_throttle_increase, 0x60);
CHECK_OFFSET(s_character_vehicle_entry, previous_throttle_weight, 0x64);
CHECK_OFFSET(s_character_vehicle_entry, full_throttle_speed, 0x68);
CHECK_OFFSET(s_character_vehicle_entry, correction_gain, 0x6c);
CHECK_OFFSET(s_character_vehicle_entry, aiming_angle, 0x70);
CHECK_OFFSET(s_character_vehicle_entry, alignment_range, 0x74);
CHECK_OFFSET(s_character_vehicle_entry, ram_time, 0x8c);
CHECK_OFFSET(s_character_vehicle_entry, ram_recovery_time, 0x90);
CHECK_OFFSET(s_character_vehicle_entry, preferred_range, 0x98);
CHECK_OFFSET(s_character_vehicle_entry, distance_grace_time, 0x9c);
CHECK_OFFSET(s_character_vehicle_entry, minimum_boost_distance, 0xa0);
CHECK_SIZE(s_character_vehicle_entry, 0xb4);

struct s_prop_ref;
struct s_actor_object_observation;

/* A reference in g_prop_references links an actor to a prop, even an unnoticed one.
   Either index can be NONE after detachment. s_prop_ref in props.h names every field. To walk
   a prop's references, start at s_ai_prop::first_ref_index and follow s_prop_ref::next_for_prop. */
struct s_prop_node_view
{
	byte salt_and_gap[4];
	long actor_index;
	long prop_index;
	byte sight_check_and_notice[8];
	long tracking_index; /* index in g_prop_trackings, or NONE */
	short type; /* index in g_ai_prop_types_table */
	byte tracking_priority_and_event[6];
	long object_index;
	short state; /* _prop_unnoticed to _prop_being_reacquired (props.h) */
	char detection_level;
	char visual_detection_level; /* Higher means stronger visual detection. */
	real distance;
	long next_index; /* next reference in this actor's list, or NONE */
	byte remaining_link_bytes[0x3c - 0x30];
};
CHECK_SIZE(s_prop_node_view, 0x3c);
CHECK_OFFSET(s_prop_node_view, tracking_index, 0x14);
CHECK_OFFSET(s_prop_node_view, visual_detection_level, 0x27);

/* What an actor remembers about a prop it tracks: detection, threat and the progress of a search.
   Each record in g_prop_trackings holds one of these.
   s_prop_tracking_view in props.h shows the separate detection levels for sounds and events
   and the categories for distance, facing, speed and approach. */
struct s_prop_view_fields
{
	short threat_level;
	byte auditory_and_event_detection_levels[0x6 - 0x2];
	short visibility; /* Line of sight, zero when clear. */
	byte visible_ticks_and_gap[4];
	long last_detection_time; /* game ticks */
	long last_seen_time; /* game ticks */
	byte first_seen_time_bytes[sizeof(long)]; /* game ticks */
	s_path_node_position last_seen_position;
	byte recent_attacker_bytes[0x2c - 0x28];
	vector3f direction_to_object;
	byte category_bytes[0x3c - 0x38];
	real target_score;
	byte interest_and_gap[0x4c - 0x40];
	bool has_search_failed;
	byte unreachable_time_and_gap[0x54 - 0x4d];
	real enemy_attention;
	byte damage_and_unused[0x60 - 0x58];
	real strength_advantage;
	byte approach_state[0x68 - 0x64];
	bool is_joint_search_complete;
	bool is_search_complete;
	byte search_flags[0x6d - 0x6a];
	bool needs_joint_search_restart;
	byte unknown6e[0x70 - 0x6e];
	short search_mode; /* _search_last_known_position or _search_investigation_point (props.h) */
	short investigation_cluster_index;
	long investigation_sector_index;
	s_path_node_position investigation_destination;
	bool is_last_position_checked;
	byte unknown89[3];
	short last_position_visibility;
};
CHECK_OFFSET(s_prop_view_fields, visibility, 6);
CHECK_OFFSET(s_prop_view_fields, last_detection_time, 0xc);
CHECK_OFFSET(s_prop_view_fields, investigation_cluster_index, 0x72);
CHECK_OFFSET(s_prop_view_fields, investigation_sector_index, 0x74);
CHECK_OFFSET(s_prop_view_fields, investigation_destination.binding_index, 0x84);
CHECK_OFFSET(s_prop_view_fields, last_position_visibility, 0x8c);

/* An object as an actor or its clump last observed it. This view of s_actor_object_observation in
   props.h skips the torso, velocity and location in the level partition tree (BSP). A swarm whose
   target is a prop aims at the sight point. For suppressive fire, actors add its height above the
   target's position to the last position they saw. */
struct s_prop_observation_view
{
	long sample_ticks;
	point3f position;
	byte torso_velocity_and_location[0x30 - 0x10];
	union
	{
		point3f sight_point;
		struct
		{
			real sight_point_xy[2];
			real sight_point_z;
		};
	};
	long vehicle_index;
	long excluded_object_index; /* Unit that the object is attached to. The test of the line of fire skips it. NONE for a rider or free object. */
	long sector_index;
	s_path_node_position path_position;
};
CHECK_OFFSET(s_prop_observation_view, sight_point, 0x30);
CHECK_OFFSET(s_prop_observation_view, sight_point_z, 0x38);
CHECK_OFFSET(s_prop_observation_view, excluded_object_index, 0x40);
CHECK_OFFSET(s_prop_observation_view, sector_index, 0x44);
CHECK_OFFSET(s_prop_observation_view, path_position, 0x48);

struct s_checkpoint_unit_view;

/* Object fields used by behaviors. The fields up to node_matrices_offset belong to every object
   (s_object_common_datum in object_datum.h). actor_index through seat_index describe units.
   Fields from contact_ticks onward apply only to vehicles (unit_record.h). */
struct s_slot_object_view
{
	long tag_index; /* object definition */
	byte unknown004[0xc - 0x4];
	long next_sibling_index; /* next child of the same parent, or NONE */
	long first_child_index;
	long parent_index; /* NONE for an unattached object */
	char attached_node_index; /* node on the parent */
	byte unknown019[0x30 - 0x19];
	point3f bounds_center;
	real bounds_radius;
	byte unknown040[0x70 - 0x40];
	vector3f forward;
	byte up[0x88 - 0x7c];
	vector3f velocity;
	byte angular_velocity[0xaa - 0x94]; /* also covers scale, identifier and origin BSP */
	byte type; /* _object_kind_biped and so on (object_kinds.h) */
	byte unknownab[0xb2 - 0xab];
	byte ai_flags;
	byte unknownb3[0xec - 0xb3];
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x100 - 0xf4];
	real lingering_body_damage;
	byte unknown104[0x116 - 0x104];
	short node_matrices_offset; /* bytes from the start of the object */
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte last_noise_priority_bytes[2];
	long player_index;
	byte unknown140[0x18c - 0x140];
	vector3f look_direction;
	byte unknown198[0x1fc - 0x198];
	short seat_index; /* NONE outside a seat */
	byte unknown1fe[0x34f - 0x1fe];
	byte contact_ticks;
	byte unknown350[0x3a0 - 0x350];
	long squad_index;
	byte unknown3a4[0x3b0 - 0x3a4];
	dword blocked_seats; /* Both masks use one bit per seat for seats 0 to 31. */
	dword reserved_seats;
};

/* What the participants of a joint act on. Joint search stores a prop reference, vehicle flip stores
   the vehicle and a push direction and provoke ally stores the leader and partner indices. Shared
   sightings store the object in partner_or_object_index and the kind of search in search_mode. */
struct s_actor_joint_target
{
	long object_or_leader_index;
	long partner_or_object_index;
	union
	{
		long prop_ref_index;
		point3f push_direction; /* a direction, copied into the actor's aiming target as a point */
	};
	short search_mode; /* _search_last_known_position or _search_investigation_point (props.h) */
	byte unknown16[2];
};

/* The leader and shared target of a joint_state (ai_joint_behaviors.h). The leader is the first
   participant, or NONE after leaving. The target occupies the formation steering fields of
   s_joint_control_view. */
struct s_actor_joint_state
{
	byte unknown00[4];
	long leader_index;
	byte unknown08[0x80 - 0x8];
	s_actor_joint_target target;
	byte unknown98[0xbc - 0x98];
};

/* A walk over a clump's actors with clump_next_member. next_index starts at the clump's
   first_actor_index. Each call leaves the last actor found in index. */
struct s_clump_member_iterator
{
	long index;
	long next_index;
};

/* A search for the actors near a point. actor_radius_iterator_initialize sets it up and each call of
   actor_find_next_nearby returns the next actor strictly inside the radius. filter picks the clumps
   by hostility toward team or takes them all (e_actor_radius_filter in actor_lifecycle.h). Clumps
   centered six or more world units beyond the radius are skipped. */
struct s_actor_point_request
{
	byte unknown00[0x10];
	s_clump *clump;
	s_record_pool *pool;
	long datum_index; /* Clump slot with its salt, which distinguishes successive occupants. */
	long slot_index;  /* Slot number alone, used to find the next occupied slot. */
	long group_index; /* the clump last reached, a copy of datum_index */
	s_clump_member_iterator actors;
	short filter;
	short team;
	real radius;
	real radius_squared;
	long current_clump_index; /* the clump whose actors are being tested, or NONE */
	point3f point;
	long result_index; /* last actor found, initially NONE */
	real squared_distance; /* from point to the last actor found */
};

CHECK_SIZE(s_actor_point_request, 0x50);
CHECK_OFFSET(s_actor_point_request, clump, 0x10);

extern s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];

/* Returns true if the actor can try this behavior now. The current decision must not have disabled
   it, its mask must cover the actor's state and its type must be allowed. actor_behavior_get_allowed_types
   starts with the script override, the squad's choices or all types, in that order, then restricts
   the set by vehicle or character style. */
inline bool slot_type_enabled(short type)
{
	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	return handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
		(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
		(bool)((g_actor_behavior_allowed_types[type >> (long)k_bit_vector_dword_shift] >>
			(type & (long)k_bit_vector_dword_mask)) & 1);
}

/* Returns a random number from 0 to 1, both included. It comes from the deterministic sequence,
   which stays in step across machines. The seed update is written out here to match the original's code. */
static inline real slot_random(void)
{
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = k_random_multiplier * *seed + k_random_increment;
	return (real)(*seed >> (long)k_random_result_shift) * k_slot_random_scale;
}

/* Draws a number from lower to upper. */
static inline real slot_random_range(real lower, real upper)
{
	return lower + (upper - lower) * slot_random();
}

/* Returns the first vehicle match in the character or its parents, or NULL if none. */
s_character_vehicle_entry *actor_get_character_vehicle_entry(long actor_index, long definition_index);

/* Advance to the next matching invitation whose expiration tick is still ahead, or return NULL. */
s_joint_invitation *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator);

/* Returns true to let the behavior start without any setup. The other defaults below let
   behaviors skip work on stop, removal or a joint tick. The joint update returns true
   to let the actor continue. */
static bool __stdcall slot_start_true(long actor_index, s_slot *slot)
{
	return true;
}

static void __stdcall slot_proc_nothing(long actor_index, s_slot *slot)
{
}

static bool __stdcall slot_joint_update_continue(long actor_index, s_slot *slot, long joint_address)
{
	return true;
}

static void __stdcall slot_release_nothing(long actor_index, s_slot *slot, long index_or_joint)
{
}

/* These callbacks always give the same answer: priority 1, -2 to continue or NONE to finish. */
short __stdcall actor_behavior_priority_minimum(long actor_index);
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool candidate_slot_byte);
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool candidate_slot_byte);

/* Returns the group's next behavior type, -2 to continue or NONE to end the group.
   An abort ends it immediately. Only earlier requests or interrupting children can
   displace a continuing child or eligible replacement. The first score above 1 wins.
   With no selection, the first 1 is a fallback. A replacement request skips its child
   and requests ordered after the child. Other replacement requests can still compete.
   A child of the continuing or replacement type ends the search.
   With neither, a child of type NONE ends it. Such a child is an empty place in the list. */
short __stdcall actor_behavior_choose_prioritized(
	long actor_index, short level, t_slot_choice_argument candidate_slot);

/* Always returns priority 3. */
short __stdcall actor_behavior_priority_high(long actor_index);

/* Returns the observation that this actor goes by. Types observed each tick and untracked props use
   the one the clump shares. Otherwise it is the actor's own. */
s_actor_object_observation *prop_observation_get_from_ref(s_prop_ref *datum);

/* Returns the tracking fields of a reference, found through its tracking_index, or NULL if it is not tracked. */
inline s_prop_view_fields *prop_view_fields_get(long prop_ref_index)
{
	return (s_prop_view_fields *)prop_view_get_by_index(prop_ref_index);
}

/* Returns prop_observation_get_from_ref's observation of the object through the behavior view. */
inline s_prop_observation_view *prop_node_observation(s_prop_node_view *node)
{
	return (s_prop_observation_view *)prop_observation_get_from_ref((s_prop_ref *)node);
}

/* Return the object's header with object_header_get or the object itself with object_get.
   The index lookups below ignore the salt that distinguishes successive records in a slot.
   They also skip the check that the record is in use. Only unit_try_and_get checks both. */
inline s_object_header_view *object_header_get(long object_index)
{
	return &((s_object_header_view *)g_object_headers->data)[object_index & k_record_pool_index_mask];
}

inline s_slot_object_view *object_get(long object_index)
{
	return (s_slot_object_view *)((s_object_header_view *)g_object_headers->data)
		[object_index & k_record_pool_index_mask].object;
}

/* Return the biped or vehicle, or NULL if the object is gone or of another type. */
inline s_checkpoint_unit_view *unit_try_and_get(long object_index)
{
	s_object_header_view *header = (s_object_header_view *)datum_get_inlined(g_object_headers, object_index);
	s_checkpoint_unit_view *result = NULL;

	if (header && ((1 << header->type) & k_object_unit_mask))
		result = (s_checkpoint_unit_view *)header->object;
	return result;
}

/* Return the matrix for node_index in the object's array of transforms. */
inline transform4x3f *object_node_matrix(s_slot_object_view *object, long node_index)
{
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index;
}

/* Write the object's forward vector in world space, using the parent node if attached. */
inline void object_get_forward(long object_index, vector3f *forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->attached_node_index),
			&object->forward, forward);
}

/* Returns true if the two teams are enemies. NONE is hostile to everyone.
   Campaign teams are enemies unless at peace. The multiplayer game engine decides for itself.
   In other game types different teams are enemies.
   This copy of game_is_team_hostile matches the original's code. */
static inline bool team_is_enemy(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long mode = g_current_game->game_mode;

	if (mode == _game_mode_campaign_level)
	{
		if (team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
		{
			long bit = team_a * k_allegiance_team_count + team_b;
			result = !bit_vector_has_bit(g_game_allegiance_globals->peace_bits, bit);
		}
	}
	else if (mode == _game_mode_multiplayer)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

/* Return the joint state, clump or prop reference at the given index. These lookups use only
   the slot number. The caller supplies a live index. */
inline s_actor_joint_state *joint_state_get(long joint_index)
{
	return (s_actor_joint_state *)(g_joint_states->data +
		(joint_index & k_record_pool_index_mask) * sizeof(s_actor_joint_state));
}

inline s_clump *clump_get_by_index(long clump_index)
{
	return (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
}

inline s_prop_node_view *prop_node_get(long prop_ref_index)
{
	return (s_prop_node_view *)(g_prop_references->data +
		(prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view));
}

/* Returns the actor's next prop reference, or NULL at the end. Start iterator->next
   at first_prop_ref_index. iterator->index receives the current reference index. */
PRIVATE __forceinline s_prop_node_view *actor_next_prop(s_iterator *iterator)
{
	s_prop_node_view *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = prop_node_get(index);
		iterator->index = index;
		iterator->next = node->next_index;
	}
	return node;
}

/* Return the tracking fields for this reference, or NULL if the actor is not tracking it. */
inline s_prop_view_fields *prop_node_view(s_prop_node_view *node)
{
	return (s_prop_view_fields *)prop_view_get_from_ref((s_prop_ref *)node);
}

/* Compare the two halves of an s_reference as one dword. */
#define REFERENCE_EQUAL(a, b) (*(long *)&(a) == *(long *)&(b))

/* Return the callback's slot or NULL. This form matches the original's code. */
inline s_slot *slot_state_get(s_slot *slot)
{
	if (slot)
		return slot;
	return NULL;
}

/* Returns the actor in a live slot without checking the salt in the high half of actor_index. */
inline s_actor_view *actor_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

/* Advance to the next actor, or return NULL at the end of the clump. */
inline s_actor_view *clump_next_member(s_clump_member_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_clump_actor_index;
	}
	return member;
}

/* Cancels the actor's movement goal and invalidates its path, keeping other movement options.
   The second actor lookup is there to match the original's code. */
inline void actor_reset_state(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *movement_actor = actor_get(actor_index);

	actor->has_valid_path = false;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	actor->path_exclusion_mask = 0;
	actor->saved_link_count = 0;
	movement_actor->goal_type = _goal_none;
	movement_actor->route_status = k_route_none;
}

/* Plans a path to the prop and returns true on success. The actor ignores the prop or its vehicle
   as an obstacle. The goal is reset when it is new, when the prop has moved more than goal_radius
   world units and, for an actor on the ground, when the prop's sector or path node has changed. A flyer
   measures to the torso. A reset clears can_pass_through.
   Failure marks a tracked prop unreachable. Success clears that mark. */
bool __stdcall actor_set_prop_goal(long actor_index, long prop_ref_index, real goal_radius, bool can_pass_through);

#endif
