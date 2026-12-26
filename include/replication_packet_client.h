/* Routes received packet data and delivery reports to the three replication channels. */

#ifndef REPLICATION_PACKET_CLIENT_H
#define REPLICATION_PACKET_CLIENT_H

struct s_handle_peers;
class c_replication_entity_channel;

/* Assigns the channel its bit in the shared deletion mask and clears its entity slots. */
void __fastcall replication_entity_channel_initialize(
	s_handle_peers *peers, long channel_index, c_replication_entity_channel *self);

#endif
