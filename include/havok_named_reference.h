// Reference objects store their names in a shared registry. Flag 0x8000 tells the object
// whether to look up its name when a caller requests a copy.

#ifndef HAVOK_NAMED_REFERENCE_H
#define HAVOK_NAMED_REFERENCE_H
#include "counted_reference_objects.h"
#include "reference_name_registry.h"

class __declspec(novtable) c_havok_named_reference : public c_reference_object
{
public:
 virtual unsigned int v1(char *buffer, unsigned int size)
 {
  if (flags & 0x8000)
   return g_havok_object_name_registry->copy_name((c_a const *)this, buffer, size);
  return 0;
 }
 virtual void v2(char const *name)
 {
  g_havok_object_name_registry->set_name((c_a const *)this, name);
  if (name) flags |= 0x8000;
  else flags &= 0x7fff;
 }
 virtual void *v3() { return &g_havok_base_type_descriptor; }
 virtual void v4(dword unused) {}
};
#endif
