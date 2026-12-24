// @flags /O2 /GL-
// The collision dispatcher identifies a transform shape by kind 21.

struct c_havok_transform_shape_kind
{
    long havok_transform_shape_get_kind();
};

// @retail 0x2de7a0
long c_havok_transform_shape_kind::havok_transform_shape_get_kind()
{
    return 0x15;
}
