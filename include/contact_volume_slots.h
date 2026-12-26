/* A placed query shape tracks overlapping bodies so it can test distances, penetrations and motion against them. */

#ifndef CONTACT_VOLUME_SLOTS_H
#define CONTACT_VOLUME_SLOTS_H

#include <xmmintrin.h>
#include <stddef.h>

struct s_havok_block_header;
struct s_havok_volume_cast_request;
class c_havok_query_volume_shape;

/* Returns the block to the physics allocator using the size stored in the object. */
void __cdecl havok_query_volume_free_block(s_havok_block_header *object);

/* placed_query_shape.h and havok_transform_query_volume.h declare the same volume over different bases.
   Both use this virtual table order and keep the overlapping bodies at 0xc0.
   Bounds, casts and both pair queries require a world. A cast places the volume at start and
   refreshes its overlaps for the whole path to the destination in cast. */
#define CONTACT_VOLUME_SLOTS \
	/* Returns the full length. A name that fills the buffer leaves no terminator. An unnamed volume leaves it alone and returns zero. */ \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	/* A null name removes the registry entry. */ \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(unsigned long unused); /* Empty on transform volumes. */ \
	enum { k_transform_volume_kind = 1 }; \
	virtual long kind() { return k_transform_volume_kind; } \
	/* Writes minimum and maximum corners expanded by the world tolerance. */ \
	virtual void get_bounds(__m128 *out) const; \
	/* Listeners may veto entry. With check_duplicates set, a duplicate triggers notification without insertion. */ \
	virtual void add_body(void *item, bool check_duplicates); \
	/* Ignores shapeless bodies. Otherwise notifies listeners even on a miss and removes the last match if present. */ \
	virtual void remove_body(void *entry); \
	virtual void empty_overlap_callback(); /* empty callback */ \
	/* Casts from start. Reports path hits to collector and initial contacts to the optional start_collector. */ \
	virtual void cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast, \
		void *collector, void *start_collector); \
	virtual void query_closest_points(long collector); \
	virtual void query_penetrations(long collector); \
	/* Refreshes overlaps if the volume already belongs to a world. */ \
	virtual void set_shape(c_havok_query_volume_shape *shape);

#endif
