/* port/compat/campaign_players/game.h: the made-up game that these tests share (game.cpp). It has up to four players,
   the unit of each at x = the player's number, and one machine that belongs to nobody. What the game's own functions do
   to them is noted in the variables below, where bit N means the player with the number N. */

#include "base_definitions.h"
#include "campaign_players.h"
#include "globals.h"
#include "hs_game_evaluators.h"
#include "object_kinds.h"
#include "object_list_creation.h"
#include "player_datum.h"
#include "player_lifecycle.h"
#include "player_relocation.h"
#include "record_pool.h"
#include "script_object_list.h"
#include "unit_record.h"
#include <string.h>

#define MOST_PLAYERS 4
#define TEST_TICKS_PER_SECOND 30
#define MACHINE MOST_PLAYERS          /* the machine's number: it stands behind the units */
#define HANDLE(number) (0x10000 | (number))
#define PLAYER(number) PLAYER_DATUM_AT(HANDLE(number))

/* the campaign limit returned by port_campaign_players */
extern long setting;

extern s_vehicle_record units[MOST_PLAYERS + 1];
extern long blocked;                  /* bit N: no room at x = N */
extern long refused;                  /* who finds no room anywhere */
extern long airborne;                 /* who is in the air, on foot */
extern bool scene;                    /* a scene plays */
extern bool enemy_near;               /* an enemy is too near for somebody to come back */
extern bool legendary;                /* nobody who fell comes back */

extern long moved, turned;            /* whose unit moved, and whom a script turned to a flag */
extern real moved_to;                 /* where the last one went */
extern long attempts;                 /* how many places were tried */
extern long deleted;                  /* the last unit that was given up */
extern long born;                     /* who asked for a new unit */

/* the four arguments that the next script call gets */
extern long arguments[4];

/* what each test says; the program fails when one check does */
void campaign_test();
void check(bool right, char const *what, long asked = 4, long players = 4);

/* Each player starts with a unit except without_unit. Pass NONE to give everybody a unit. */
void campaign_begin(long players, long without_unit = NONE);
void multiplayer_begin(long players);
s_players_globals *players_state();
bool everybody_has_fallen();
bool somebody_has_fallen();
/* This player's unit dies. */
void falls(long number);
/* who has no unit, and whose unit is hidden */
long players_without_unit();
long hidden_units();

void script_calls(s_hs_builtin_signature const &function);
/* A script puts this player's unit at a flag, which stands at x = the flag's number. */
void script_places(long number, short flag);
/* where a unit is */
real place_of(long number);
/* the player that a script finds at a place of its list, or -1 */
long script_player(long place);
/* This player takes a seat in the machine, or gets out. */
void ride(long number, bool on);
/* The game's own tick for the players, without anybody's hand on a gamepad: who has no unit begins or comes back. */
void tick();
void wait_seconds(long seconds);
