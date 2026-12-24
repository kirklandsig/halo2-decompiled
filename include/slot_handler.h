/* What the behaviors of actors are made of: the handlers, records of callbacks by which actor_behavior.cpp
   and aim_assist_and_behavior_choice.cpp run each behavior type, and the views of actors, props, objects and
   joints that the behavior files share. Each handler stands in the file of its behavior. All callbacks take
   the actor index first and are __stdcall, since they are called through the handlers. */

#ifndef SLOT_HANDLER_H
#define SLOT_HANDLER_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "matrix_transform.h"
#include "globals.h"
#include "slot_owner.h"
#include "unit_requests.h"
#include "path_point_positions.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include <math.h>

/* the start of every behavior's slot; s_slot (slot_owner.h) is the whole slot of 0x40 bytes */
struct s_slot_header
{
	short type;
	short state;
	short child_index;
	byte unknown6[2];
	long time;
};

typedef short (__stdcall *t_slot_priority)(long actor_index);
typedef short (__stdcall *t_slot_evaluate)(long actor_index, s_slot *slot, bool active);
typedef bool (__stdcall *t_slot_start)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_proc)(long actor_index, s_slot *slot);
typedef void (__stdcall *t_slot_notify)(long actor_index, s_slot *slot, bool active);
typedef void (__stdcall *t_slot_release)(long actor_index, s_slot *slot, long index);
struct s_slot_target_list;
typedef void (__stdcall *t_slot_list)(long actor_index, s_slot *slot, s_slot_target_list *list);
/* the last argument of a choose callback, in which the caller passes the address of the new slot's data */
#if GAME_BUILD // some evaluators take the slot's address here, and a bool would pass one byte of it
typedef long t_slot_choice_argument;
#else
typedef bool t_slot_choice_argument;
#endif
typedef short (__stdcall *t_slot_choose)(long actor_index, short level, t_slot_choice_argument active);
typedef void (__stdcall *t_slot_proc4)(long actor_index, s_slot *slot, long a, long b);
typedef short (__stdcall *t_slot_trigger)(long actor_index, s_slot *slot);
/* trigger and evaluate as aim_assist_and_behavior_choice.cpp calls them, with the argument of the choose
   callback in place of the slot or the flag */
typedef short (__stdcall *t_slot_query)(long actor_index, long argument);
typedef short (__stdcall *t_slot_evaluate_argument)(long actor_index, s_slot *slot, long argument);

/* A handler of kind 0, a trigger: it does nothing itself, but its callback gives the type of the behavior to
   run now, or NONE. unknown8 and unknownc stand where s_slot_handler has its stamps. */
struct s_slot_handler_0
{
	short index;
	short kind;
	long mask;
	long unknown8;
	long unknownc;
	union
	{
		t_slot_trigger trigger;
		t_slot_query query;
	};
};

/* sets the mask of a handler at startup; the other fields have their values from the start */
struct c_slot_mask_initializer
{
	c_slot_mask_initializer(long &mask, long value)
	{
		mask = value;
	}
};

/* The start of every handler of kind 1 or 2, to which g_actor_behavior_handler_table points. index is the
   behavior type, mask holds the actor states in which it may run, and wanted_type is the type of the group
   it belongs to (actor_behavior_get_insert_level). */
struct s_slot_handler
{
	short index;
	short kind;
	long mask;
	long disabled_decision_stamp;
	long running_stamp;
	t_slot_priority priority;
	union
	{
		t_slot_evaluate evaluate;
		t_slot_evaluate_argument evaluate_argument;
	};
	t_slot_start start;
	t_slot_proc stop;
	short wanted_type;
	byte unknown22[2];
	t_slot_release on_actor_removed;
	t_slot_release on_prop_removed;
	t_slot_release on_object_deleted;
	t_slot_proc on_bsp_locations_cleared;
	t_slot_notify on_position_claims_released;
	long unknown38;
	long is_joint_behavior;
};

