/* This interface declares the multiplayer rules that the game calls through g_game_engine_table.
   The table points to objects derived from c_game_engine in multiplayer_mode_classes.h.
   That class supplies the default rules and declares the same 51 virtual methods in the same order.
   The inline bodies here do not supply those defaults.
   Some types here differ from those in c_game_engine. To keep the same code in the port, callers pass
   nonhostile as bool and player slots as longs, and read the result of apply_shared_update as a byte. */

#ifndef GAME_ENGINE_INTERFACE_H
#define GAME_ENGINE_INTERFACE_H

#include "simulation_types.h"
#include "base_definitions.h"

struct s_match_state_update;
struct s_player_update;
struct s_replicated_player_state;

/* Bonuses that the game variant can give every player. A game mode can give different
   bonuses to an objective carrier, a hill occupant or the juggernaut. */
enum e_player_bonus
{
	_player_bonus_camouflage = 1,
	_player_bonus_extra_damage = 2,
	_player_bonus_damage_resistance = 3
};

/* The rules of the current match. engine_index selects the entry of g_game_engine_table that supplies them. Each game
   type handles its own objectives and scoring. */
class c_game_engine_interface
{
public:
	/* Returns the game type for equipment rules and scoring display.
	   King of the Hill returns _match_engine_inactive, although g_game_engine_table has it at
	   _match_engine_king_of_the_hill. */
	virtual long get_type() { return 0; }
	/* Initializes the game mode for the map and returns true on success.
	   Returning false leaves the map without a game engine. */
	virtual bool set_up_for_map() { return false; }
	virtual void clean_up_after_map() {}
	/* Prepares a new round. All game modes return true. */
	virtual bool prepare_round() { return false; }
	/* Returns true if the game mode can use this base on the map.
	   The game checks each designator (base number) before it assigns teams to bases. */
	virtual bool can_use_base(long base_index) { return false; }

	virtual void on_player_joined(long player_index) {}
	/* Gives the game mode a chance to send its opening announcements to the player
	   whose machine is ready to receive them. */
	virtual void on_player_ready(long player_index) {}
	virtual void on_player_left(long player_index) {}
	virtual void on_player_returned(long player_index) {}
	virtual void on_player_index_changed(long old_player_index, long new_player_index) {}
	virtual void on_player_team_changed(long player_index) {}
	/* Does nothing. No game type overrides this callback in slot 11 and nothing calls it.
	   Its intended purpose is unknown. */
	virtual void callback_11() {}

	/* Sets up objectives once the round is active. Clients and the host both call this method.
	   Capture the Flag and Assault skip setup on distributed clients.
	   The distributed host first tries to create the match entities. */
	virtual void on_game_started() {}
	virtual void draw_objective_markers(long player_index) {}
	/* Draws the game mode's markers on the heads-up display for one local user.
	   The default draws nothing. */
	virtual void draw_player_hud(long local_user_index) {}
	virtual void update_player(long player_index) {}
	/* Returns true if the player may pick up an objective, a weapon that serves as flag, bomb or ball. */
	virtual bool can_pick_up_objective(long player_index, long object_index) { return true; }
	/* Reacts to a player who touches an objective, picked up or not. Capture the Flag and Assault can send
	   it home. */
	virtual void on_player_at_objective(long player_index, long object_index) {}
	/* Updates match objectives and scoring once per running tick after update_player calls. */
	virtual void update() {}
	/* Returns the player's target movement speed as a multiple of normal speed.
	   A multiplier of 1 gives normal movement speed. */
	virtual real get_player_speed_multiplier(long player_index) { return 0.0f; }

	/* Returns the top scorer saved for a flag or bomb, or NONE. This is the player with the most kills
	   on the item's team, or among all players for a neutral item. Only Capture the Flag and Assault
	   save one. */
	virtual long get_objective_top_scorer(long object_index) { return NONE; }
	virtual void on_objective_registered(long object_index) {}
	virtual void on_objective_removed(long object_index) {}
	virtual void on_objective_picked_up(long object_index, long unit_index) {}
	virtual void on_objective_dropped(long object_index, long unit_index) {}

