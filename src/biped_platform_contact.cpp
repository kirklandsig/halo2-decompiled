// @flags /O2 /Gr
// Tells whether a biped stands steadily on another object, such as a moving platform.

#include "base_definitions.h"
#include "globals.h"

struct s_biped_platform_header
{
    byte unknown00[8];
    byte *unit;
};

// +0x3e4 is the object that carries the biped, and +0x3e8 takes over its index when a contact update reports
// the same object. The support is stable when +0x3e8 is set and either still equals +0x3e4 or a moving
// platform carries the biped (bits 1 and 2 of the word at +0xc0).
// @retail 0xe58e0
bool biped_has_stable_support(long unit_index)
{
    byte *unit =
        ((s_biped_platform_header *)g_object_headers->data)[unit_index & 0xffff].unit;

    long weapon_index = *(long *)(unit + 0x3e8);
    bool result = false;

    if (weapon_index != NONE)
    {
        word flags = *(word *)(unit + 0xc0);

        byte flag_1 = (byte)(flags >> 1);
        byte flag_2 = (byte)(flags >> 2);

        if (flag_1 & 1)
            result = true;
        else if (flag_2 & 1)
            result = true;
        else if (weapon_index == *(long *)(unit + 0x3e4))
            result = true;
    }

    return result;
}