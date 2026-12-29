/* World objects, shapes and constraints share this base type descriptor. It has a name but no parent, callbacks or
   members. */

#ifndef PHYSLIB_BASE_TYPE_DESCRIPTOR_H
#define PHYSLIB_BASE_TYPE_DESCRIPTOR_H

class c_physlib_type_descriptor;

c_physlib_type_descriptor *__cdecl physlib_get_base_type_descriptor();

#endif
