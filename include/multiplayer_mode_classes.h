/* Multiplayer modes share a set of rules and override the parts that govern their objectives,
   scoring and player markers. The game calls these methods through c_game_engine_interface in game_engine_interface.h.
   Most default handlers are in game_engine_defaults.cpp. The default speed and score column label
   are in game_engine_player_defaults.cpp. */

#ifndef MULTIPLAYER_MODE_CLASSES_H
#define MULTIPLAYER_MODE_CLASSES_H

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"

struct s_engine_settings;
struct s_player_update;
struct s_stats;
struct s_replicated_player_state;

class c_game_engine
{
public:
	/* The 51 virtual methods follow the order of c_game_engine_interface. */
	virtual long get_type();
	virtual bool initialize_for_map() { return false; }
	virtual void dispose_from_map() {}
	virtual bool prepare_round();
	virtual bool can_use_team(long) { return true; }
	virtual void on_player_joined(long) {}
	virtual void on_player_ready(long) {}
	virtual void on_player_left(long) {}
	virtual void on_player_returned(long) {}
	virtual void on_player_index_changed(long, long) {}
	virtual void on_player_team_changed(long) {}
	virtual void v33() {}
	virtual void on_game_started() {}
	virtual void draw_objective_markers(long) {}
	virtual void draw_player_hud(long) {}
	virtual void update_player(long) {}
	virtual bool can_pick_up_objective(long, long) { return true; }
	virtual void on_player_at_objective(long, long) {}
	virtual void update() {}
	virtual real get_player_speed_multiplier(long);
	virtual long get_objective_top_scorer(long);
	virtual void on_objective_registered(long) {}
	virtual void on_objective_removed(long) {}
	virtual void on_objective_picked_up(long, long) {}
	virtual void on_objective_dropped(long, long) {}
	virtual long get_round_ticks_remaining(long, bool, bool);
	virtual long get_first_team() { return NONE; }
	virtual bool teams_are_hostile(short, short);
	virtual void format_score_column_label(long);
	virtual void on_player_hit(long, long, long) {}
	virtual void on_player_kill(long, long, bool, long) {}
	virtual long get_kill_event(long, long, bool);
	virtual void add_spawn_influences(long, long);
	virtual bool meets_objective_conditions(long, long) { return true; }
	virtual bool v4(long) { return false; }
	virtual bool player_has_bonus(long, long);
	virtual void on_round_state_changed(long);
	virtual long get_player_status_message(long, byte *);
	virtual bool can_delete_objective(long) { return false; }
	virtual long get_simulation_entity_type();
	virtual void on_authority_transfer();
	/* Each group of three methods initializes state, builds an update and applies it on a client.
	   The groups cover shared settings, the whole game mode and a single player, in that order. */
	virtual void initialize_shared_settings(s_engine_settings *);
	virtual void build_shared_settings(byte, dword *, s_engine_settings *);
	virtual bool apply_shared_settings(byte, s_engine_settings *);
	virtual void initialize_mode_state(long, s_stats *) {}
	virtual void build_mode_update(dword *, long, long) {}
	virtual bool apply_mode_update(dword, long, long) { return false; }
	virtual void initialize_player_state(long, long, real *);
	virtual void build_player_update(short, dword *, long, s_replicated_player_state *);
	virtual bool apply_player_update(short, dword, long, s_player_update *);
	virtual long get_event_token_text(long, long, long, long, long);
};

/* Slayer and Oddball use slots 44 through 46 in game_engine_shared_updates.cpp to send
   just the five shared groups of settings. */
class c_game_engine_shared_updates : public c_game_engine
{
public:
	virtual void initialize_mode_state(long, s_stats *);
	virtual void build_mode_update(dword *, long, long);
	virtual bool apply_mode_update(dword, long, long);
};

/* Slayer tracks player targets in slayer_player_targets.cpp and scores kills in game_engine_defaults.cpp.
   Slot 14 draws teammate markers in game_engine_teammate_markers.cpp. */
class c_kill_scoring_engine : public c_game_engine_shared_updates
{
public:
	virtual long get_type() { return _match_engine_slayer; }
	virtual bool initialize_for_map();
	virtual void on_player_joined(long);
	virtual void on_player_ready(long);
	virtual void on_player_index_changed(long, long);
	virtual void draw_player_hud(long);
	virtual void on_player_kill(long, long, bool, long);
	virtual bool v4(long);
};

/* Oddball and King of the Hill share the score column label supplied by slot 28. */
class c_oddball_hill_engine_base : public c_game_engine_shared_updates
{
public:
	virtual void format_score_column_label(long);
};

/* Oddball scores possession in team_ball_scoring.cpp. In its original table at 0x45c7a8,
   slots 1, 6, 14, 15, 18, 19, 23, 24 and 28 use handlers in game_engine_defaults.cpp. */
class c_ball_possession_engine : public c_oddball_hill_engine_base
{
public:
	virtual long get_simulation_entity_type() { return _simulation_entity_oddball_globals; }
	virtual bool initialize_for_map();
	virtual void on_player_ready(long);
	virtual void draw_player_hud(long);
	virtual void update_player(long);
	virtual void update();
	virtual real get_player_speed_multiplier(long);
	virtual void on_objective_picked_up(long, long);
	virtual void on_objective_dropped(long, long);
	virtual void on_player_kill(long, long, bool, long);
	virtual void add_spawn_influences(long, long);
	virtual bool player_has_bonus(long, long);
	virtual long get_player_status_message(long, byte *);
};

/* King of the Hill tracks the active hill and its occupants in hill_game_engine.cpp.
   In its original table at 0x45c878, slots 30, 32, 35 and 44 through 46 use hill_and_territories.cpp.
   That file also defines the separate Territories engine whose table starts at 0x45c948. */
class c_hill_game_engine : public c_oddball_hill_engine_base
{
public:
	virtual long get_type() { return 0; }
	virtual long get_simulation_entity_type() { return _simulation_entity_king_globals; }
	virtual bool initialize_for_map();
	virtual bool prepare_round();
	virtual void on_player_ready(long);
	virtual void draw_objective_markers(long);
	virtual void draw_player_hud(long);
	virtual void update();
	virtual void update_player(long);
	virtual void on_player_kill(long, long, bool, long);
	virtual void add_spawn_influences(long, long);
	virtual bool player_has_bonus(long, long);
	virtual void initialize_mode_state(long, s_stats *);
	virtual void build_mode_update(dword *, long, long);
	virtual bool apply_mode_update(dword, long, long);
};

#endif
