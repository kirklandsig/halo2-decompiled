// The virtual functions of c_contact_query_transform_volume, a shape placed in the physics world that keeps
// the bodies found in it.

#ifndef CONTACT_VOLUME_SLOTS_H
#define CONTACT_VOLUME_SLOTS_H

#include <xmmintrin.h>
#include <stddef.h>

struct s_havok_volume_allocation_header;
void __cdecl havok_query_volume_free_block(s_havok_volume_allocation_header *block);

struct s_havok_volume_cast_request;
class c_havok_query_volume_shape;

// The class is declared twice, in placed_query_shape.h and in havok_transform_query_volume.h, over different
// bases. Both declarations take their functions from here, in the order of the table, and have the bodies
// found at 0xc0.
#define CONTACT_VOLUME_SLOTS \
    virtual unsigned int copy_name(char *buffer, unsigned int size); \
    virtual void set_name(char const *name); \
    virtual void *get_type_descriptor(); \
    virtual void add_referenced_object(unsigned long unused); \
    virtual long kind() { return 1; } \
    virtual void get_bounds(__m128 *out) const; \
    virtual void add_body(void *item, bool check); \
    virtual void remove_body(void *entry); \
    virtual void slot_9(); \
    virtual void cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector, void *start_collector); \
    virtual void query_closest_points(long collector); \
    virtual void query_penetrations(long collector); \
    virtual void set_shape(c_havok_query_volume_shape *shape);

#endif
