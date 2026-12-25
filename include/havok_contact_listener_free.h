/* Freeing the memory of the listener that slows bodies down on contacts (c_Havok_contact_speed_limiter). */

#ifndef HAVOK_CONTACT_LISTENER_FREE_H
#define HAVOK_CONTACT_LISTENER_FREE_H

struct s_havok_contact_listener_block;

/* Gives the block back to the allocator, with the size that the object keeps and the usage tag 0xb. */
void __cdecl havok_contact_listener_free_block(s_havok_contact_listener_block *object);

#endif
