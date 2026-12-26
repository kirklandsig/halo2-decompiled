/* Packs the results of a game (the 'grs' record) and of a finished campaign level (the 'clc' record) for
   upload to the online service. */

#ifndef PACKED_GAME_RESULTS_H
#define PACKED_GAME_RESULTS_H

/* Bytes to reserve for the upload buffer. */
enum { k_packed_grs_size = 0x150bc };

struct s_clc_source;
struct s_packed_clc;
struct s_grs_source;
struct s_packed_grs;

/* Write the level, difficulty and co-op setting, then the local profiles in their controller
   slots. Write an empty profile for a signed-in slot with no active profile. */
void __fastcall packed_clc_write(s_clc_source const *source, s_packed_clc *packed);

/* Write the playlist, the rules, the players, the teams, the statistics, the
   events, the controller settings of the local players and the machines. */
void __fastcall packed_grs_write(s_grs_source const *source, s_packed_grs *packed);

#endif
