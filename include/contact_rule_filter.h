#ifndef CONTACT_RULE_FILTER_H
#define CONTACT_RULE_FILTER_H
#include "pair_filter_class.h"
#include "havok_reference.h"

// The game filter keeps the four query subobjects and the collision masks of its base.
class c_havok_bsp_collision_filter : public c_havok_collision_group_filter
{
public:
 virtual void *v3();
 virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long,
  c_havok_filtered_collection const *, long);
 static void *operator new(size_t size);
 static void operator delete(void *arg_0)
 {
  g_havok_memory_allocator->allocate((long)arg_0, ((c_havok_reference_counted *)arg_0)->allocation_size, 0x22);
 }
};

#endif
