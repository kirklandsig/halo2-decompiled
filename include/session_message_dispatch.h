/* The message dispatcher looks up the local session named in an incoming message. */

#ifndef SESSION_MESSAGE_DISPATCH_H
#define SESSION_MESSAGE_DISPATCH_H

#include "base_definitions.h"
#include "layout_checks.h"

class c_network_game_session;
class c_packet_link;
class c_network_message_type_table;
struct s_network_address_and_port;
struct s_network_observer;
struct s_network_message_gateway;
struct s_simulation_block_data;
struct s_network_message_handoff;
struct s_network_message_peer_properties;
struct s_network_message_peer_identity;
struct s_network_message_player_refuse;
struct s_network_message_player_remove;
struct s_network_message_player_properties;
struct s_network_message_parameters_request;
struct s_network_message_countdown_timer;
struct s_network_message_mode_acknowledge;
struct s_network_session_list;
struct s_session_id;

// Network startup fills these fields through s_network_dispatch_context.
class c_session_message_dispatcher
{
public:
	void remove_leaving_member(const s_session_id *message, const s_network_address_and_port *address);
	void handle_session_disband(const s_session_id *session_id, const s_network_address_and_port *sender);
	void handle_session_boot(const s_session_id *session_id, const s_network_address_and_port *sender);
	void handle_host_handoff(const s_network_message_handoff *message, long remote_index);
	void handle_host_handoff_acknowledge(const s_network_message_handoff *message, long remote_index);
	void handle_host_decline(const s_session_id *message, long remote_index);
	void handle_peer_ready(const s_session_id *message, long remote_index);
	void handle_election_refuse(const s_session_id *message, const s_network_address_and_port *address);
	void handle_peer_properties(const s_network_message_peer_properties *message, long remote_index);
	void handle_delegate_leader(const s_network_message_peer_identity *message, long remote_index);
	void handle_boot_machine(const s_network_message_peer_identity *message, long remote_index);
	void handle_player_refuse(const s_network_message_player_refuse *message, long remote_index);
	void handle_player_remove(const s_network_message_player_remove *message, long remote_index);
	void handle_player_properties(const s_network_message_player_properties *message, long remote_index);
	void handle_parameters_request(const s_network_message_parameters_request *message, long remote_index);
	void handle_countdown_timer(const s_network_message_countdown_timer *message, long remote_index);
	void handle_mode_acknowledge(const s_network_message_mode_acknowledge *message, long remote_index);
	void handle_host_transition(const s_session_id *message, long remote_index);
	void handle_host_reestablish(const s_session_id *message, const s_network_address_and_port *address);
	void handle_peer_establish(const s_session_id *message, long remote_index);
	void handle_election(const s_session_id *message, const s_network_address_and_port *address);
	void handle_membership_update(const s_session_id *message, long remote_index);
	void handle_player_add(const s_session_id *message, long remote_index);
	void handle_parameters_update(const s_session_id *message, long remote_index);
	void dispatch_connection_message(long channel_index, long message_type, long message_size, const void *message);
	void dispatch_message_from_address(const s_network_address_and_port *address, long message_type, const void *message);
	void receive_session_join_request(const struct s_network_message_session_query *message, const s_network_address_and_port *address);
	void handle_time_synchronize(const s_session_id *message, const s_network_address_and_port *address);
	void handle_view_establishment(const struct s_simulation_view_establishment *message, long channel_index);
	void handle_player_acknowledge(const struct s_player_acknowledge_message *message, long channel_index);
	void handle_synchronous_update(const s_simulation_block_data *message, long channel_index);
	void handle_player_update(const struct s_synchronous_actions_message *message, long channel_index);
	void handle_join_data_begin(const struct s_synchronous_join_message *message, long channel_index);
	void handle_join_data(long channel_index, const struct s_synchronous_gamestate_message *message,
		long payload_size, const byte *payload);
	void handle_game_results(const struct s_network_message_game_results *message, long channel_index);

	bool initialized;
	byte unknown01[3];
	c_packet_link *packet_link;
	c_network_message_type_table *messages;
	s_network_message_gateway *gateway;
	s_network_observer *observer;
	s_network_session_list *session_manager;
};
CHECK_OFFSET(c_session_message_dispatcher, session_manager, 0x14);
CHECK_SIZE(c_session_message_dispatcher, 0x18);

/* Returns the first session with a matching ID, or NULL. Skips empty slots and sessions
   that cannot supply an ID through network_session_get_key. */
c_network_game_session *__fastcall network_session_manager_find_session(
	s_network_session_list *manager, const s_session_id *session_id);

#endif
