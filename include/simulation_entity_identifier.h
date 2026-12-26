/* A simulation entity has a slot and a salt that distinguishes successive occupants. Replication
   channels group the data they receive into payloads. */

#ifndef SIMULATION_ENTITY_IDENTIFIER_H
#define SIMULATION_ENTITY_IDENTIFIER_H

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

struct s_bitstream;

/* Writes the low 10 bits of the identifier (slot), then its high 4 bits (salt). */
void __fastcall simulation_write_entity_identifier(long identifier, s_bitstream *stream);

#endif
