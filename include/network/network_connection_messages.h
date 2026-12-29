/* Messages for answering pings, finding System Link games and opening or closing connections.
   The gateway carries messages outside a connection. A connection with a message stream sends
   its establishment reply on that stream. The browser collects search replies.
   The observer handles connection requests. For replies and close notices that arrive through
   the gateway, the packet link finds the connection by the sender's address. */

#ifndef NETWORK_CONNECTION_MESSAGES_H
#define NETWORK_CONNECTION_MESSAGES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "network_session_description.h"

/* How many bits the messages use for a value. Whoever packs a value and whoever unpacks it must agree.
   network_session_messages.h has the widths of the session's messages. */
enum
{
	k_long_bits = 32,
	k_session_id_bits = 64,
	k_message_identifier_bits = 16,        /* a ping's identifier or a query's version */
	k_pong_state_bits = 2,
	k_connection_flag_bits = 8,
	k_connect_refusal_bits = 3,
	k_close_reason_bits = 5
};

enum
{
	k_pong_state = 2,
	k_pong_state_count
};

enum { k_session_query_version = 2 };

/* For codes this game never sends, only the effect on the handshake is known. */
enum e_connect_refusal
{
	_connect_refusal_close_0 = 0,
	_connect_refusal_invalid_request = 1,     /* from this machine itself, or with flags that do not fit */
	_connect_refusal_close_2 = 2,
	_connect_refusal_unknown_machine = 3,     /* no channel waits for the sender */
	_connect_refusal_address_not_ready = 4,
	_connect_refusal_close_5 = 5,
	_connect_refusal_close_6 = 6,
	_connect_refusal_keep_open_7 = 7,

	k_connect_refusal_count = 8
};

/* The game answers a ping but never sends one. */
struct s_network_message_echo_request
{
	word identifier;
	byte unknown02[2];
	long timestamp;
	bool ignored_flag;  /* sent after the timestamp, ignored when replying */
};
CHECK_SIZE(s_network_message_echo_request, 0xc);

/* The answer repeats the identifier and the time of the ping. */
struct s_network_message_echo_reply
{
	word identifier;
	byte unknown02[2];
	long timestamp;
	long state;                     /* the game sends k_pong_state and accepts 0 through 2 */
};
CHECK_SIZE(s_network_message_echo_reply, 0xc);

/* A search for sessions on the local network. The ID is a random one that the replies repeat. A request to
   join starts with the same two fields and has the ID of the session. */
struct s_network_message_session_query
{
	word version;                   /* k_session_query_version */
	byte unknown02[2];
	s_session_id session_id;
};
CHECK_SIZE(s_network_message_session_query, 0xc);

/* A host echoes the search ID so the browser can discard replies to earlier searches. */
struct s_network_message_search_reply
{
	word version;                   /* k_session_query_version */
	byte unknown02[2];
	s_session_id search_id;
	s_session_description description;
};
CHECK_SIZE(s_network_message_search_reply, 0x720);

/* Each machine gives a new connection its next sequence number, skipping NONE. Retries use the same
   number so a reply to an earlier connection with the same machine can be recognized.
   link_connection.cpp sends the signed local sequence. The codec reads all 32 bits as a dword. */
struct s_network_message_connection_request
{
	dword sequence;
	dword flags;                    /* e_link_connection_flags of the sender */
};

/* A refusal echoes the sequence of the rejected request. An invalid request ends the attempt.
   An unknown machine or an address that is not ready leaves the attempt open for a retry. */
struct s_network_message_connection_refusal
{
	long receiver_sequence;
	long reason;                    /* an e_connect_refusal */
};

/* The accepting machine echoes the requester's sequence in receiver_sequence and supplies its own
   in sender_sequence. */
struct s_network_message_connection_established
{
	long receiver_sequence;
	long sender_sequence;
};

/* An established connection sends this on closing unless a new handshake replaces it.
   The receiver checks receiver_sequence and records a close by the peer regardless of the reason sent. */
struct s_network_message_connect_closed
{
	long receiver_sequence;
	long sender_sequence;
	long reason;                    /* an e_link_connection_close_reason */
};

#endif
