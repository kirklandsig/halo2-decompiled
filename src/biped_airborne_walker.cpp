// @flags /O2 /Gr
// Tells whether a walking biped is in the air, which keeps its physics body from going to sleep.

#include "base_definitions.h"
#include "globals.h"
#include "biped_airborne_walker.h"
#include "biped_airborne.h"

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

// Holds only in the walking physics mode (1). biped_is_airborne alone also accepts a fallen body (mode 3).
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