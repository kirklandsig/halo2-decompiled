/* The campaign tests share a game with up to four players and one vehicle (game.cpp).
   Player N starts at x = N. Player numbers start at zero and double as unit numbers.
   In a player mask, bit N represents player N.
   A test handle holds the slot number in the low 16 bits and a fixed salt of 1
   in the high 16 bits. The game uses the salt to detect reused slots. */

#include "base_definitions.h"
#include "campaign_players.h"
#include "data_array.h"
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
#define MACHINE MOST_PLAYERS          /* the vehicle occupies the slot after the four bipeds */
enum { k_all_players = (1 << MOST_PLAYERS) - 1, k_test_handle_salt = 1 };
#define HANDLE(number) ((k_test_handle_salt << k_record_pool_salt_shift) | (number))
#define PLAYER(number) PLAYER_DATUM_AT(HANDLE(number))

/* Return the slot shared by a player and its unit, or the vehicle slot for the machine. */
static inline long slot_of(long handle) { return handle & k_record_pool_index_mask; }

/* the campaign limit returned by port_campaign_players */
extern long setting;

extern s_vehicle_record units[MOST_PLAYERS + 1];
extern long blocked;                  /* bit N: no room at x = N */
extern long refused;                  /* who finds no room anywhere */
extern long airborne;                 /* who is in the air, on foot */
extern bool scene;                    /* a scene plays */
extern bool enemy_near;               /* an enemy is too near for somebody to come back */
extern bool legendary;                /* a death does not start the usual respawn countdown */

extern long moved, turned;            /* masks of units moved and units turned to face a flag */
extern real moved_to;                 /* x coordinate of the last successful move */
extern long attempts;                 /* number of calls to object_move_to_clear_spot */
extern long deleted;                  /* handle of the last unit requested for deletion, or NONE */
extern long spawn_tried;              /* mask of players who try to spawn a new unit, even if the attempt fails */

/* the four arguments that the next script call gets */
extern script_value arguments[4];

/* Each test defines campaign_test(). A failed check makes the program fail.
   The failure message gives what was checked, the campaign limit (asked) and the number of players. */
void campaign_test();
void check(bool right, char const *what, long asked = 4, long players = 4);

/* Each player starts with a unit except without_unit. Pass NONE to give everybody a unit. */
void campaign_begin(long players, long without_unit = NONE);
void multiplayer_begin(long players);
s_players_globals *players_state();
bool everybody_has_fallen();
bool somebody_has_fallen();
/* Simulate a death by removing the player's unit and updating the team's death flags. */
void falls(long number);
/* players_without_unit returns a mask of players who have no unit.
   hidden_units returns a mask of hidden bipeds in the four player slots. It skips the vehicle. */
long players_without_unit();
long hidden_units();

void script_calls(s_hs_builtin_signature const &function);
/* Ask the script to place the unit at a flag and bring its partner along if it has one.
   The flag stands at x = the flag's number. Either unit can fail to find room. */
void script_places(long number, short flag);
/* Send the first player to flag 8. The third cannot follow until the test clears refused. */
void deny_third_player_room_to_follow();
/* Return the x coordinate of the unit in this slot. */
real place_of(long number);
/* Return the player number at this zero-based position in a fresh script list, or -1 past the end. */
long script_player(long place);
/* This player takes a seat in the machine, or gets out. */
void ride(long number, bool on);
/* Run one player update with no controller input, including spawn and respawn checks. */
void tick();
void wait_seconds(long seconds);
