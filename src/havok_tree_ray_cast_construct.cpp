// @flags /O2 /GL-
// Havok (third-party physics library): a constructor that clears the field
// at offset 0x44.

struct c_havok_tree_ray_cast
{
    char unknown0[0x44];
    long ray_filter;

    c_havok_tree_ray_cast();
};

// Visits nearer cells first and either keeps the closest ray hit or sends hits to a callback.
// @retail 0x2df670
c_havok_tree_ray_cast::c_havok_tree_ray_cast()
{
    ray_filter = 0;
}
