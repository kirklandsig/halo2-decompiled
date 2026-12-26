/* The identifier of a simulation entity and how it is written to a bitstream, with two sizes that all channels of
   the replication share. */

#ifndef SIMULATION_ENTITY_IDENTIFIER_H
#define SIMULATION_ENTITY_IDENTIFIER_H

struct s_bitstream;

enum
{
	k_entity_index_bits = 10,
	k_entity_index_mask = 0x3ff,
	k_entity_salt_bits = 4,
	k_entity_salt_shift = 28,
	k_entity_salt_count = 16,
	k_entity_slot_count = 1 << k_entity_index_bits
};

/* What a channel reads from a packet comes in blocks of up to eight payloads. Each is an address and a size. */
enum { k_replication_payload_capacity = 8 };

/* Writes the index of an entity, the low 10 bits of its identifier, and then its salt, the top 4 bits. The
   salt tells the entity from earlier ones with the same index. */
void __fastcall simulation_write_entity_identifier(long identifier, s_bitstream *stream);

#endif
