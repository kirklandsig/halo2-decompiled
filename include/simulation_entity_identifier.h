/* Writes the identifier of a simulation entity to a bitstream. */

#ifndef SIMULATION_ENTITY_IDENTIFIER_H
#define SIMULATION_ENTITY_IDENTIFIER_H

struct s_bitstream;

enum
{
	k_entity_index_bits = 10,
	k_entity_index_mask = 0x3ff,
	k_entity_salt_bits = 4,
	k_entity_salt_shift = 28,
	k_entity_salt_count = 16
};

/* Writes the index of an entity, the low 10 bits of its identifier, and then its salt, the top 4 bits. The
   salt tells the entity from earlier ones with the same index. */
void __fastcall simulation_write_entity_identifier(long identifier, s_bitstream *stream);

#endif