/* the handlers by behavior type (actor_behavior.cpp) */
enum
{
	k_slot_type_count = 0x83
};

extern s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count];

/* Tells whether a behavior type may run now: its handler is not marked with the decision stamp, its mask
   covers the actor's state, and its bit in g_actor_behavior_allowed_types is set (globals.h). */
inline bool slot_type_enabled(short type)
{
	s_slot_handler *handler = g_actor_behavior_handler_table[type];

	return handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
		(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
		(bool)((g_actor_behavior_allowed_types[type >> 5] >> (type & 31)) & 1);
}

/* the next value, from 0 to 1, of the game's deterministic random sequence (g_random_seeds) */
static inline real slot_random(void)
{
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}

static inline real slot_random_range(real lower, real upper)
{
	return lower + (upper - lower) * slot_random();
}

#include "x87_round.h"

real magnitude3d(vector3f const *v);

/* The settings of a character for one vehicle (0xb4 bytes). key is the tag index of the vehicle's definition,
   by which actor_get_character_vehicle_entry (character_tag_accessors.cpp) finds them. */
struct s_tag_element
{
	byte unknown00[4];
	long key;
	byte unknown08[4];
	long tag_index;
	byte unknown10[0x94 - 0x10];
	real cover_damage_threshold;
	byte unknown98[0xa4 - 0x98];
	real crouch_damage_threshold;
	real minimum_crouch_time;
	real maximum_crouch_time;
	short obstacle_ignore_priority;
	byte unknownb2[0xb4 - 0xb2];
};

s_tag_element *actor_get_character_vehicle_entry(long owner_index, long key);

/* A child of a group, with the layout of s_action_node (aim_assist_and_behavior_choice.h). One with flags set
   may take over from a child that runs. unknown4 is the timer that holds the child back (an index into times
   of s_actor_view, -2 to allow it only in the tick in which the group starts, or NONE), and unknown8 is how
   many seconds must have passed on that timer. */
struct s_slot_child
{
	short type;
	short flags;
	short unknown4;
	byte unknown6[2];
	real unknown8;
	long unknownc;
	long unknown10;
};

/* a handler of kind 1, a group: choose picks one of its children */
struct s_slot_handler_1
{
	s_slot_handler head;
	t_slot_choose choose;
	long child_count;
	s_slot_child *children;
};

/* A group that several actors run together, built on joint_initiate_b, joint_leave and joint_choose_behavior.
   The added fields are those of s_joint_behavior_definition_b (ai_joint_behaviors.cpp): unknown5c and
   unknown5e are the fewest and the most participants, unknown60 is how many seconds an invitation holds. */
struct s_slot_handler_1x
{
	s_slot_handler_1 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_proc4 proc54;
	t_slot_proc4 proc58;
	short unknown5c;
	short unknown5e;
	real unknown60;
};

/* a handler of kind 2, a behavior without children: the callbacks at its end let the actor act */
struct s_slot_handler_2
{
	s_slot_handler head;
	t_slot_proc on_decision;
	t_slot_proc on_behavior_tick;
	t_slot_proc on_control_update;
};

/* A behavior without children that several actors carry out together, built on joint_initiate, joint_leave,
   joint_update, joint_activate and joint_deactivate. The added fields are those of
   s_joint_behavior_definition (ai_joint_behaviors.cpp): unknown64 and unknown66 are the fewest and the most
   participants, unknown68 is how many seconds an invitation holds. */
struct s_slot_handler_2x
{
	s_slot_handler_2 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_release release54;
	t_slot_release release58;
	t_slot_list list5c;
	t_slot_proc4 proc60;
	short unknown64;
	short unknown66;
	real unknown68;
	long unknown6c;
};

/* The same without the last four bytes. They are only padding behind the other handlers of this kind, but
   behind g_actor_behavior_vehicle_enter the next handler, g_actor_behavior_vehicle_exit, starts there. */
struct s_slot_handler_2x_6c
{
	s_slot_handler_2 base;
	t_slot_proc update4c;
	t_slot_release release50;
	t_slot_release release54;
	t_slot_release release58;
	t_slot_list list5c;
	t_slot_proc4 proc60;
	short unknown64;
	short unknown66;
	real unknown68;
};
typedef char assert_slot_handler_2x_6c_size[(sizeof(s_slot_handler_2x_6c) == 0x6c) ? 1 : -1];

/* an invitation to a joint behavior (memory in s_actor_view, s_joint_invitation in slot_owner.h); time is the
   game time at which it expires */
struct s_slot_memory_entry
{
	short type;
	byte unknown2[2];
	long joint_index;
	long time;
};

/* Walks the actor's unexpired invitations to one behavior type, which is in reference.block_or_type.
   reference.entry_index is NONE before the first one. */
struct s_slot_entry_iterator
{
	long actor_index;
	s_reference reference;
};

s_slot_memory_entry *joint_next_unexpired_invitation(s_slot_entry_iterator *iterator);

/* a location in the world (path_find_root_ground_point fills one) */
struct s_location_view
{
	s_path_node_position point;
	long sector_index;
};

/* an entry of firing_position_history in s_actor_view */
struct s_reference_entry
{
	bool unknown0;
	byte unknown1;
	s_reference reference;
};

/* A joint (an element of g_joint_states, joint_state in ai_joint_behaviors.cpp), as the callbacks of joint
   behaviors get it. There is an entry for each participant, the leader first, whose type is the
   participant's status. count is the state of the joint, and entry_count is how many participants have
   accepted and not left. */
struct s_slot_target_entry
{
	long unknown0;
	long actor_index;
	short type;
	byte unknown0a[2];
};

struct s_slot_target_list
{
	union
	{
		struct
		{
			short unknown0;
			short count;
		};
		s_slot_target_entry entries[10];
	};
	byte unknown78[4];
	short entry_count;
	byte unknown7e[2];
	bool is_ready_to_advance;
	byte unknown81;
	short mode;
	long start_point_index;
	long end_point_index;
};

/* trivial callbacks for the handlers */
static bool __stdcall slot_start_true(long actor_index, s_slot *slot)
{
	return true;
}

static void __stdcall slot_proc_nothing(long actor_index, s_slot *slot)
{
}

static bool __stdcall slot_release_true(long actor_index, s_slot *slot, long index)
{
	return true;
}

static void __stdcall slot_release_nothing(long actor_index, s_slot *slot, long index)
{
}

/* callbacks shared by several handlers */
short __stdcall actor_behavior_priority_minimum(long actor_index);
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool active);
short __stdcall actor_behavior_evaluate_finish(long actor_index, s_slot *slot, bool active);
short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument active);
short __stdcall actor_behavior_priority_high(long actor_index);

