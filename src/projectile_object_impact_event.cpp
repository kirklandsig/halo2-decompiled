// @flags /O2 /arch:SSE /Gr
/* The network event that a projectile has hit an object: a client that receives it plays the impact effects.
   The other methods of the event are in simulation_item_events.cpp and simulation_object_entities.cpp. */

#include "tag_groups.h"
#include "unit_requests.h"
#include "effects.h"
#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "item_and_device_entities.h"
#include <string.h>
#include <xmmintrin.h>
#include "map_tags_and_load_progress.h"
#include "projectiles.h"
#include "record_pool.h"
#include "simulation_entity_object.h"

// Plays the hit on the first entity's node (+0x38) using the direction, point and normal (+0xc, +0x18,
// +0x24) and material (+0x30). The flag at +0x34 selects the alternate effect for a slow or sticking hit
// before the timer starts. Invalid definitions (+0) or scales (+4, +8) outside 0 to 1 skip playback.
// @retail 0xa1df0
bool c_projectile_object_impact_effect_event::v11(long a, long const *entities, long c, void const *data)
{
    // Even an ignored event returns true.
    long object = simulation_entity_get_object(entities[0]);
    if (object == NONE)
        return true;
    {
        byte const *event = (byte const *)data;
        if (*(long const *)event != NONE && cache_tag_get_in_group(_tag_code_projectile, *(long const *)event) &&
            !(0.0f > *(real const *)(event + 4) || *(real const *)(event + 4) > 1.0f ||
            0.0f > *(real const *)(event + 8) || *(real const *)(event + 8) > 1.0f))
            projectile_play_impact_effects(*(long const *)event, *(real const *)(event + 4), *(real const *)(event + 8),
                (vector3f const *)(event + 0xc), (point3f const *)(event + 0x18),
                (vector3f const *)(event + 0x24), *(word const *)(event + 0x30), true,
                object, *(long const *)(event + 0x38), *(bool const *)(event + 0x34));
    }
    return true;
}
