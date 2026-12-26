/* Packs the results of a game (the 'grs' record) and of a finished campaign level (the 'clc' record) for
   upload to the online service. */

#ifndef PACKED_GAME_RESULTS_H
#define PACKED_GAME_RESULTS_H

/* Bytes in a packed campaign level result (clc) and a packed game result (grs). */
enum { k_packed_level_result_size = 0x33b };
enum { k_packed_grs_size = 0x150bc };

struct s_clc_source;
struct s_packed_clc;
struct s_grs_source;
struct s_packed_grs;

/* Pack the completion of a campaign level: the level, difficulty, co-op setting and a profile for every
   controller. source is a snapshot starting at s_current_game::game_type. Signed-out slots and slots
   with profile index NONE get empty profiles with their record tags. */
void __fastcall packed_clc_write(s_clc_source const *source, s_packed_clc *packed);

/* Pack the results of a multiplayer game: the playlist, rules, players, teams, statistics, events and
   machines. source starts at g_game_results.valid. Controller settings come from the signed-in local
   slots, and the other slots get zero settings. */
void __fastcall packed_grs_write(s_grs_source const *source, s_packed_grs *packed);

#endif
