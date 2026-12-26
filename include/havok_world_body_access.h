/* If entity construction fails, Havok returns the allocated block to the game.
   Constraints use a fixed body to anchor one end to the world. */

#ifndef HAVOK_WORLD_BODY_ACCESS_H
#define HAVOK_WORLD_BODY_ACCESS_H

struct s_havok_entity_allocation_header;
class hkWorld;

/* Return the entity block with its stored size and tag 0x28. */
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);

/* Returns the world's fixed body without taking a reference. The game gives it component index NONE. */
unsigned char *__fastcall havok_world_get_fixed_body(hkWorld *world);

#endif
