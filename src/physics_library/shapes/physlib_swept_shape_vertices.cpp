// @flags /O2 /GL-
// A swept shape uses its child's vertex list and vertex descriptor unchanged.

#include "physlib_swept_shape.h"

// The child as these queries see it. The functions before get_descriptor are never called here.
struct c_physlib_vertex_list_shape
{
    virtual void destructor_slot() = 0;
    virtual void copy_name_slot() = 0;
    virtual void set_name_slot() = 0;
    virtual void get_type_descriptor_slot() = 0;
    virtual void add_referenced_object_slot() = 0;
    virtual void shape_kind_slot() = 0;
    virtual void get_bounds_slot() = 0;
    virtual void reach_slot() = 0;
    virtual void cast_ray_slot() = 0;
    virtual void collect_hit_slot() = 0;
    virtual long get_descriptor() = 0;
    virtual long get_vertices() = 0;
};

// @retail 0x2dbef0
long c_physlib_swept_shape::get_descriptor()
{
    return ((c_physlib_vertex_list_shape *)child)->get_descriptor();
}

// @retail 0x2dbf00
long c_physlib_swept_shape::get_vertices()
{
    return ((c_physlib_vertex_list_shape *)child)->get_vertices();
}