/* The props of an actor (actor_props.cpp): s_prop_node_view is an element of g_prop_references, and
   s_prop_view_fields is what the actor keeps about a prop that it tracks (part of an element of
   g_prop_trackings). prop_view_get_from_node returns NULL for a prop that is not tracked. */
struct s_prop_tracking_view;
struct s_prop_node;
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *node);

struct s_prop_datum;
struct s_actor_object_observation;
s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum);

struct s_prop_node_view
{
	byte unknown00[4];
	long actor_index;
	long prop_index;
	byte unknown0c[8];
	long view_index;
	short type;
	byte unknown1a[6];
	long object_index;
	short state;
	char perception_priority;
	char visibility;
	real distance;
	long next_index;
	byte unknown30[0x3c - 0x30];
};

struct s_prop_view_fields
{
	short threat_level;
	byte unknown02[0x6 - 0x2];
	short visibility_rating;
	byte unknown08[0x10 - 0x8];
	long last_seen_time;
	byte unknown14[0x18 - 0x14];
	s_path_node_position last_seen_position;
	byte unknown28[0x2c - 0x28];
	vector3f direction_to_prop;
	byte unknown38[0x3c - 0x38];
	real target_score;
	byte unknown40[0x4c - 0x40];
	bool has_search_failed;
	byte unknown4d[0x54 - 0x4d];
	real enemy_attention;
	byte unknown58[0x60 - 0x58];
	real strength_advantage;
	byte unknown64[0x68 - 0x64];
	bool is_joint_search_finished;
	bool is_search_finished;
	byte search_flags[0x6d - 0x6a];
	bool needs_joint_search_restart;
	byte unknown6e[0x70 - 0x6e];
	short search_mode;
	byte unknown72[0x78 - 0x72];
	s_path_node_position investigation_destination;
	bool is_last_position_checked;
	byte unknown89[3];
	short last_position_sight;
};

