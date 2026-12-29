// Two messages that anybody on the network can send to a member of a game: a request to join, and a proposal for a new
// host. The game may act on the first only for the machine that it comes from, and on the second only when a member sent it.

#include "../../../src/network/network_session_state_queries.cpp"
#include "../../../src/network/network_session_leave_query.cpp"
#include "../../../src/network/network_session_host_and_peers.cpp"
#include "limits.h"

enum { HOST_PLACE, OWN_PLACE, OTHER_PLACE, MEMBERS };

s_network_configuration g_network_configuration;
byte g_network_time_is_fixed = true;
long g_network_time_fixed_value = 1000;
long network_clock_now(void) { return g_network_time_fixed_value; }

/* The machine that a message comes from, as the address of its sender says. */
static s_session_member_identity sender;
static bool sender_known;
bool transport_security_resolve_address(const s_network_address_and_port *, long, long *, XNKID *, XNKEY *, XNADDR *machine)
{
	memcpy(machine, &sender, sizeof(*machine));
	return sender_known;
}

/* The host has not answered for a while, which is when a member may take part in an election. */
bool network_observer_channel_is_responsive(s_network_observer *, long, long) { return false; }
void network_session_enter_state_election(c_network_game_session *session) { session->state = _network_session_state_election; }
bool session_peer_map_update_reachable(s_session_member_identity *, s_session_peer_map *, s_session_member_identity *) { return false; }
bool session_peer_map_set_agreement(s_session_peer_map *, const s_session_member_identity *, bool) { return false; }

/* Counts the requests that the session passes on. */
class c_counting_listener : public c_network_session_listener
{
public:
	long requests;
	virtual void session_client_receive_join_request(const s_network_address_and_port *, const s_session_join_request *) { requests++; }
	virtual void session_client_member_left(const s_session_id *) {}
	virtual void session_client_session_closed() {}
	virtual bool session_client_player_may_join(const XUID *) { return true; }
};

/* Returns the identity of a machine, which is one byte repeated. Each machine has a byte of its own: the member at place i
   of the session has i + 1, and a stranger has the first byte after the members'. */
static s_session_member_identity machine_of(byte identity_byte)
{
	s_session_member_identity identity;
	memset(&identity, identity_byte, sizeof(identity));
	return identity;
}

/* Returns a session with three machines. The caller chooses the session state and the local machine's place. */
static c_network_game_session *session_of_three(long state, long own)
{
	static byte memory[sizeof(c_network_game_session)], observer[sizeof(s_network_observer)];
	c_network_game_session *session = (c_network_game_session *)memory;

	memset(memory, 0, sizeof(memory));
	session->observer = (s_network_observer *)observer;
	session->state = state;
	session->has_session_key = true;
	session->membership_version = 1;
	session->member_count = MEMBERS;
	session->max_member_count = MAXIMUM_PLAYERS_PER_SESSION;
	session->host_member_index = HOST_PLACE;
	session->local_member_index = own;
	for (byte i = 0; i < MEMBERS; i++)
		session->members[i].identity = machine_of(i + 1);
	return session;
}

/* Returns true if the host passes exactly one join request to its listener.
   The request names the machine made from identity_byte. The address it comes from belongs to sender if sender_known is
   true, and to no known machine otherwise. */
static bool host_takes_request_for(byte identity_byte)
{
	static c_counting_listener listener;
	c_network_game_session *session = session_of_three(_network_session_state_hosting, HOST_PLACE);
	s_network_message_joining_request message;
	s_network_address_and_port address;

	memset(&message, 0, sizeof(message));
	memset(&address, 0, sizeof(address));
	message.request.member_identity = machine_of(identity_byte);
	session->listener = &listener;
	listener.requests = 0;
	network_session_handle_join_request(session, (const s_network_message_session_query *)&message, &address);
	return listener.requests == 1;
}

/* Returns true if a member whose host is silent begins an election on the sender's proposal.
   Stores the reason for refusal in *refusal, or NONE if the member gives no reason. */
static bool member_begins_election(long *refusal)
{
	c_network_game_session *session = session_of_three(_network_session_state_established, OWN_PLACE);
	s_network_message_election message;
	s_network_address_and_port address;
	s_session_member_identity host;
	bool has_host = false;

	memset(&message, 0, sizeof(message));
	memset(&address, 0, sizeof(address));
	message.map.previous_host = session->members[HOST_PLACE].identity;
	message.map.proposed_host = session->members[OTHER_PLACE].identity;
	message.map.host_member_index = OTHER_PLACE;
	message.map.membership_version = session->membership_version;
	*refusal = NONE;
	network_session_handle_election(session, &address, &message, refusal, &has_host, &host);
	return session->state == _network_session_state_election;
}

static void port_test(void)
{
	byte const other_member_identity_byte = OTHER_PLACE + 1;
	byte const stranger_identity_byte = MEMBERS + 1;
	long refusal;

	sender_known = true;
	sender = machine_of(other_member_identity_byte);
	limit_check(host_takes_request_for(other_member_identity_byte), "a machine's request for itself is taken");
	limit_check(member_begins_election(&refusal) && refusal == NONE, "a member's proposal begins an election");
	sender = machine_of(stranger_identity_byte);
	limit_check(host_takes_request_for(stranger_identity_byte), "a new machine's request for itself is taken");
	limit_check(!host_takes_request_for(other_member_identity_byte),
		"a request that does not come from the machine it names is refused");
	limit_check(!member_begins_election(&refusal), "the proposal of a machine that is no member begins none");
	limit_check(refusal == _election_refusal_unknown_sender, "and that machine is told that it is unknown");
	sender_known = false;
	limit_check(!host_takes_request_for(other_member_identity_byte),
		"a request from an address that names no machine is refused");
}
