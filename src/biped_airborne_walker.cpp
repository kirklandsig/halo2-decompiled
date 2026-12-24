// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"

struct s_biped_physics_mode_view
{
    byte unknown00[0x3dc];
    byte physics_mode;
};

struct s_biped_mode_header
{
    byte unknown00[8];
    s_biped_physics_mode_view *object;
};

bool biped_is_airborne(long object_index);

// Checks that the biped uses walking physics and meets the airborne conditions.
// @retail 0xe5240
bool biped_walker_is_airborne(long object_index)
{
    s_biped_physics_mode_view *object =
        ((s_biped_mode_header *)g_object_headers->data)[object_index & 0xffff].object;

    bool result = false;

    if (object->physics_mode == 1)
        result = biped_is_airborne(object_index);
    return result;
}