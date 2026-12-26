// @flags /O2 /GL-
// Every shape description starts with a user value that defaults to zero.
// The base shape descriptor covers this field for all derived shapes.

#include "havok_type_descriptor.h"
#include "havok_shape_user_value.h"
#include "havok_object_base.h"

struct s_havok_shape_description
{
    long user_value;

    s_havok_shape_description();
};

// @retail 0x2df1e0
s_havok_shape_description::s_havok_shape_description()
{
    user_value = 0;
}

struct s_havok_shape_base_type
{
    c_havok_type_descriptor fields;
};

s_havok_shape_base_type g_havok_shape_base_type = {
    c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 4, 0, 0, 0, 0)
};

struct c_havok_shape_user_value
{
    char reference_header[8];
    long user_value;

    s_havok_shape_base_type *havok_shape_get_base_type();
    void havok_shape_set_user_value(long const *value);
    void havok_shape_get_user_value(long *value) const;
};

// @retail 0x2df1f0
s_havok_shape_base_type *c_havok_shape_user_value::havok_shape_get_base_type()
{
    return &g_havok_shape_base_type;
}

// @retail 0x2df200
void c_havok_shape_user_value::havok_shape_set_user_value(long const *value)
{
    user_value = *value;
}

// @retail 0x2df210
void c_havok_shape_user_value::havok_shape_get_user_value(long *value) const
{
    *value = user_value;
}
