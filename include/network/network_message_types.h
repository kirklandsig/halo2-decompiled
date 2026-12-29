/* Lists the types of network message and declares the table that describes them. The connection streams and the
   gateway, which exchanges messages without a connection, share the table. They use it to check message sizes
   and select the functions that write and read each message.
   The remaining functions pack and unpack parts of messages, compare player actions and read the session
   clock for time synchronization. */

#ifndef NETWORK_MESSAGE_TYPES_H
#define NETWORK_MESSAGE_TYPES_H

#include "player_action.h"
#include "base_definitions.h"
#include "bitstream.h"

/* The eight-bit type in a message header is the index into the table, so the order matters. */
enum e_network_message_type
{
	/* Pings and searches for System Link games. */
	_network_message_type_ping,
	_network_message_type_pong,
	_network_message_type_broadcast_search,
	_network_message_type_broadcast_reply,
	_network_message_type_connect_request,
	_network_message_type_connect_refuse,
	_network_message_type_connect_establish,
	_network_message_type_connect_closed,
	_network_message_type_join_request,
	_network_message_type_join_abort,
	_network_message_type_join_refuse,
	_network_message_type_leave_session,
	_network_message_type_leave_acknowledge,
	_network_message_type_session_disband,
	_network_message_type_session_boot,
	/* The host proposes a successor with host_handoff. Peers echo the choice with peer_handoff.
	   host_transition tells the successor to take over. The new host sends host_reestablish and
	   peers reply with peer_reestablish. A machine that denies being the host can name the host
	   in host_decline. A peer announces itself on a new channel with peer_establish. */
	_network_message_type_host_handoff,
	_network_message_type_peer_handoff,
	_network_message_type_host_transition,
	_network_message_type_host_reestablish,
	_network_message_type_host_decline,
	_network_message_type_peer_reestablish,
	_network_message_type_peer_establish,
	/* Peers vote for a new host when they lose contact with the old one. */
	_network_message_type_election,
	_network_message_type_election_refuse,
	/* A peer requests the session time and the host replies with the same message type. */
	_network_message_type_time_synchronize,
	/* The host sends membership_update and player_refuse. The other membership messages carry
	   requests and reports to the host. */
	_network_message_type_membership_update,
	_network_message_type_peer_properties,
	_network_message_type_delegate_leader,
	_network_message_type_boot_machine,
	_network_message_type_player_add,
	_network_message_type_player_refuse,
	_network_message_type_player_remove,
	_network_message_type_player_properties,
	/* The host sends session settings. Peers request changes to the settings and countdown and acknowledge
	   mode changes. Only the leader can request a countdown start or stop that the host applies. */
	_network_message_type_parameters_update,
	_network_message_type_parameters_request,
	_network_message_type_countdown_timer,
	_network_message_type_mode_acknowledge,
	/* A simulation view represents one remote machine. In a synchronous game clients send their
	   actions to the host and the host sends the ticks that all machines run. */
	_network_message_type_view_establishment,
	_network_message_type_player_acknowledge,
	_network_message_type_synchronous_update,
	_network_message_type_synchronous_actions,
	_network_message_type_synchronous_join,
	_network_message_type_synchronous_gamestate,
	_network_message_type_game_results,
	_network_message_type_test,

	k_network_message_type_count
};

struct s_session_join_destination;
struct s_session_id;
struct s_session_summary;

/* Size counts the bytes in the unpacked message. */
typedef void (__stdcall *t_message_encode)(s_bitstream *stream, long size, void *message);
typedef bool (__stdcall *t_message_decode)(s_bitstream *stream, long size, void *message);
typedef bool (__stdcall *t_message_compare)(long size, void *first, void *second);

/* One registered message. Only synchronous game state sets bit zero of flags for a variable size. */
struct s_message_type
{
	bool initialized;
	char const *name;
	long flags;
	long minimum_size;
	long maximum_size;
	t_message_encode encode;
	t_message_decode decode;
	/* Compares two messages of one type and can change the second. It is NULL for most types,
	   and nothing in src/ calls it.
	   Return true for synchronous updates and actions if the masks match and every selected
	   action passes player_action_copy_if_close. Different masks leave the second message
	   unchanged. With matching masks, copy close values from the first message into the
	   second. Stop at the first mismatch and keep earlier copies. Time synchronization
	   clears all four timestamps in the second message to NONE and always returns true. */
	t_message_compare compare;
};

