/* The multiplayer game engines as their callers see them: the objects in g_game_engine_table, by the engine
   index of g_multiplayer_match_state. The engines themselves are the classes of multiplayer_mode_classes.h,
   which use the same 51 slots in the same order. Some signatures here omit arguments or return values. */

#ifndef GAME_ENGINE_INTERFACE_H
#define GAME_ENGINE_INTERFACE_H

#include "simulation_types.h"
#include "base_definitions.h"

struct s_stats;
struct s_event;

class c_game_engine_interface
{
public:
	virtual long get_type() { return 0; } /* the number of the game type */
	virtual bool initialize_for_map() { return false; } /* sets up the engine for a map; false leaves the game without one */
	virtual void dispose_from_map() {} /* the map ends */
	virtual void prepare_round() {} /* a round is prepared */
	virtual bool can_use_team(long) { return false; } /* whether the engine can use a team on this map */
	virtual void on_player_joined(long) {} /* a player joined */
	virtual void on_player_ready(long) {} /* a player's machine became ready */
	virtual void on_player_left(long) {} /* a player left */
	virtual void on_player_returned(long) {} /* a player came back */
	virtual void on_player_index_changed(long, long) {} /* a player moved to another player index: the old and the new one */
	virtual void on_player_team_changed(long) {} /* a player changed team */
	virtual void p11() {}
	virtual void on_game_started() {} /* the game starts; its simulation entities exist */
	virtual void draw_objective_markers(long) {} /* Draws objective markers in a local player's world view. */
	virtual void draw_player_hud(long) {} /* draws the engine's marks on the HUD of a player */
	virtual void update_player(long) {} /* the update of one player in each tick */
	virtual void can_pick_up_objective() {}
	virtual void on_player_at_objective(long, long) {} /* a player is at an objective item: the player and the item */
	virtual void update() {} /* the update of the engine in each tick, after the players */
	virtual real get_player_speed_multiplier(long) { return 0.0f; } /* the speed factor of a player, 1 for the normal speed */
	virtual void get_objective_top_scorer() {}
	virtual void on_objective_registered(long) {} /* an objective item was registered */
	virtual void on_objective_removed(long) {} /* an objective item is taken off the list */
	virtual void on_objective_picked_up(long, long) {} /* an objective item was picked up: the item and the unit */
	virtual void on_objective_dropped(long, long) {} /* an objective item was dropped: the item and the unit */
	/* the ticks left in the round, which the engine may change (game_engine_round_ticks_remaining) */
	virtual long get_round_ticks_remaining(long time_left, bool flag, bool unknown) { return 0; }
	virtual long get_first_team() { return 0; } /* the team that gets the first team designator, or NONE */
	virtual bool teams_are_hostile(short, short) { return false; } /* whether two teams are enemies */
	virtual void format_score_column_label() {}
	virtual void on_player_hit(long, long, bool) {} /* a player was hit: the attacker and the player */
	virtual void on_player_kill(long, long, bool, long) {} /* Reports the killer, victim, betrayal flag and award. */
	virtual long get_kill_event(long, long, bool) { return 0; } /* the event to announce for a kill, or NONE */
	virtual void add_spawn_influences() {}
	virtual void meets_objective_conditions() {}
	virtual void p34() {}
	/* whether the rules give a player a bonus: 1 camouflage, 2 more damage, 3 less damage taken */
	virtual bool player_has_bonus(long, long) { return false; }
	virtual void on_round_state_changed(long) {} /* the round changes to a new state */
	virtual long get_player_status_message(long, bool *) { return 0; } /* the engine's status message for a player, or NONE */
	virtual bool can_delete_objective(long) { return false; } /* whether an objective item that lies around may be deleted */
	virtual long get_simulation_entity_type() { return _simulation_entity_slayer_globals; } /* the type of the engine's simulation entity, or NONE */
	virtual void on_authority_transfer() {} /* this machine takes over the game */
	/* The entity definitions call three methods per group to initialize state, build an update and
	   apply it on the client. The groups cover shared settings, the game mode
	   and one player. */
	virtual void initialize_shared_settings(s_stats *) {}
	virtual long build_shared_settings(long, long *, long) { return 0; }
	virtual byte apply_shared_settings(long, long) { return 0; }
	virtual long initialize_mode_state(long, long) { return 0; }
	virtual long build_mode_update(long, long, long) { return 0; }
	virtual bool apply_mode_update(long, long, long) { return false; }
	virtual void initialize_player_state(long, long, long) {}
	virtual void build_player_update(long, long, long, long) {}
	virtual bool apply_player_update(long, long, long, long) { return false; }
	/* writes the text for a token in the message of an event, if the engine knows the token; returns its
	   length or 0 (game_engine_event_responses.cpp) */
	virtual long get_event_token_text(word const *, long, s_event *, word *, long) { return 0; }
};

#endif
