// @flags /O2 /GL-
// Havok (third-party physics library): returns a constant.

struct c_havok_transform_shape_kind
{
    long havok_transform_shape_get_kind();
};

// Returns the type number of a shape that places a child by a transform.
// @retail 0x2de7a0
long c_havok_transform_shape_kind::havok_transform_shape_get_kind()
{
    return 0x15;
}
