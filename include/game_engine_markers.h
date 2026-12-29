/* The game engine that Capture the Flag and Assault share (c_ctf_assault_engine), the state it keeps during a
   match (s_slot_table) and the update that the host sends to clients (s_ctf_globals_update).
   They cover where flags and bombs start, how carriers score and which objectives keep a round in overtime. */

#ifndef GAME_ENGINE_MARKERS_H
#define GAME_ENGINE_MARKERS_H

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
struct s_long_triple
{
	long first;
	long second;
	long third;
};

/* Each flag or bomb in the match has one byte of state. Only bombs can be planted or fully charged.
   A bomb charges while its carrier is in an arming zone, the area around a goal of another team.
   A fully charged bomb is armed and can be planted. */
struct s_slot_flags
{
	byte is_away_from_home : 1;
	byte is_planted : 1;
	byte has_eligible_player_nearby : 1;
	byte is_fully_charged : 1;
	byte unused : 4;
};

/* The upright cylinder around a goal, in world units from the goal's marker. In Assault a carrier inside it charges
   the bomb, and its radius is that of the ring drawn on the ground. ctf_compute_goal_bounds sets it. */
union s_goal_bounds
{
	real n[k_real_axis_count]; /* The form of point3f, which keeps the code the same. Nothing reads the values by index. */
	struct
	{
		real radius;
		real below;
		real above;
	};
};
CHECK_SIZE(s_goal_bounds, 0xc);

/* The state of a Capture the Flag or Assault match: the markers of each base, the timers and flags of each
   item, the defending team and overtime. It lies at the start of the match's game type state.
   Map bases have spawn and goal markers. Item slots belong to teams 0 through 7 or the neutral side (8). */
struct s_slot_table
{
	bool initialized;
	byte unknown01;
	/* Map marker indices by base. Missing markers are NONE. */
	short spawn_markers[s_game_engine_globals::k_team_designator_count];
	short first_goal_markers[s_game_engine_globals::k_team_designator_count];
	short second_goal_markers[s_game_engine_globals::k_team_designator_count];
	long neutral_spawn_marker_index;  /* NONE if the map has no neutral spawn */
	s_goal_bounds bounds[k_base_goal_count][s_game_engine_globals::k_team_designator_count];

	short seconds_left[k_objective_slot_count];  /* until return or detonation, NONE while idle */
	short ticks_left_in_second[k_objective_slot_count];
	/* One short per slot counts time away from home without a carrier or an eligible player nearby. */
	short unattended_ticks[k_objective_slot_count];
	byte unknown14a[2];
	long top_scorers[k_objective_slot_count];  /* most kills on the team, or overall for a neutral item */
	union
	{
		byte flags[k_objective_slot_count];
		s_slot_flags flag_bits[k_objective_slot_count];
	};
	byte unknown179[3];
	union
	{
		s_long_triple triples[k_planter_triple_count];
		long bomb_planters[k_objective_slot_count];
	};
	short charge_ticks[k_objective_slot_count];  /* NONE for no charge */
	byte unknown1b2[2];
	long warning_ticks[k_variant_player_limit];  /* must pass this tick to repeat a blocked action warning */
	long defending_team;  /* Moves to the next team with players when a round starts, in every team mode.
	                         It is the sole defender in single-defender games. Base assignment normally
	                         starts with it. */
	byte unknown1f8[4];
	bool can_extend_round;  /* A carried item or a planted bomb can keep play going.
	                           So can a player whose team can carry the item if the player is
	                           within pickup range, even when the item is at home. */
	byte unknown1fd[3];
	long overtime_ticks;  /* extra time remaining */
	word is_drop_event_suppressed;  /* set during a return or plant */
	byte unknown206[2];
};
CHECK_SIZE(s_slot_table, 0x208);
CHECK_OFFSET(s_slot_table, seconds_left, 0x114);
CHECK_OFFSET(s_slot_table, unattended_ticks, 0x138);
CHECK_OFFSET(s_slot_table, top_scorers, 0x14c);
CHECK_OFFSET(s_slot_table, flags, 0x170);
CHECK_OFFSET(s_slot_table, charge_ticks, 0x1a0);

