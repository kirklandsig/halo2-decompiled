/* Clears outstanding packets and queued events for every attached event sender. */

#ifndef REPLICATION_SENDER_RESET_H
#define REPLICATION_SENDER_RESET_H

struct s_sender_tables;

void __fastcall replication_table_clear_senders(s_sender_tables *senders);

#endif
