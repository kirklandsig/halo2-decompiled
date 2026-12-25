// Reference objects store their names in a shared registry. Flag 0x8000 tells the object
// whether to look up its name when a caller requests a copy.

#ifndef HAVOK_NAMED_REFERENCE_H
#define HAVOK_NAMED_REFERENCE_H
#include "counted_reference_objects.h"
#include "reference_name_registry.h"

class __declspec(novtable) c_havok_named_reference : public c_reference_object
{
public:
 virtual unsigned int copy_name(char *buffer, unsigned int size)
 {
  if (size_and_flags & 0x8000)
   return g_havok_object_name_registry->copy_name((c_havok_object_base const *)this, buffer, size);
  return 0;
 }
 virtual void set_name(char const *name)
 {
  g_havok_object_name_registry->set_name((c_havok_object_base const *)this, name);
  if (name) size_and_flags |= 0x8000;
  else size_and_flags &= 0x7fff;
 }
 virtual void *get_type_descriptor() { return &g_havok_base_type_descriptor; }
 virtual void add_referenced_object(dword unused) {}
};
#endif
