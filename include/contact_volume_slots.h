#ifndef CONTACT_VOLUME_SLOTS_H
#define CONTACT_VOLUME_SLOTS_H

#include <xmmintrin.h>
#include <stddef.h>

struct s_havok_volume_allocation_header;
void __cdecl havok_query_volume_free_block(s_havok_volume_allocation_header *block);

struct s_havok_volume_cast_request;
class c_havok_query_volume_shape;

// Retail 0x41382c. Construction and destruction use separate views of the
// same volume, with the overlap array at 0xc0 in both.
#define CONTACT_VOLUME_SLOTS \
    virtual unsigned int v1(char *buffer, unsigned int size); \
    virtual void v2(char const *name); \
    virtual void *v3(); \
    virtual void v4(unsigned long unused); \
    virtual long kind() { return 1; } \
    virtual void get_bounds(__m128 *out) const; \
    virtual void add_body(void *item, bool check); \
    virtual void remove_body(void *entry); \
    virtual void slot_9(); \
    virtual void cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector, void *start_collector); \
    virtual void query_second(long collector); \
    virtual void query_first(long collector); \
    virtual void set_shape(c_havok_query_volume_shape *shape);

#endif