struct s_prop_state_view
{
	long observation_time;
	point3f position;
	byte unknown10[0x38 - 0x10];
	real sight_point_z;
	long vehicle_index;
	byte unknown40[0x48 - 0x40];
	s_path_node_position location;
};

s_prop_tracking_view *prop_view_get_by_index(long index);

inline s_prop_view_fields *prop_view_fields_get(long index)
{
	return (s_prop_view_fields *)prop_view_get_by_index(index);
}

inline s_prop_state_view *prop_node_state(s_prop_node_view *node)
{
	return (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)node);
}

/* the header of an object, an element of g_object_headers */
struct s_object_header_view
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_slot_object_view
{
	long tag_index;
	byte unknown004[0xc - 0x4];
	long next_object_index;
	long first_child_index;
	long parent_index;
	char parent_node;
	byte unknown019[0x30 - 0x19];
	point3f bounds_center;
	real bounds_radius;
	byte unknown040[0x70 - 0x40];
	vector3f forward;
	byte up[0x88 - 0x7c];
	vector3f velocity;
	byte angular_velocity[0xaa - 0x94];
	byte type;
	byte unknownab[0xb2 - 0xab];
	byte ai_flags;
	byte unknownb3[0xec - 0xb3];
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x100 - 0xf4];
	real recent_body_damage;
	byte unknown104[0x116 - 0x104];
	short node_matrices_offset;
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x138 - 0x130];
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x18c - 0x140];
	vector3f look_direction;
	byte unknown198[0x1fc - 0x198];
	short seat_index;
	byte unknown1fe[0x34f - 0x1fe];
	byte contact_ticks;
	byte unknown350[0x3a0 - 0x350];
	long squad_index;
	byte unknown3a4[0x3b0 - 0x3a4];
	dword blocked_seats;
	dword reserved_seats;
};

inline s_object_header_view *object_header_get(long object_index)
{
	return &((s_object_header_view *)g_object_headers->data)[object_index & 0xffff];
}

