/* The gateway and connection streams use a shared table to check message sizes and select codecs.
   Session settings, player actions and results can also travel as parts of larger messages. */

#ifndef NETWORK_MESSAGE_TYPES_H
#define NETWORK_MESSAGE_TYPES_H

#include "player_action.h"
#include "base_definitions.h"
#include "bitstream.h"

/* The eight-bit type in a message header is the index into the table, so the order matters. */
enum e_network_message_type
{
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
	_network_message_type_host_handoff,
	_network_message_type_peer_handoff,
	_network_message_type_host_transition,
	_network_message_type_host_reestablish,
	_network_message_type_host_decline,
	_network_message_type_peer_reestablish,
	_network_message_type_peer_establish,
	_network_message_type_election,
	_network_message_type_election_refuse,
	_network_message_type_time_synchronize,
	_network_message_type_membership_update,
	_network_message_type_peer_properties,
	_network_message_type_delegate_leader,
	_network_message_type_boot_machine,
	_network_message_type_player_add,
	_network_message_type_player_refuse,
	_network_message_type_player_remove,
	_network_message_type_player_properties,
	_network_message_type_parameters_update,
	_network_message_type_parameters_request,
	_network_message_type_countdown_timer,
	_network_message_type_mode_acknowledge,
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
	/* Synchronous updates and actions copy close values from the first message into the second.
	   Time synchronization clears all four timestamps in the second message to NONE. */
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

/* Fixed-size messages without a third callback use the same size for both limits. */
#define REGISTER_MESSAGE_TYPE(collection, type, name, size, encode, decode) \
	(collection)->network_message_set_definition(type, name, 0, size, size, (t_message_encode)(encode), \
		(t_message_decode)(decode), NULL)

void network_message_types_register_discovery(c_network_message_type_table *collection);
void network_message_types_register_connection(c_network_message_type_table *collection);
void network_message_join_and_host_messages(c_network_message_type_table *collection);
void network_message_types_register_session_membership(c_network_message_type_table *collection);
void network_message_types_register_session_parameters(c_network_message_type_table *collection);
void network_message_types_register_view_establishment(c_network_message_type_table *collection);
void network_message_types_register_synchronous(c_network_message_type_table *collection);
void network_message_types_register_game_results(c_network_message_type_table *collection);
void network_message_types_register_test(c_network_message_type_table *collection);

/* A join destination gives the session ID, key, host address and network mode. The decoder checks
   the local key flag and the mode. */
void session_destination_encode(s_session_join_destination *destination, s_bitstream *stream);
bool session_destination_decode(s_bitstream *stream, s_session_join_destination *destination);

/* Return milliseconds since the session started, using the live clock even when network time is fixed.
   Return zero if the session or its clock offset is unavailable. */
long network_session_time_since_start(const s_session_id *session_id);

/* Pack the browser listing. Reject truncated descriptions and invalid settings on receipt. */
void __stdcall session_description_encode(s_bitstream *stream, void *session);
bool __stdcall session_description_decode(s_bitstream *stream, void *session);

/* Pack the roster of machines and players. The decoder checks counts, machine indices, levels and ratings. */
void __stdcall session_summary_encode(s_session_summary *summary, s_bitstream *stream);
byte session_summary_decode(s_bitstream *stream, s_session_summary *summary);

/* An inactive variant sends only the engine type and decodes to an empty variant. For active variants,
   the caller must clear the destination first. The decoder validates the received rules on a copy. */
void __stdcall game_variant_encode(s_bitstream *stream, void *variant_data);
bool game_variant_decode(s_bitstream *stream, void *variant_data);

/* Pack one tick of input. For the player being aimed at, send only the slot. The receiver supplies
   that slot's local player identifier and returns whether the decoded input is valid. */
void player_action_encode(s_bitstream *stream, s_player_action *action);
byte player_action_decode(s_bitstream *stream, s_player_action *action);

/* Copy facing, movement, trigger pressures and aim scores into action only if all differ by less than
   one quantization step. Yaw wraps at a full turn. */
bool player_action_copy_if_close(s_player_action *new_action, s_player_action *action);

/* Compare the player actions in two s_simulation_tick_controls. Return false for different player masks
   or at the first action that is too far apart, keeping earlier copies in destination. */
bool simulation_update_actions_are_close(void *source, void *destination);

/* Pack the selected standings and counters. Decoding checks counter ranges and stream overflow. */
void game_results_update_encode(s_bitstream *stream, void *results);
byte game_results_update_decode(s_bitstream *stream, void *results);

#endif
