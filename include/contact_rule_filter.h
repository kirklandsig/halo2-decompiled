// The collision filter that the game gives to the physics world: the filter by groups with the game's own
// test for the children of a shape collection.

#ifndef CONTACT_RULE_FILTER_H
#define CONTACT_RULE_FILTER_H
#include "pair_filter_class.h"
#include "havok_reference.h"

// It adds no fields to its base. get_type_descriptor gives the address of its type record, and the test of a child is that of
// c_contact_rule_filter::accepts in havok_world.cpp.
class c_havok_bsp_collision_filter : public c_havok_collision_group_filter
{
public:
 virtual void *get_type_descriptor();
 virtual hkBool havok_mask_filter_test_child(s_havok_shape_kind_flags const *const *, s_havok_filtered_shape_chain const *, long,
  c_havok_filtered_collection const *, long);
 static void *operator new(size_t size);
 // This call to the allocator gives the block back.
 static void operator delete(void *block)
 {
  g_havok_memory_allocator->release_block((long)block, ((c_havok_reference_counted *)block)->allocation_size, 0x22);
 }
};

#endif
