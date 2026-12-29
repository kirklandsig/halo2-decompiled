/* Sets up the packet client's entity channel when a machine joins a distributed game. */

#ifndef REPLICATION_PACKET_CLIENT_H
#define REPLICATION_PACKET_CLIENT_H

struct s_replication_entity_table;
class c_replication_entity_channel;

/* Prepares self as an entity channel on table, with no known entities or packets and sending disabled.
   The view index (0 to 14) selects the channel's bit in each deletion mask. This call does not add the channel to
   the table. The view, the record for one remote machine, does that separately with replication_table_attach_channel. */
void __fastcall replication_entity_channel_initialize(
	s_replication_entity_table *table, long view_index, c_replication_entity_channel *self);

#endif
