#ifndef REGISTRY_REFERENCE_31B9E0_H
#define REGISTRY_REFERENCE_31B9E0_H
#include "counted_reference_objects.h"
#include "reference_name_registry.h"

class __declspec(novtable) c_havok_named_reference : public c_reference_object
{
public:
 virtual unsigned int v1(char *buffer, unsigned int size)
 {
  if (flags & 0x8000)
   return g_48011c->copy_name((c_a const *)this, buffer, size);
  return 0;
 }
 virtual void v2(char const *name)
 {
  g_48011c->set_name((c_a const *)this, name);
  if (name) flags |= 0x8000;
  else flags &= 0x7fff;
 }
 virtual void *v3() { return &g_480120; }
 virtual void v4(dword unused) {}
};
#endif