/* The parts of s_ctf_globals_update that the host sends on their own, after the shared parts of every game type
   (game_engine_globals_update.h). game_engine_globals_mark_changed takes these masks. The reset timers are
   seconds_left, the seconds to a flag return or bomb detonation. The arming timers are charge_ticks, the bomb
   charge, and the weapon flags are slot_flags. */
enum
{
	_ctf_defending_team_bit = k_match_update_field_count,
	_ctf_swap_timer_bit,
	_ctf_reset_timers_bit,
	_ctf_arming_timers_bit,
	_ctf_weapon_flags_bit,
	_ctf_bomb_placers_bit,
	k_ctf_field_count,
	k_ctf_update_defending_team_mask = 1 << _ctf_defending_team_bit,
	k_ctf_update_swap_timer_mask = 1 << _ctf_swap_timer_bit,
	k_ctf_update_reset_timers_mask = 1 << _ctf_reset_timers_bit,
	k_ctf_update_arming_timers_mask = 1 << _ctf_arming_timers_bit,
	k_ctf_update_weapon_flags_mask = 1 << _ctf_weapon_flags_bit,
	k_ctf_update_bomb_placers_mask = 1 << _ctf_bomb_placers_bit
};

/* The match state that the host sends to clients in Capture the Flag and Assault.
   Each game mode starts with the shared settings. Flags and bombs have one slot per team plus the
   neutral slot. seconds_left counts down to a return or detonation, charge_ticks holds the bomb charge
   and slot_flags uses the bits of s_slot_flags. NONE means no timer or no planter.
   The host converts bomb planters to player slots in triples. The packet carries all nine slots
   together, encoding NONE as zero for each missing planter. The flag swap timer starts at zero
   and travels as 16 unsigned bits. The client ignores it when applying the update. */
struct s_ctf_globals_update
{
	s_game_engine_globals_update globals;
	word shared_settings_tail;
	long defensive_team;  /* defending_team in s_slot_table */
	dword flag_swap_timer;
	short seconds_left[k_objective_slot_count];
	short charge_ticks[k_objective_slot_count];
	byte slot_flags[k_objective_slot_count];
	byte unknown59[3];
	union
	{
		s_long_triple triples[k_planter_triple_count];
		long bomb_placers[k_objective_slot_count];  /* bomb_planters in s_slot_table, as player slots */
	};
	byte unused_byte_80;  /* Cleared at startup, never sent or read. */
	byte unknown81[3];
};
CHECK_OFFSET(s_ctf_globals_update, defensive_team, 0x24);
CHECK_OFFSET(s_ctf_globals_update, bomb_placers, 0x5c);
CHECK_SIZE(s_ctf_globals_update, 0x84);

/* The rules of Capture the Flag and Assault. The two modes share the same engine and choose their rules from
   the current variant. ctf_assault.cpp has most of the methods, ctf_carrier_scoring.cpp has update_player and
   ctf_touch_return.cpp has on_player_at_objective. */
class c_ctf_assault_engine : public c_game_engine
{
public:
	virtual long get_type();
	/* Finds the spawn and goal markers, clears the item timers and always returns true. */
	virtual bool initialize_for_map();
	/* Returns true if the base has a spawn marker or a first goal marker. */
	virtual bool can_use_base(long base_index);
	/* Welcomes a player who has a team and announces the sole defender if there is one. */
	virtual void on_player_ready(long player_index);
	/* Creates the objectives on the host or in a local game. In a game with one defending team,
	   it chooses that team first. */
	virtual void on_game_started();
	/* Draws rings at opposing teams' goals in Assault. The player's team must have a bomb
	   unless the game uses a neutral bomb. Only teams with players get rings. */
	virtual void draw_objective_markers(long player_index);
	/* Shows scoring goals to carriers and teammates in the same vehicle. Friendly carriers have an
	   item icon on their marker. Otherwise enemy flags and friendly bombs show on the local user's
	   HUD regardless of the marker setting. The setting controls the remaining items. */
	virtual void draw_player_hud(long local_user_index);

