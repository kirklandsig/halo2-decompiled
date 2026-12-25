/* The per-map state of player requests. */

#ifndef PLAYER_REQUEST_STATE_H
#define PLAYER_REQUEST_STATE_H

struct s_player_request_globals;

/* Allocates the state in the game state, so that it is saved with the game. */
void player_request_state_initialize(void);

/* Clears the state for a new map, with the hints on. No player has a hint or a profile yet. */
void player_request_state_initialize_for_new_map(void);

/* Saves the changed request flags of the players to their profile files. */
void player_request_state_dispose_from_old_map(void);

extern s_player_request_globals *g_player_request_globals;

#endif
