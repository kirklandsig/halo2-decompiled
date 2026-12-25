/* The rules of Capture the Flag and Assault and the state of their flags and bombs, shared by
   src/ctf_assault.cpp, ctf_carrier_scoring.cpp, ctf_goal_lookup.cpp and ctf_touch_return.cpp. */

#ifndef GAME_ENGINE_MARKERS_H
#define GAME_ENGINE_MARKERS_H

#include "simulation_types.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "multiplayer_mode_classes.h"

/* An update copies the nine entries of carriers in groups of three. */
struct s_long_triple
{
	long a;
	long b;
	long c;
};

/* The state of a flag or bomb. is_planted and is_fully_charged are for bombs. The player of
   has_eligible_player_nearby is one who could take the item. */
struct s_slot_flags
{
	byte is_away_from_home : 1;
	byte is_planted : 1;
	byte has_eligible_player_nearby : 1;
	byte is_fully_charged : 1;
	byte unused : 4;
};

/* The flags or bombs of a match and the bases they belong to. The entries of a, b, c and bounds are the
   bases: a is the marker where the item starts, b and c are the markers of the two goals (NONE for none),
   and bounds has for each goal its radius (x) and how far it reaches down (y) and up (z). Item slots
   0 to 7 belong to teams and slot 8 is neutral. For each item, d counts seconds until return or detonation
   and times counts ticks left in the current second. An idle timer has d set to NONE.
   The nine shorts in unattended_ticks count ticks away from home with no carrier or eligible player nearby.
   Each entry in objects identifies the team's top scorer, or the overall top scorer for the neutral item.
   Each entry in carriers identifies the player who planted the bomb, or NONE.
   The entries in e track bomb charge in ticks, with NONE for no charge. Before the bomb is fully charged,
   the carrier loses three ticks of charge per tick outside the arming zone.
   player_times holds the tick each player must pass before another warning about a refused score or return.
   overtime_ticks is the extra time left at the end of a round. */
struct s_slot_table
{
	bool initialized;
	byte unknown01;
	short a[9];
	short b[9];
	short c[9];
	long neutral_spawn_marker_index;
	point3f bounds[2][9];
	short d[9];
	short times[9];
	byte unattended_ticks[0x14c - 0x138];
	long objects[9];
	union
	{
		byte flags[9];
		s_slot_flags flag_bits[9];
	};
	byte unknown179[3];
	union
	{
		s_long_triple triples[3];
		long carriers[9];
	};
	short e[9];
	byte unknown1b2[2];
	long player_times[16];
	long defending_team;
	byte unknown1f8[4];
	bool can_extend_round;
	byte unknown1fd[3];
	long overtime_ticks;
	word is_drop_event_suppressed;
	byte unknown206[2];
};

extern s_slot_table *g_ctf_objective_table;

/* The rules shared by Capture the Flag and Assault. */
class c_game_engine_markers : public c_game_engine
{
public:
	virtual long get_type();
	virtual bool initialize_for_map();
	virtual bool can_use_team(long index);
	virtual void on_player_ready(long player_index);
	virtual void on_game_started();
	virtual void draw_objective_markers(long player_index);
	virtual void draw_player_hud(long local_player_index);
	virtual void update_player(long player_index);
	virtual bool can_pick_up_objective(long player_index, long object_index);
	virtual void on_player_at_objective(long player_index, long objective_object_index);
	virtual void update();
	virtual real get_player_speed_multiplier(long player_index);
	virtual long get_objective_top_scorer(long object_index);
	virtual void on_objective_registered(long object_index);
	virtual void on_objective_picked_up(long object_index, long unit_index);
	virtual void on_objective_dropped(long object_index, long unit_index);
	virtual long get_round_ticks_remaining(long ticks, bool a, bool b);
	virtual long get_first_team();
	virtual void on_player_kill(long killer, long victim, bool suicide, long);
	virtual long get_kill_event(long killer, long victim, bool suicide);
	virtual bool meets_objective_conditions(long player_index, long query);
	virtual bool v4(long value);
	virtual bool player_has_bonus(long player_index, long type);
	virtual void on_round_state_changed(long value);
	virtual long get_player_status_message(long player_index, byte *flag);
	virtual long get_simulation_entity_type() { return _simulation_entity_ctf_globals; }
	virtual void on_authority_transfer();
	virtual void initialize_mode_state(long, s_stats *update);
	virtual void build_mode_update(dword *flags, long, long update);
	virtual bool apply_mode_update(dword flags, long, long update);
};

#endif
