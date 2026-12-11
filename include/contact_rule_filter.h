#ifndef CONTACT_RULE_FILTER_H
#define CONTACT_RULE_FILTER_H
#include "pair_filter_class.h"
#include "havok_reference.h"

// The game filter keeps the four query subobjects and the collision masks of its base.
class c_1c2d40 : public c_2dfbf0
{
public:
 virtual void *v3();
 virtual hkBool function_2dfa20(kinds_2dfa20 const *const *, chain_2dfa20 const *, long,
  keyed_2df8f0 const *, long);
 static void *operator new(size_t size);
 static void operator delete(void *arg_0)
 {
  g_480118->allocate((long)arg_0, ((c_havok_reference_counted *)arg_0)->allocation_size, 0x22);
 }
};

#endif
