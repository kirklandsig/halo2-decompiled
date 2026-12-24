/* Network startup registers each family of messages in a shared table. The gateway and
   connection streams use it to check message sizes and select the encoder or decoder. */

#ifndef NETWORK_MESSAGE_TYPES_H
#define NETWORK_MESSAGE_TYPES_H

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

/* Encoders and decoders take the stream, size and message on the stack. The size is the
   number of bytes the message occupies in memory before the encoder packs its fields. */
typedef void (__stdcall *t_message_encode)(s_bitstream *stream, long size, void *message);
typedef bool (__stdcall *t_message_decode)(s_bitstream *stream, long size, void *message);
typedef bool (__stdcall *t_message_compare)(long size, void *a, void *b);

/* Each entry occupies 0x20 bytes. Only synchronous game state uses flag bit 0 for a variable size. */
struct s_message_type
{
	bool initialized;
	char const *name;
	long flags;
	long minimum_size;
	long maximum_size;
	t_message_encode encode;
	t_message_decode decode;
	/* Synchronous updates and actions use this slot for comparison. Time synchronization
	   uses it to clear the timestamps. */
	t_message_compare compare;
};

class c_network_message_type_table
{
public:
	void network_message_set_definition(e_network_message_type type, char const *name, long flags, long minimum_size, long maximum_size,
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
	(collection)->network_message_set_definition(type, name, 0, size, size, (t_message_encode)(encode), (t_message_decode)(decode), NULL)

void network_message_types_register_discovery(c_network_message_type_table *collection);
void network_message_types_register_connection(c_network_message_type_table *collection);
void network_message_join_and_host_messages(c_network_message_type_table *collection);
void network_message_types_register_session_membership(c_network_message_type_table *collection);
void network_message_types_register_session_parameters(c_network_message_type_table *collection);
void network_message_types_register_view_establishment(c_network_message_type_table *collection);
void network_message_types_register_synchronous(c_network_message_type_table *collection);
void network_message_types_register_game_results(c_network_message_type_table *collection);
void network_message_types_register_test(c_network_message_type_table *collection);

/* The destination tells the party which session to join. It starts at offset 0x558 in
   a parameter request and 0x1488 in an update. Both use the same destination codec. */
struct s_parameters_part
{
	long uses_local_key;
	byte session_id[8];
	byte session_key[16];
	byte host_address[36];
	long network_mode;
};

void session_destination_encode(s_parameters_part *part, s_bitstream *stream);
bool session_destination_decode(s_bitstream *stream, s_parameters_part *part);

struct s_player_action
{
	byte unknown00[0x5c];
};

struct s_session_id;

/* Time synchronization uses the host's session clock in milliseconds. A missing offset gives zero. */
long network_session_time_since_start(const s_session_id *session_id);

void __stdcall session_description_encode(s_bitstream *stream, void *session);
bool __stdcall session_description_decode(s_bitstream *stream, void *session);

/* Membership messages carry 0x90-byte player properties. The decoder reports whether they are valid. */
void player_properties_encode(s_bitstream *stream, void const *source);
byte player_properties_decode(s_bitstream *stream, void *destination);

/* The session summary starts at offset 0x3c in a parameter request and 0x8c in an update.
   The corresponding game variant offsets are 0x3dc and 0x444. */
void __stdcall session_summary_encode(void *part, s_bitstream *stream);
byte session_summary_decode(s_bitstream *stream, void *part);
void __stdcall game_variant_encode(s_bitstream *stream, void *part);
bool game_variant_decode(s_bitstream *stream, void *part);

void player_action_encode(s_bitstream *stream, s_player_action *action);
byte player_action_decode(s_bitstream *stream, s_player_action *action);
bool player_action_copy_if_close(s_player_action *a, s_player_action *b);
void simulation_update_encode(s_bitstream *stream, void *message);
bool simulation_update_decode(s_bitstream *stream, void *message);
bool simulation_update_actions_are_close(void *a, void *b);

void game_results_update_encode(s_bitstream *stream, void *results);
byte game_results_update_decode(s_bitstream *stream, void *results);

#endif