	/* Updates bomb charge and lets a carrier capture a flag or plant an armed bomb at a goal.
	   An unarmed bomb loses three charge ticks per tick outside the arming zone.
	   A fully charged bomb can be planted on the next tick. In multi-flag games the home-flag rule
	   blocks scoring if the carrier's own flag is missing or away from home. */
	virtual void update_player(long player_index);
	/* Returns true if play is active and the player may pick up the objective.
	   During play, NONE for either index skips the restrictions against picking up friendly flags,
	   opposing bombs and planted bombs. Outside play the result is always false. */
	virtual bool can_pick_up_objective(long player_index, long object_index);
	/* Handles a player touching a friendly flag or an opposing bomb away from home.
	   Touch return sends the item home. Returning a planted bomb detonates it and can
	   score a point for the planter. Distributed clients leave returns to the host.
	   The finish countdown disables returns. If touch return is off, the player can
	   receive a warning instead. Ignores neutral items. */
	virtual void on_player_at_objective(long player_index, long object_index);
	/* Advances item timers and checks overtime. If the sole defending team has no players left,
	   the round ends without a winner. Distributed clients only update HUD warnings. */
	virtual void update();
	/* Returns the player's speed multiplier. Carriers get 0.75, 1 or 1.25 according to the
	   variant. Other players get 1. */
	virtual real get_player_speed_multiplier(long player_index);
	/* Returns the player with the most kills on the item's team, or NONE.
	   A neutral item counts all players. */
	virtual long get_objective_top_scorer(long object_index);
	/* Gives the new flag or bomb its team color. */
	virtual void on_objective_registered(long object_index);
	/* Stops the timer. Only a pickup at home counts toward the carrier's statistics. */
	virtual void on_objective_picked_up(long object_index, long unit_index);
	/* Starts the return timer away from home. A dropped bomb can lose its charge ticks, but an armed
	   bomb stays armed until it returns home. */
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
	/* Returns true if the spawn zone's applicable home or away conditions allow the spawn.
	   Checks the team's item or the sole defender's item. A missing item passes the test. */
	virtual bool meets_objective_conditions(long player_index, long spawn_zone_address);
	/* Returns true only for selector zero. The purpose of the selector is unknown. */
	virtual bool accepts_selector(long selector);
	/* Returns true if the player has the requested bonus. The variant controls camouflage,
	   extra damage and damage resistance for carriers. The shared rules decide for other players. */
	virtual bool player_has_bonus(long player_index, long bonus_type);
	/* Rotates the defending team when a round starts. */
	virtual void on_round_state_changed(long round_state);
	/* Returns the carrier message or NONE and allows a shared message to replace it. */
	virtual long get_player_status_message(long player_index, byte *allow_shared_message);

	virtual long get_simulation_entity_type() { return _simulation_entity_ctf_globals; }
	/* Repairs the objective state when this machine becomes the host.
	   Removes duplicate and inactive items, creates missing items and marks carried
	   or displaced items as away from home. */
	virtual void on_authority_transfer();
	/* Initializes a client update for flags or bombs.
	   Return timers, fuse timers and bomb planters start at NONE. Charge ticks start at zero.
	   The caller must supply a full s_ctf_globals_update through the pointer to its
	   shared settings. All three calls ignore state_size. */
	virtual void initialize_mode_state(long state_size, s_engine_settings *update_address);
	/* Copies the requested match and objective fields into the client's update.
	   Replaces the input mask with a mask of the requested fields that changed. */
	virtual void build_mode_update(dword *flags, long state_size, long update_address);
	/* Applies the selected match and objective fields and returns true unless the shared update fails.
	   The objective fields still take effect on failure. Planter slots become player indices,
	   with NONE for empty slots. */
	virtual bool apply_mode_update(dword flags, long state_size, long update_address);
};

extern s_slot_table *g_ctf_objective_table;

#endif
