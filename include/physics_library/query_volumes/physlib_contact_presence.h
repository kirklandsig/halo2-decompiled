/* A query volume tests a shape for overlaps and reports the bodies it finds to a callback. c_contact_presence is
   the simplest callback. It only records whether any body counted as a hit. */

#ifndef PHYSLIB_CONTACT_PRESENCE_H
#define PHYSLIB_CONTACT_PRESENCE_H

#include "physlib_components.h"

enum
{
	k_physlib_query_callback_tag = 0x1a,
	k_physlib_query_callback_bytes = 8
};

struct s_contact_body_view;

/* Receives the bodies that a query finds. */
class c_contact_callback
{
public:
	__forceinline c_contact_callback() {}
	__forceinline c_contact_callback(bool initially_found) : found(initially_found) {}
	virtual ~c_contact_callback() {}
	virtual void hit(void const *query, s_contact_body_view const *body) = 0;
	bool found;
	byte unknown05[3];
	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			k_physlib_query_callback_bytes, k_physlib_query_callback_tag);
	}
};

/* Sets found when the root body of the hit is a rigid body with an entity and the hit shape's
   material has no contact exclusion code (contact_exclusion_code in contact_shape.h, which
   excludes shapes from position tests). Clear found before reusing the callback for another position. */
class c_contact_presence : public c_contact_callback
{
public:
	__forceinline c_contact_presence() : c_contact_callback(false) {}
	virtual void hit(void const *query, s_contact_body_view const *body);
	long unknown08; // Stack queries keep this extra word to match the original's code.
};

#endif