inline s_slot_object_view *object_get(long object_index)
{
	return (s_slot_object_view *)((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

struct s_checkpoint_unit_view;

/* the unit with this object index, or NULL when the object is gone or is not a unit (type 0 or 1) */
inline s_checkpoint_unit_view *unit_try_and_get(long object_index)
{
	s_object_header_view *header = (s_object_header_view *)datum_get_inlined(g_object_headers, object_index);
	s_checkpoint_unit_view *result = NULL;

	if (header && ((1 << header->type) & 3))
		result = (s_checkpoint_unit_view *)header->object;
	return result;
}

/* the node matrices of an object start node_matrices_offset bytes into it */
inline transform4x3f *object_node_matrix(s_slot_object_view *object, long node)
{
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node;
}

/* the object's forward vector in world space */
inline void object_get_forward(long object_index, vector3f *forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->parent_node), &object->forward, forward);
}

/* the relations between teams (game_allegiances.cpp) */
bool bit_vector_has_bit(const dword *flags, long bit);
bool game_engine_is_opposing_team(short a, short b);
bool game_is_team_hostile(short team_a, short team_b);

struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_game_allegiance_globals;

/* the part of g_game_allegiance_globals that team_is_enemy reads: a bit for each pair of teams at peace */
struct s_allegiance_view
{
	byte unknown00[0xc4];
	dword peace_bits[8];
};

/* The same test as game_is_team_hostile, in a copy of its own to match the original's code. In the campaign
   (state 1) teams are enemies unless they are at peace, in multiplayer (state 2) the game engine decides. A
   team that is NONE is everyone's enemy. */
static inline bool team_is_enemy(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long mode = g_current_game_options->state;

	if (mode == 1)
	{
		if (team_a >= 0 && team_a < 16 && team_b >= 0 && team_b < 16)
		{
			long bit = team_a * 16 + team_b;
			result = !bit_vector_has_bit(((s_allegiance_view *)g_game_allegiance_globals)->peace_bits, bit);
		}
	}
	else if (mode == 2)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

/* the target that the actors of a joint share */
struct s_actor_joint_target
{
	long object_or_leader_index;
	long partner_or_object_index;
	union
	{
		long prop_index;
		point3f point;
	};
	short sighting_type;
	byte unknown16[2];
};

/* a joint (an element of g_joint_states), as the behaviors read its leader and target */
struct s_actor_joint_state
{
	byte unknown00[4];
	long leader_index;
	byte unknown08[0x80 - 0x8];
	s_actor_joint_target target;
	byte unknown98[0xbc - 0x98];
};

/* a clump of actors (an element of g_clumps), linked through next_index in s_actor_view */
struct s_actor_clump
{
	byte unknown00[0x10];
	short member_count;
	byte unknown12[0x18 - 0x12];
	long first_actor_index;
	byte unknown1c[0xa];
	short state;
	byte unknown28[0x50 - 0x28];
};

/* the joint with this index */
inline s_actor_joint_state *element_502424_get(long index)
{
	return (s_actor_joint_state *)(g_joint_states->data + (index & 0xffff) * sizeof(s_actor_joint_state));
}

/* the clump with this index */
inline s_actor_clump *element_502420_get(long index)
{
	return (s_actor_clump *)(g_clumps->data + (index & 0xffff) * sizeof(s_actor_clump));
}

inline s_prop_node_view *prop_node_get(long index)
{
	return (s_prop_node_view *)(g_prop_references->data + (index & 0xffff) * sizeof(s_prop_node_view));
}

inline s_prop_view_fields *prop_node_view(s_prop_node_view *node)
{
	return (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
}

/* a target of the actor: a point, a direction or an object */
union u_actor_target
{
	point3f point;
	vector3f vector;
	long object_index;
};

/* a point the actor moves to or aims at (16 bytes) */
typedef s_path_node_position s_actor_point_target;

/* the actor's part in regrouping after combat (actor_behavior_postcombat.cpp) */
struct s_actor_flags314
{
	dword has_started_regrouping : 1;
	dword was_chosen_for_regrouping : 1;
	dword unknown : 30;
};

/* a step of the actor's path (path_entries in s_actor_view) */
struct s_actor_point_entry
{
	byte unknown00[0xc];
	s_path_node_position point;
};

/* The actor (an element of g_actors, 0x888 bytes), as the behaviors see it. slots holds its running
   behaviors, one for each level, and current is the deepest level in use. memory holds its invitations to
   joint behaviors. times are the game times at which its timers were last set, or NONE; a child of a group
   can wait for one of the timers (s_slot_child). */
struct s_actor_view
{
	byte unknown000[0x4 - 0x0];
	short behavior_class;
	byte unknown006[0x7 - 0x6];
	bool is_swarm;
	byte needs_reactivation;
	bool receives_updates;
	byte is_unassigned[0x18 - 0xa];
	long unit_index;
	byte perception_index[0x20 - 0x1c];
	long next_actor_index;
	short team;
	byte unknown026[0x30 - 0x26];
	long squad_index;
	byte unknown034[0x40 - 0x34];
	bool can_update_path;
	byte unknown041[0x54 - 0x41];
	long character_index;
	long first_prop_index;
	byte tracked_prop_indices[0x7c - 0x5c];
	long clump_object_index;
	long next_index;
	short activity_mode;
	union
	{
		short alert_state;
		byte unknown086_byte;
	};
	byte alert_decay_ticks[0x90 - 0x88];
	s_slot slots[4];
	short current;
	byte unknown192[0x194 - 0x192];
	s_slot_memory_entry memory[4];
	byte unknown1c4[0x1e8 - 0x1c4];
	long times[14];
	bool is_searching;
	bool can_share_sightings;
	byte is_retreat_blocked;
	bool is_close_approach_enabled;
	byte avoids_vehicles;
	bool is_pursuing_aggressively;
	bool has_handled_pursuit_action;
	bool has_reached_firing_position;
	bool is_perception_suppressed;
	byte is_flying;
	bool has_deployable_weapon;
	byte unknown22b[0x238 - 0x22b];
	point3f position;
	byte unknown244[0x258 - 0x244];
	vector3f velocity;
	bool is_airborne;
	byte unknown265;
	byte is_driver;
	byte is_passenger;
	byte is_gunner;
	byte is_in_boarding_seat;
	byte unknown26a[2];
	long vehicle_index;
	short steering_mode;
	byte unknown272[0x274 - 0x272];
	long weapon_holder_index;
	byte has_cached_location[0x27c - 0x278];
	s_location_view location;
	vector3f forward;
	byte unknown29c[0x2d0 - 0x29c];
	real body_vitality;
	real shield_vitality;
	byte vitality_losses[0x2e8 - 0x2d8];
	long last_vehicle_index;
	short last_seat_index;
	byte vehicle_memory_ticks[0x2f0 - 0x2ee];
	bool was_vehicle_overturned;
	byte unknown2f1;
	short seat_reentry_delay_ticks;
	byte vehicle_exit_delay_ticks[0x2f8 - 0x2f4];
	long vehicle_crouch_start_time;
	long last_casualty_time;
	long transition_object_index;
	byte unknown304[0x314 - 0x304];
	s_actor_flags314 postcombat_regroup_flags;
	byte unknown318[0x31c - 0x318];
	short attention_player_index;
	short player_attention_ticks;
	byte player_attention_loss_ticks[0x328 - 0x320];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long prop_index;
	byte unknown33c[0x344 - 0x33c];
	long threat_prop_index;
	long sight_blocker_index;
	byte unknown34c[0x354 - 0x34c];
	bool reduces_target_bonus;
	byte unknown355[0x358 - 0x355];
	short hazard_type;
	byte unknown35a[0x35e - 0x35a];
	bool is_hazard_attached;
	byte unknown35f[0x360 - 0x35f];
	long hazard_object_index;
	byte unknown364[0x368 - 0x364];
	long hazard_prop_index;
	real hazard_radius;
	point3f hazard_position;
	vector3f hazard_velocity;
	byte predicted_hazard_position[0x398 - 0x388];
	real hazard_midpoint_distance_squared;
	real hazard_bounds_radius;
	byte unknown3a0[0x3b0 - 0x3a0];
	short surprise_level;
	byte unknown3b2[0x3b4 - 0x3b2];
	long surprise_prop_index;
	bool has_pending_impulse;
	byte unknown3b9[0x3bc - 0x3b9];
	real impulse_magnitude;
	vector3f impulse_direction;
	long support_ally_index;
	short support_behavior_type;
	short support_dialogue_type;
	byte unknown3d4[0x3d8 - 0x3d4];
	real smoothed_threat;
	byte firing_line_flags[0x3e0 - 0x3dc];
	short firing_line_crouch_ticks;
	short unknown3e2;
	byte can_cross_broken_surfaces[0x3e8 - 0x3e4];
	long last_vehicle_charge_time;
	byte unknown3ec[0x3f0 - 0x3ec];
	bool can_reuse_firing_position;
	bool unknown3f1;
	bool uses_search_areas;
	byte unknown3f3[0x3fe - 0x3f3];
	short position_history_index;
	s_reference_entry firing_position_history[4];
	s_reference claimed_firing_position;
	short aiming_mode;
	byte unknown41e[0x420 - 0x41e];
	short aiming_direction_type;
	byte unknown422[0x424 - 0x422];
	u_actor_target aiming_target;
	short looking_mode;
	byte unknown432[0x434 - 0x432];
	short looking_direction_type;
	byte unknown436[0x438 - 0x436];
	u_actor_target looking_target;
	short unknown444;
	byte unknown446[0x449 - 0x446];
	bool should_crouch_at_rest;
	bool should_crouch_while_moving;
	byte animation_mode_flags[0x44d - 0x44b];
	bool requests_precise_facing;
	byte unknown44e[0x450 - 0x44e];
	dword requested_animation_mode;
	byte axis_override[0x456 - 0x454];
	bool has_direct_movement;
	byte unknown457[0x458 - 0x457];
	vector3f direct_movement_vector;
	bool has_pending_jump;
	bool uses_preparation_animation;
	bool has_jump_direction;
	byte unknown467[0x468 - 0x467];
	s_path_node_position jump_parameters;
	byte steering_overrides[0x480 - 0x478];
	bool should_stop_moving;
	byte should_weave;
	bool can_flight_boost;
	bool uses_half_throttle;
	bool allows_idle_animation;
	bool allows_moving_idle_animation;
	byte unknown486[0x488 - 0x486];
	bool wants_to_fire;
	byte firing_override_flags[0x48c - 0x489];
	bool has_point_target;
	byte unknown48d[0x490 - 0x48d];
	union
	{
		struct
		{
			point3f requested_target_point;
			short target_output_index;
		};
		s_path_node_position unknown490_point;
	};
	bool ignores_visibility;
	bool wants_weapon_lowered;
	bool wants_weapon_raised;
	byte unknown4a3;
	byte swarm_order_type;
	byte swarm_target_type;
	byte unknown4a6[0x4a8 - 0x4a6];
	long swarm_target_index;
	short goal_type;
	bool can_pass_through;
	byte unknown4af[0x4b0 - 0x4af];
	real pass_through_speed;
	real speed_scale;
	s_path_node_position goal_target;
	long goal_sector_index;
	real arrival_radius_override;
	real prop_radius;
	bool has_pass_direction;
	bool has_facing_override;
	byte unknown4d6[0x4d8 - 0x4d6];
	vector3f goal_facing;
	long target_object_index;
	bool is_cover_goal;
	byte unknown4e9[0x504 - 0x4e9];
	short route_status;
	bool has_attempted_path_search;
	byte unknown507[0x50c - 0x507];
	bool has_valid_path;
	byte unknown50d[0x510 - 0x50d];
	s_path_node_position path_destination;
	byte path_destination_sector_index[0x524 - 0x520];
	real path_destination_gap;
	byte path_start[0x539 - 0x528];
	char path_count;	/* how many of path_entries are in use */
	char path_index;
	byte unknown53b;
	s_actor_point_entry path_entries[4];
	long blocking_object_index;
	short obstacle_action;
	byte is_goal_obstructed[0x5b4 - 0x5b2];
	short path_exclusion_mask;
	short saved_link_count;
	byte unknown5b8[0x5d0 - 0x5b8];
	bool is_moving;
	byte unknown5d1;
	bool has_reached_waypoint;
	bool is_steering_blocked;
	bool is_crouching;
	byte unknown5d5;
	short movement_axis;
	bool is_stuck;
	byte unknown5d9;
	short stuck_ticks;	/* ticks in which the actor has stayed within 0.03 of stuck_reference_position */
	point3f stuck_reference_position;
	short isolated_search_count;
	byte unknown5ea[0x5ec - 0x5ea];
	vector3f path_direction;
	vector3f unknown5f8;
	bool unknown604;
	bool has_movement_override;
	byte unknown606[0x61e - 0x606];
	short movement_pause_ticks;
	short unknown620;
	bool unknown622;
	byte unknown623;
	real unknown624;
	real unknown628;
	real unknown62c;
	real unknown630;
	long unknown634;
	s_path_node_position unknown638;
	vector3f unknown648;
	byte unknown654[0x656 - 0x654];
	short flight_steering_mode;
	byte unknown658[0x684 - 0x658];
	short unknown684;
	short unknown686;
	byte unknown688[0x6c8 - 0x688];
	long unknown6c8;
	bool unknown6cc;
	byte unknown6cd[0x6d1 - 0x6cd];
	bool can_look_freely;
	bool requires_precise_facing;
	byte unknown6d3;
	vector3f reference_facing;
	byte unknown6e0[0x6fa - 0x6e0];
	short unknown6fa;
	dword weapon_status_flags;
	byte unknown700[0x70a - 0x700];
	short remaining_charge_count;
	byte unknown70c[0x710 - 0x70c];
	long firing_pattern_blend;
	byte unknown714[0x7c0 - 0x714];
	real outgoing_damage_scale;
	byte unknown7c4[0x7f8 - 0x7c4];
	long unknown7f8;
	long animation_mode;
	byte unknown800[0x810 - 0x800];
	union
	{
		struct
		{
			dword unknown0 : 13;
			dword bit13 : 1;
			dword unknown14 : 18;
		} unknown810;
		dword unit_action_requests;
	};
	vector3f movement;
	byte unknown820[0x858 - 0x820];
	long first_command_script_index;
	long command_script_index;	/* the command script that the actor runs, or NONE */
	byte unknown860[0x888 - 0x860];
};

/* whether two references are the same (compared as one dword) */
#define REFERENCE_EQUAL(a, b) (*(long *)&(a) == *(long *)&(b))

/* the ai's two scratch buffers (ai.cpp); get returns NULL when both are in use */
byte *ai_scratch_buffer_get(void);
void ai_scratch_buffer_release(byte *address);

/* the slot whose state a callback works on, or NULL; written this way to match the original's code */
inline s_slot *slot_state_get(s_slot *slot)
{
	if (slot)
		return slot;
	return NULL;
}

inline s_actor_view *actor_get(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
}

/* walks the actors of a clump: next_index starts as the clump's first_actor_index, and index is the actor
   that element_502420_member_next returned last */
struct s_clump_member_iterator
{
	long index;
	long next_index;
};

inline s_actor_view *element_502420_member_next(s_clump_member_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_index;
	}
	return member;
}

/* Clears the actor's movement goal and its path, for the start of a behavior. The second lookup of the actor
   is there to match the original's code. */
inline void actor_reset_state(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *movement_actor = actor_get(actor_index);

	actor->has_valid_path = false;
	actor->blocking_object_index = NONE;
	actor->obstacle_action = NONE;
	actor->path_exclusion_mask = 0;
	actor->saved_link_count = 0;
	movement_actor->goal_type = 0;
	movement_actor->route_status = 0;
}

/* functions of other files that the behaviors call */

long unit_seat_find_seated_child(long unit_index, short seat_index);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
bool __stdcall actor_set_prop_goal(long actor_index, long prop_index, real distance, bool unknown);
bool command_script_point_is_valid(long reference);
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);
void actor_update_path_location(long actor_index);

#endif
