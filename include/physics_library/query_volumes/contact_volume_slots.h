/* A transform volume holds a collision shape and the transform that places it. It tracks overlapping
   bodies so it can test distances, penetrations and motion against them. CONTACT_VOLUME_SLOTS declares
   the virtual functions in both classes that describe the volume. */

#ifndef CONTACT_VOLUME_SLOTS_H
#define CONTACT_VOLUME_SLOTS_H

#include <xmmintrin.h>
#include <stddef.h>

struct s_physlib_block_header;
struct s_physlib_volume_cast_request;
class c_physlib_query_volume_shape;

/* Frees the volume's storage through the physics allocator. The object supplies the block size. */
void __cdecl physlib_query_volume_free_block(s_physlib_block_header *object);

/* placed_query_shape.h and physlib_transform_query_volume.h declare the same volume over different bases.
   Both use this virtual table order and keep the overlapping bodies at 0xc0.
   Bounds, casts and both pair queries require a world. A cast places the volume at start and
   refreshes its overlaps for the whole path to the destination in cast. */
#define CONTACT_VOLUME_SLOTS \
	/* Copies up to size bytes of the volume's name and returns its full length. A name that fills the buffer leaves no terminator. An unnamed volume leaves the buffer alone and returns zero. */ \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	/* Registers a copy of the volume's name. A null name removes the registry entry. */ \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(unsigned long unused); /* Empty on transform volumes. */ \
	enum { k_transform_volume_kind = 1 }; \
	virtual long kind() { return k_transform_volume_kind; } \
	/* Writes minimum and maximum corners expanded by the world tolerance. */ \
	virtual void get_bounds(__m128 *out) const; \
	/* Adds a body to the overlap list if it has a shape and the listeners accept it. With check_duplicates set, a duplicate triggers notification without insertion. */ \
	virtual void add_body(void *body, bool check_duplicates); \
	/* Notifies listeners and removes the body's last occurrence from the overlap list. Shapeless bodies are ignored. Other bodies trigger notification even on a miss. */ \
	virtual void remove_body(void *entry); \
	virtual void on_overlap_refilter(); /* Does nothing. PHYSLIB_QUERY_VOLUME_METHODS in physlib_virtual_methods.h tells when the world can call it. */ \
	/* Casts from start. Reports path hits to collector and initial contacts to the optional start_collector. */ \
	virtual void cast_bodies(__m128 const *start, s_physlib_volume_cast_request const *cast, \
		void *collector, void *start_collector); \
	/* Tests each overlapping body for closest points and sends any hits to the collector at this address. */ \
	virtual void query_closest_points(long collector); \
	virtual void query_penetrations(long collector); /* Reports each overlapping body that penetrates the shape to the collector. */ \
	/* Replaces the volume's query shape. Refreshes overlaps if the volume already belongs to a world. */ \
	virtual void set_shape(c_physlib_query_volume_shape *shape);

#endif