	/* Returns the round clock in ticks after any overtime adjustment. */
	virtual long get_round_ticks_remaining(long ticks, bool updates_overtime, bool allows_overtime) { return 0; }
	/* Returns the first team to consider when assigning bases. NONE starts the search at team zero.
	   The search skips teams that are not in play. */
	virtual long get_first_team() { return 0; }
	virtual bool teams_are_hostile(short team, short other_team) { return false; }
	/* Copies the heading of the score column to the word * in buffer_address, which has room for
	   k_localized_text_capacity wide characters. */
	virtual void format_score_column_label(long buffer_address) {}
	/* Does nothing, since no game type overrides it. The game calls it for a hit on a valid player
	   when the report names an attacking player and shield and body damage together exceed k_real_epsilon. */
	virtual void on_player_hit(long attacker_index, long player_index, bool nonhostile) {}
	/* Applies the game mode's scoring and medal rules when a player dies. killer can be NONE.
	   kill_uncredited is true when there is a killer and the teams are nonhostile, including suicides on a team.
	   kill_award tells what set the kill apart, such as a headshot or a streak, or is NONE. The codes
	   run from _kill_award_melee (0) to _kill_award_headshot (14) in game_engine_shared_rules.cpp. */
	virtual void on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award) {}
	/* Returns the announcement for this kill or NONE to use the shared rules. */
	virtual long get_kill_event(long killer, long victim, bool kill_uncredited) { return 0; }
	/* Adds places that make the spawn points near them more or less likely for this player, such as a hill or
	   a ball. list_pointer is the address of an s_spawn_influence_list. */
	virtual void add_spawn_influences(long player_index, long list_pointer) {}
	/* Returns true if the objective rules allow this player to use the s_spawn_zone at spawn_zone_address. */
	virtual bool meets_objective_conditions(long player_index, long spawn_zone_address) { return true; }
	/* Returns true if the game mode accepts the selector. Capture the Flag and Assault accept 0.
	   Slayer and Juggernaut accept 1. What the selector represents is unknown. */
	virtual bool accepts_selector(long selector) { return false; }
	/* Returns true if the player has the requested bonus. bonus_type is an e_player_bonus. */
	virtual bool player_has_bonus(long player_index, long bonus_type) { return false; }
	virtual void on_round_state_changed(long round_state) {}
	/* Returns a status message or NONE to try a shared message.
	   Set *allow_shared_message nonzero to give a shared message precedence. */
	virtual long get_player_status_message(long player_index, byte *allow_shared_message) { return 0; }
	/* Returns true if the cleanup of the map may delete this objective. No game type allows it. */
	virtual bool can_delete_objective(long object_index) { return false; }
	/* Returns the entity type for the game mode, or NONE if it needs no entity. */
	virtual long get_simulation_entity_type() { return _simulation_entity_slayer_globals; }
	/* Restores what the game mode needs when this machine takes over the match as host or resumes it alone. */
	virtual void on_authority_transfer() {}

	/* The next nine methods carry changes of the match from the host to the clients. They form groups
	   of three for the shared state, the whole game mode and one player. In each group the first
	   method sets the initial state for comparison, the second collects requested changes and the third
	   applies them on a client. Sizes are in bytes.
	   initialize_shared_state clears the shared state and sets the team at each base to NONE.
	   initialize_mode_state receives the full update of the mode, which starts with s_match_state_update.
	   update_address is the address of the same update. build_shared_update adds bits to *changed. The mode
	   and player builds replace the requested mask in *flags or *mask with the fields written.
	   apply_shared_update returns a nonzero byte when it accepts the update. The shared rules
	   always accept them. apply_mode_update returns true when the mode accepts the update.
	   apply_player_update returns true if the player slot is occupied. An empty slot rejects the update. */
	virtual void initialize_shared_state(s_match_state_update *update) {}
	virtual void build_shared_update(byte mask, dword *changed, s_match_state_update *update) {}
	virtual byte apply_shared_update(byte mask, s_match_state_update *update) { return 0; }

	virtual void initialize_mode_state(long state_size, s_match_state_update *update) {}
	virtual void build_mode_update(dword *flags, long state_size, long update_address) {}
	virtual bool apply_mode_update(dword flags, long state_size, long update_address) { return false; }

	virtual void initialize_player_state(long player_slot, long state_size, s_player_update *state) {}
	virtual void build_player_update(
		long player_slot, dword *mask, long state_size, s_replicated_player_state *state) {}
	virtual bool apply_player_update(
		long player_slot, dword mask, long state_size, s_player_update *update) { return false; }

	/* Writes replacement text for a message token and returns its length in wide characters.
	   Unknown tokens give zero. On any zero return, the caller copies as much of the token as fits.
	   Territories returns remaining on formatting failure. Both lengths count wide characters. */
	virtual long get_event_token_text(
		long token_address, long token_length, long event_address, long destination_address, long remaining) { return 0; }
};

#endif
