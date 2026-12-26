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

/* A received block holds up to eight payloads, each with a byte count, a type and an address.
   A chain of four entities needs all eight for creation data and state. */
enum { k_replication_payload_capacity = 8 };

struct s_bitstream;

/* Writes the low 10 bits of the identifier (slot), then its high 4 bits (salt).
   The receiver clears the intervening bits, so NONE cannot be transmitted this way. */
void __fastcall simulation_write_entity_identifier(long identifier, s_bitstream *stream);

#endif
