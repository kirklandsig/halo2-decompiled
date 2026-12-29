/* The game engine that Capture the Flag and Assault share (c_ctf_assault_engine), the state it keeps during a
   match (s_ctf_assault_state) and the update that the host sends to clients (s_ctf_globals_update).
   They cover where flags and bombs start, how carriers score and which objectives keep a round in overtime.
   A game engine is the rules of a multiplayer game type. In the names, ctf often stands for both game types. */

#ifndef CTF_ASSAULT_ENGINE_H
#define CTF_ASSAULT_ENGINE_H

#include "simulation_types.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_shared_rules.h"
#include "simulation_object_state.h"
#include "game_engine_globals_update.h"

enum
{
	k_base_goal_count = 2,
	k_planter_triple_count = 3
};

/* The players who planted the bombs of three objective slots, as player indices.
   Three triples cover all nine objective slots. The host sends them together, replacing player
   indices with player slots. NONE means the slot has no recorded planter. */
struct s_bomb_planter_triple
{
	long first;
	long second;
	long third;
};

/* Each flag or bomb in the match has one byte of state. Only bombs can be planted or fully charged.
   A carrier charges a bomb in an arming zone, the area around a goal of another team.
   A fully charged bomb is armed and can be planted. */
struct s_slot_flags
{
	byte is_away_from_home : 1;
	byte is_planted : 1;
	byte has_eligible_player_nearby : 1;
	byte is_fully_charged : 1;
	byte unused : 4;
};

/* The upright cylinder around a goal, in world units from the goal's marker. In Assault it is the arming zone for
   carriers of other teams, and its radius is that of the ring drawn on the ground. ctf_compute_goal_bounds works it
   out from the other markers of the goal. */
union s_goal_bounds
{
	real n[k_real_axis_count]; /* The form of point3f, which keeps the code the same. Nothing reads the values by index. */
	struct
	{
		real radius;
		real below; /* how far it reaches down from the marker */
		real above;
	};
};
CHECK_SIZE(s_goal_bounds, 0xc);

/* The state of a Capture the Flag or Assault match: the markers of each base, the timers and flags of each
   item, the defending team and overtime. It lies at the start of the match's game type state, and
   g_ctf_objective_table points to it.
   Map bases have spawn and goal markers. Item slots belong to teams 0 through 7 or the neutral side (8). */
struct s_ctf_assault_state
{
	bool initialized;
	byte unknown01;
	/* Map marker indices by base. Missing markers are NONE. */
	short spawn_markers[s_game_engine_globals::k_team_designator_count];
	short first_goal_markers[s_game_engine_globals::k_team_designator_count];
	short second_goal_markers[s_game_engine_globals::k_team_designator_count];
	/* Where a neutral item starts: the first spawn of any base that suits the team mode, or NONE. */
	long neutral_spawn_marker_index;
	/* First those of each base's first goal, then those of its second. */
	s_goal_bounds bounds[k_base_goal_count][s_game_engine_globals::k_team_designator_count];

	short seconds_left[k_objective_slot_count];  /* until return or detonation, NONE while idle */
	short ticks_left_in_second[k_objective_slot_count];
	/* One short per slot counts time away from home without a carrier or an eligible player nearby. */
	short unattended_ticks[k_objective_slot_count];
	byte unknown14a[2];
	/* The player with the most kills on the item's team, or overall for a neutral item. NONE without one. */
	long top_scorers[k_objective_slot_count];
	union
	{
		byte flags[k_objective_slot_count];
		s_slot_flags flag_bits[k_objective_slot_count];
	};
	byte unknown179[3];
	union
	{
		s_bomb_planter_triple triples[k_planter_triple_count];
		long bomb_planters[k_objective_slot_count];
	};
	/* The charge so far, NONE before it starts. An armed bomb can lose it and stays armed. */
	short charge_ticks[k_objective_slot_count];
	byte unknown1b2[2];
	long warning_ticks[k_variant_player_limit];  /* must pass this tick to repeat a blocked action warning */
	long defending_team;  /* When a round starts, moves on to the next team with players, if there is one, in
	                         every team mode. It is the sole defender in single-defender games. Base assignment
	                         normally starts with it. */
	byte unknown1f8[4];
	bool can_extend_round;  /* If the variant allows overtime, a carried item or a planted bomb keeps play going.
	                           So does a player within pickup range of an item that the player's team can carry,
	                           even when the item is at home. */
	byte unknown1fd[3];
	long overtime_ticks;  /* extra time remaining, none at zero or below */
	word is_drop_event_suppressed;  /* set during a return or plant */
	byte unknown206[2];
};
CHECK_SIZE(s_ctf_assault_state, 0x208);
CHECK_OFFSET(s_ctf_assault_state, seconds_left, 0x114);
CHECK_OFFSET(s_ctf_assault_state, unattended_ticks, 0x138);
CHECK_OFFSET(s_ctf_assault_state, top_scorers, 0x14c);
CHECK_OFFSET(s_ctf_assault_state, flags, 0x170);
CHECK_OFFSET(s_ctf_assault_state, charge_ticks, 0x1a0);

