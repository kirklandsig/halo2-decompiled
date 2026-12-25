/* Havok uses these accessors to anchor constraints, restore body motion and check collision pairs. */

#ifndef HAVOK_WORLD_BODY_ACCESS_H
#define HAVOK_WORLD_BODY_ACCESS_H

struct s_havok_entity_allocation_header;
class hkWorld;

/* Return the entity block with its stored size and tag 0x28. */
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

/* A constraint that connects a body to the world uses this fixed body as its other endpoint. */
unsigned char *__fastcall havok_world_get_fixed_body(hkWorld *world);

#endif
