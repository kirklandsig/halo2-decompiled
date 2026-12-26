/* Returning the contact speed limiter's block to the physics allocator if construction fails. */

#ifndef HAVOK_CONTACT_LISTENER_FREE_H
#define HAVOK_CONTACT_LISTENER_FREE_H

struct s_havok_block_header;

enum { k_havok_contact_listener_allocation_tag = 0xb };

/* Gives the block back to the allocator, with the size that the object keeps and the listener's usage tag. */
void __cdecl havok_contact_listener_free_block(s_havok_block_header *object);

#endif
