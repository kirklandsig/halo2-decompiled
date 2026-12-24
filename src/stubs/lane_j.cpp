// stubs for the game functions lane J's code (0x090000..0x09ffff) calls that
// are not decompiled yet
#include "base_definitions.h"


struct s_bitstream;
struct s_link_connection;

/* lane D's region */


/* lane D's region: a view's baseline update (a c_simulation_view method) */
class c_network_game_session;
class c_session_message_dispatcher;
struct s_session_id;
struct s_session_member_identity;
struct s_network_address_and_port;

/* lane D's region: the session handlers the message handler calls */



/* kept out of the build in src/network_session_host_and_peers.cpp: built there, its session
   moves into a register and the matched 0x94700 no longer matches */



/* lane D's region: a connection's update */

/* lane D's region: a connection's reconnect */
/* lane J's, kept out of the build in src/session_message_dispatch.cpp (they
   change lane D's 0x5a520 convention): the session disband and boot handlers */
/* lane J's out-of-band handlers still to write, and the session disband
   counterparts kept out of the build (src/session_message_dispatch.cpp) */
struct s_network_message_session_query;

/* outside lane J: the system link reply and the out-of-band session
   handlers (lane D's region) */


class c_simulation_view;
