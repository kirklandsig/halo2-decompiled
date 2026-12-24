// @flags /O2 /arch:SSE /Gr
/* BIPED_DEATH_PHYSICS.CPP: a biped's physics changes to mode 3 (biped_on_death calls it
   when the biped lands or is knocked down); a biped that biped_is_airborne accepts also
   clears the two flags after the physics state (+0x3f8, +0x3f9) */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_biped_death_physics_header
{
    byte unknown00[8];
    byte *biped;
};

void character_physics_set_mode(void *state, long mode);
bool biped_is_airborne(long object_index);

// Switches to death physics and clears two ragdoll flags if the biped is airborne.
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
