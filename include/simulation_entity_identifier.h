/* Writes the identifier of a simulation entity to a bitstream. */

#ifndef SIMULATION_ENTITY_IDENTIFIER_H
#define SIMULATION_ENTITY_IDENTIFIER_H

struct s_bitstream;

/* Writes the index of an entity, the low 10 bits of its identifier, and then its salt, the top 4 bits. The
   salt tells the entity from earlier ones with the same index. */
void __fastcall simulation_write_entity_identifier(long identifier, s_bitstream *stream);

#endif
