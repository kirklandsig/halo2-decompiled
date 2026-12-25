// @flags /O2 /arch:SSE /Gr
/* Changes a biped to the physics of a fallen body (mode 3), when it dies or is knocked down. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "biped_death_physics.h"
#include "character_motion_and_contacts.h"
#include "biped_airborne.h"

struct s_biped_death_physics_header
{
    byte unknown00[8];
    byte *biped;
};

// For an airborne biped, also clears the ticks on the ground (+0x3f8) and in contact (+0x3f9) of the ragdoll
// state. The change of the mode has already cleared both.
// @retail 0xe5790
void biped_set_death_physics(long object_index)
{
    byte *biped = ((s_biped_death_physics_header *)g_object_headers->data)[object_index & 0xffff].biped;

    character_physics_set_mode(biped + 0x3dc, 3);
    if (biped_is_airborne(object_index))
    {
        biped[0x3f9] = 0;
        biped[0x3f8] = 0;
    }
}
