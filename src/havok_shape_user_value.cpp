// @flags /O2 /GL-
// Havok (third-party physics library): a constructor that clears its only
// field, the address of a static object, and a setter and getter of the
// field at offset 8.
#include "havok_type_descriptor.h"

struct s_havok_shape_description
{
    long user_value;

    s_havok_shape_description();
};

// Holds the user value that every shape is built with.
// @retail 0x2df1e0
s_havok_shape_description::s_havok_shape_description()
{
    user_value = 0;
}

extern c_havok_type_descriptor g_havok_base_type_descriptor;

struct s_havok_shape_base_type
{
    c_havok_type_descriptor fields;
};

s_havok_shape_base_type g_havok_shape_base_type = {
    c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 4, 0, 0, 0, 0) // verified at 0x378c80
};

struct c_havok_shape_user_value
{
    char unknown0[8];
    long user_value;

    s_havok_shape_base_type *havok_shape_get_base_type();
    void havok_shape_set_user_value(long const *value);
    void havok_shape_get_user_value(long *value) const;
};

// Returns the type descriptor from which those of all shapes derive.
// @retail 0x2df1f0
s_havok_shape_base_type *c_havok_shape_user_value::havok_shape_get_base_type()
{
    return &g_havok_shape_base_type;
}

// Sets the user value of a shape from its description.
// @retail 0x2df200
void c_havok_shape_user_value::havok_shape_set_user_value(long const *value)
{
    user_value = *value;
}

// Copies the user value of a shape into its description.
// @retail 0x2df210
void c_havok_shape_user_value::havok_shape_get_user_value(long *value) const
{
    *value = user_value;
}