/* The parts of s_ctf_globals_update that the host sends on their own, after the shared parts of every game type
   (game_engine_globals_update.h). game_engine_globals_mark_changed takes these masks. The reset timers are
   seconds_left, the seconds until an item returns or a planted bomb detonates. The arming timers are charge_ticks,
   the bomb charge, and the weapon flags are slot_flags. */
enum
{
	_ctf_defending_team_bit = k_match_update_field_count,
	_ctf_swap_timer_bit,
	_ctf_reset_timers_bit,
	_ctf_arming_timers_bit,
	_ctf_weapon_flags_bit,
	_ctf_bomb_planters_bit,
	k_ctf_field_count,
	k_ctf_update_defending_team_mask = 1 << _ctf_defending_team_bit,
	k_ctf_update_swap_timer_mask = 1 << _ctf_swap_timer_bit,
	k_ctf_update_reset_timers_mask = 1 << _ctf_reset_timers_bit,
	k_ctf_update_arming_timers_mask = 1 << _ctf_arming_timers_bit,
	k_ctf_update_weapon_flags_mask = 1 << _ctf_weapon_flags_bit,
	k_ctf_update_bomb_planters_mask = 1 << _ctf_bomb_planters_bit
};

/* The match state that the host sends to clients in Capture the Flag and Assault.
   It starts with the shared state (game_engine_globals_update.h). Flags and bombs have one slot per team plus the
   neutral slot. seconds_left counts down to a return or detonation, charge_ticks holds the bomb charge
   and slot_flags uses the bits of s_slot_flags. NONE means no timer or no planter.
   The host sends the bomb planters as player slots, all nine together. flag_swap_timer stays zero. No rule uses it. */
struct s_ctf_globals_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	long defending_team;
	dword flag_swap_timer;
	short seconds_left[k_objective_slot_count];
	short charge_ticks[k_objective_slot_count];
	byte slot_flags[k_objective_slot_count];
	byte unknown59[3];
	union
	{
		s_bomb_planter_triple triples[k_planter_triple_count];
		long bomb_planters[k_objective_slot_count];  /* player slots */
	};
	byte unused_byte_80;  /* Cleared at startup, never sent or read. */
	byte unknown81[3];
};
CHECK_OFFSET(s_ctf_globals_update, defending_team, 0x24);
CHECK_OFFSET(s_ctf_globals_update, bomb_planters, 0x5c);
CHECK_SIZE(s_ctf_globals_update, 0x84);

/* The rules of Capture the Flag and Assault. The two modes share the same engine and choose their rules from
   the current variant. ctf_assault.cpp has most of the methods, ctf_carrier_scoring.cpp has update_player and
   ctf_touch_return.cpp has on_player_at_objective.
   A distributed client is a machine that leaves the rules of a network game to the host. */
class c_ctf_assault_engine : public c_game_engine
{
public:
	virtual long get_type();
	/* Finds the spawn and goal markers, clears the item timers and always returns true. */
	virtual bool set_up_for_map();
	/* Returns true if the base has a spawn marker or a first goal marker. */
	virtual bool can_use_base(long base_index);
	/* Welcomes a player who has a team. In a game with one defending team, it also names that team. */
	virtual void on_player_ready(long player_index);
	/* Creates the flags or bombs, except on a distributed client. In a game with one defending team,
	   it chooses that team first. */
	virtual void on_game_started();
	/* Draws rings at opposing teams' goals in Assault. The player's team must have a bomb
	   unless the game uses a neutral bomb. Only teams with players get rings. */
	virtual void draw_objective_markers(long player_index);
	/* Draws the local user's HUD markers. Carriers and teammates riding with them see scoring goals.
	   An item that the user's team carries has no marker of its own. Its icon goes on the carrier's player
	   marker, if there is one. All other enemy flags and friendly bombs show regardless of the marker
	   setting. The setting controls the remaining items. */
	virtual void draw_player_hud(long local_user_index);

