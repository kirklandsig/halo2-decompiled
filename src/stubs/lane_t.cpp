// stubs for the game functions outside 0x160000..0x16ffff that lane T's code
// calls and that are not decompiled yet

#include "base_definitions.h"
#include "real_math_types.h"

struct s_animation_state;
struct s_animation;

struct s_bitmap_data;

/* 0x12ce00 (lane L) is stubbed in lane_a.cpp */

/* unowned: the weapon's procedural node adjustments */
struct s_render_model_default_nodes;


/* lane R's region */

/* unowned */

/* the loading screen's callees (loading.cpp) */





/* lane O's region */

/* lane D's region: a machine's connection quality */
struct s_player_connection_statistics;
/* in the region: the collision test of one object (not decompiled yet) */
struct s_collision_test_result;