/* Network startup fills one entry per message type before the link starts carrying traffic. */
class c_network_message_type_table
{
public:
	void network_message_set_definition(
		e_network_message_type type, char const *name, long flags, long minimum_size, long maximum_size,
		t_message_encode encode, t_message_decode decode, t_message_compare compare)
	{
		s_message_type *definition = &m_types[type];
		definition->name = name;
		definition->flags = flags;
		definition->minimum_size = minimum_size;
		definition->maximum_size = maximum_size;
		definition->encode = encode;
		definition->decode = decode;
		definition->compare = compare;
		definition->initialized = true;
	}

	s_message_type m_types[k_network_message_type_count];
};

/* Registers a message of a fixed size that has no compare function. Both size limits get the same value. */
#define REGISTER_MESSAGE_TYPE(collection, type, name, size, encode, decode) \
	(collection)->network_message_set_definition(type, name, 0, size, size, (t_message_encode)(encode), \
		(t_message_decode)(decode), NULL)

void network_message_types_register_discovery(c_network_message_type_table *collection);
void network_message_types_register_connection(c_network_message_type_table *collection);
void network_message_types_register_join_and_host(c_network_message_type_table *collection);
void network_message_types_register_session_membership(c_network_message_type_table *collection);
void network_message_types_register_session_parameters(c_network_message_type_table *collection);
void network_message_types_register_view_establishment(c_network_message_type_table *collection);
void network_message_types_register_synchronous(c_network_message_type_table *collection);
void network_message_types_register_game_results(c_network_message_type_table *collection);
void network_message_types_register_test(c_network_message_type_table *collection);

/* Pack the next session's connection details or read them back, returning true on
   decode if the local address flag and network mode are in range. The party uses
   these details to join the session. They include the session ID, key and host
   address. The caller checks for stream overflow. */
void session_destination_encode(s_session_join_destination *destination, s_bitstream *stream);
bool session_destination_decode(s_bitstream *stream, s_session_join_destination *destination);

/* Return milliseconds since the session started, using the live clock even when network time is fixed.
   Return zero if the session or its clock offset is unavailable. */
long network_session_time_since_start(const s_session_id *session_id);

/* Pack the matchmaking roster or read it back, returning true on decode if the party
   and player counts and each player's party index, level and rating are valid.
   The caller checks for stream overflow. */
void __stdcall session_summary_encode(s_session_summary *summary, s_bitstream *stream);
byte session_summary_decode(s_bitstream *stream, s_session_summary *summary);

/* Pack the game rules or read them back, returning true on decode for an inactive
   variant or a recognized game type whose rules pass validation. An inactive variant
   sends only the engine type and decodes to an empty variant. For active variants,
   the caller must clear the destination first. The decoder validates the received
   rules on a copy. The caller checks for stream overflow. */
void __stdcall game_variant_encode(s_bitstream *stream, void *variant_data);
bool game_variant_decode(s_bitstream *stream, void *variant_data);

/* Pack one tick of input or read it back, returning true on decode if the input values
   are valid. For the player being aimed at, send only the slot. The receiver supplies
   that slot's local player identifier. The caller checks for stream overflow. */
void player_action_encode(s_bitstream *stream, s_player_action *action);
byte player_action_decode(s_bitstream *stream, s_player_action *action);

/* Return true and copy facing, movement, trigger pressures and aim scores from new_action into
   action if each difference is smaller than one step of its encoding. Otherwise return false
   and leave action unchanged. Yaw wraps at a full turn. */
bool player_action_copy_if_close(s_player_action *new_action, s_player_action *action);

/* Return true if the two s_simulation_tick_controls have the same player mask and every selected
   action passes player_action_copy_if_close. Different masks return false without copying.
   Stop at the first action that fails and keep earlier copies in destination. */
bool simulation_update_actions_are_close(void *source, void *destination);

/* Pack the selected standings and counters or read them back, returning true on
   decode if every counter is in range and the stream has enough data. */
void game_results_update_encode(s_bitstream *stream, void *results);
byte game_results_update_decode(s_bitstream *stream, void *results);

#endif
