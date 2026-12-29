/* Returning the contact speed limiter's block to the physics allocator if construction fails. */

#ifndef PHYSLIB_CONTACT_LISTENER_FREE_H
#define PHYSLIB_CONTACT_LISTENER_FREE_H

struct s_physlib_block_header;

enum { k_physlib_contact_listener_allocation_tag = 0xb };

/* Gives the block back to the allocator, with the size that the object keeps and the listener's usage tag. */
void __cdecl physlib_contact_listener_free_block(s_physlib_block_header *object);

#endif
