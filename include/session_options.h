/* Game settings and player rosters for starting a map, checking a saved game and playing on one machine. */

#ifndef SESSION_OPTIONS_H
#define SESSION_OPTIONS_H

struct s_game_options;

/* Tells whether the game settings and the roster are valid for the type of game. Requires a nonempty map path,
   a first BSP (a part of the level's geometry) from 0 to 15, a known simulation mode and 1 to 300 ticks per second.
   Machine addresses and active player IDs must be unique. Players who leave still count toward the player limit
   for the game mode but must have an empty machine address. Every active slot needs a player index from 0 to 3,
   even after its player leaves. */
bool __stdcall session_options_are_valid(const s_game_options *options);

/* Tells whether two sets of options stand for the same game. Compares map paths, game types, tick rates and occupied
   local slots, ignoring players who left. Campaign also compares difficulty and co-op play. Multiplayer compares
   the rules. */
bool __stdcall session_options_match(const s_game_options *first, const s_game_options *second);

/* Replaces the roster with count local players. The caller must keep count between zero and four.
   Connected controllers get first choice of places. Players take slots in controller order, each on
   a separate team in multiplayer. */
void __stdcall session_options_add_local_players(long count, s_game_options *options);

#endif
