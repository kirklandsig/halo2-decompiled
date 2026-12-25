/* Campaign alliances affect how actors treat members of the other team. */

#ifndef GAME_ALLEGIANCES_H
#define GAME_ALLEGIANCES_H

/* Allocates and clears the game state that holds team alliances. */
void game_allegiance_globals_allocate(void);

/* Clears alliances for a new map and puts each team at peace with itself. */
void game_allegiances_reset_for_map(void);

/* Lets one incident of each alliance expire when its timer runs out. Peace returns with the last one. */
void __fastcall game_allegiances_update(void);

/* Tells whether two teams are enemies, which includes allies whose alliance is broken. The game engine
   decides it in multiplayer. A team that is NONE is everyone's enemy. */
bool __fastcall game_is_team_hostile(short team_a, short team_b);

/* Tells whether two teams are allies, also while their alliance is broken. */
bool __fastcall game_has_team_alliance(short team_a, short team_b);

/* Tells whether two campaign teams are allies whose alliance is broken at the moment. */
bool __fastcall game_allegiance_has_hostile_allies(short team_a, short team_b);

/* Creates or renews one of up to eight campaign alliances. Resets the incident count and decay timer but
   leaves the last incident time in the slot unchanged. */
void __fastcall game_allegiance_set(
	short team_a, short team_b, bool team_b_provokes, bool team_a_provokes, short incident_threshold,
	short incident_decay_ticks);

/* Ends a campaign alliance, so that the teams are enemies again. Returns false if they had none. */
bool __fastcall game_allegiance_disband_team_alliance(short team_a, short team_b);

/* Counts an act by team_a against team_b only after more than a fifth of a second in rounded ticks. */
bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type);

/* Starts the time until the next incident expires again, because a unit of team_a hurt one of its ally
   team_b. */
void __fastcall game_allegiance_restart_decay(short team_a, short team_b);

#endif
