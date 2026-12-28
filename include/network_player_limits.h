/* Player and machine limits for network sessions and console campaign games. */

#ifndef NETWORK_PLAYER_LIMITS_H
#define NETWORK_PLAYER_LIMITS_H

/* A session holds up to 16 machines and 16 players. MAXIMUM_PLAYERS_PER_SESSION is the limit for both, so it also
   sizes the lists of machines. One machine brings up to four players. */
#define MAXIMUM_PLAYERS_PER_SESSION 16
#define MAXIMUM_PLAYERS_PER_MACHINE 4

/* A console campaign keeps both players on one machine. */
#define k_console_campaign_player_limit 2
#define k_console_campaign_machine_limit 1

#endif
