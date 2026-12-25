// @flags /O2 /Gr
// Tells whether a biped stands steadily on another object, such as a moving platform.

#include "base_definitions.h"
#include "globals.h"
#include "biped_platform_contact.h"

struct s_biped_platform_header
{
    byte unknown00[8];
    byte *unit;
};

// A matching contact copies the support index at +0x3e4 to +0x3e8 (called weapon_index here).
// That saved index must be present. It must still match unless a platform carried the biped last tick
// (bit 1 at +0xc0) or carries it now (bit 2).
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