	/* Runs one tick for a player with a flag or bomb in hand: weakens active camouflage without the bonus
	   for it, charges a bomb in the arming zone, and captures a flag or plants an armed bomb at a goal.
	   In multi-flag games the variant can require the carrier's own flag to be in play and at home for a
	   capture. Distributed clients skip all of this. */
	virtual void update_player(long player_index);
	/* Returns true if a round is active and the game type allows the pickup. It bars friendly flags,
	   opposing bombs and planted bombs. The caller checks every other rule.
	   With NONE for either index only the round counts. */
	virtual bool can_pick_up_objective(long player_index, long object_index);
	/* Handles a player touching a friendly flag or an opposing bomb away from home.
	   Touch return sends the item home if it has a spawn marker. Returning a planted bomb detonates it
	   and can score a point for the planter. Distributed clients leave returns to the host.
	   The finish countdown disables returns. If touch return is off, the player can
	   receive a warning instead. Ignores neutral items. */
	virtual void on_player_at_objective(long player_index, long object_index);
	/* During a round, checks the items, advances their timers and tests for overtime. If the sole defending
	   team has no players left, the round ends without a winner. Distributed clients only update HUD
	   warnings. */
	virtual void update();
	/* Returns the player's speed multiplier. Carriers get 0.75, 1 or 1.25 according to the
	   variant. Other players get 1. */
	virtual real get_player_speed_multiplier(long player_index);
	/* Returns the player that top_scorers has for the item's slot, or NONE. */
	virtual long get_objective_top_scorer(long object_index);
	/* Gives a new flag or bomb the color of its team, or the neutral color. */
	virtual void on_objective_registered(long object_index);
	/* Marks the slot of a flag or bomb as away from home and not planted and stops the return timer or fuse.
	   Announces the pickup if the unit has a player. Only a pickup at home counts toward the
	   carrier's statistics. Distributed clients skip this update. */
	virtual void on_objective_picked_up(long object_index, long unit_index);
	/* Starts the return timer of an item away from home and clears that of an item at home. A dropped bomb
	   can lose its charge ticks, but an armed bomb stays armed until it returns home.
	   Distributed clients skip this update. */
	virtual void on_objective_dropped(long object_index, long unit_index);

	/* Returns the ticks left in the round, including overtime. The clock stays unchanged until
	   the last five seconds, when the larger of the clock and overtime wins. In that window,
	   when updates_overtime is set, the variant and allows_overtime must both permit extra time
	   or the overtime clock clears. */
	virtual long get_round_ticks_remaining(long ticks, bool updates_overtime, bool allows_overtime);
	/* Returns the first team to consider when assigning bases, normally the defender.
	   The map can request a search for the first team with players instead.
	   The search checks teams 0 through 6 and returns NONE if none has players. */
	virtual long get_first_team();
	/* Records a carrier kill and awards a medal to the player who gets credit for it. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award);
	/* Returns the announcement event for a credited kill of a flag or bomb carrier.
	   Returns NONE for any other death. */
	virtual long get_kill_event(long killer, long victim, bool kill_uncredited);
	/* Returns true if the spawn zone may influence where the player spawns. Its conditions can ask for the
	   item of the player's team, or of the sole defender, to be at home or away. A missing item meets
	   them all. */
	virtual bool meets_objective_conditions(long player_index, long spawn_zone_address);
	/* Returns true only for selector zero. The purpose of the selector is unknown. */
	virtual bool accepts_selector(long selector);
	/* Returns true if the player has the requested bonus. The variant controls camouflage,
	   extra damage and damage resistance for carriers. The shared rules decide for other players. */
	virtual bool player_has_bonus(long player_index, long bonus_type);
	/* When a round starts, moves the defense on to the next team and clears overtime. Except on a distributed
	   client, it also assigns the bases and creates the flags and bombs anew. */
	virtual void on_round_state_changed(long round_state);
	/* Returns the message for a carrier who has a team, or NONE. Always lets a shared message replace it. */
	virtual long get_player_status_message(long player_index, byte *allow_shared_message);

	virtual long get_simulation_entity_type() { return _simulation_entity_ctf_globals; }
	/* Repairs the objectives when this machine takes over as host or goes on alone with a saved network game.
	   Removes duplicate and inactive items, creates missing items and marks carried
	   or displaced items as away from home. */
	virtual void on_authority_transfer();
	/* Initializes a client update for flags or bombs.
	   Return timers, fuse timers and bomb planters start at NONE. Charge ticks start at zero.
	   shared_state points to the start of a full s_ctf_globals_update.
	   This method and the next two ignore state_size. */
	virtual void initialize_mode_state(long state_size, s_match_state_update *shared_state);
	/* Copies the requested match and objective fields that changed into the client's update and leaves only
	   their bits in the mask. The flag swap timer never counts as changed. */
	virtual void build_mode_update(dword *flags, long state_size, long update_address);
	/* Applies the selected match and objective fields except the flag swap timer and returns true.
	   Planter slots become player indices, with NONE for empty slots. */
	virtual bool apply_mode_update(dword flags, long state_size, long update_address);
};

extern s_ctf_assault_state *g_ctf_objective_table;

#endif
