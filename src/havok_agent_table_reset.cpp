// @flags /O2 /GL-
// Havok (third-party physics library): the collision dispatcher's tables of handlers for pairs of shape
// types set back to their defaults, and the switch for its check on the order of registration.

#include "havok_dispatcher_views.h"

// The default handlers do nothing.
static void __cdecl default_handler_a(void)
{
}

static void __cdecl default_handler_b(void)
{
}

static void __cdecl default_handler_c(void)
{
}

// Every pair of shape types gets the dispatcher's default function for creating an agent and three handlers
// that do nothing. The weight is the level of the pair's registration; 100 is above any real level, so the
// first agent registered for a pair never counts as replacing a more specialized one.
// @retail 0x2e5990
void s_havok_agent_reset_view::reset()
{
    for (int i = 0; i < 32; i++)
    {
        for (int j = 0; j < 32; j++)
        {
            entry[i][j] = default_entry;
            first[i][j] = default_handler_a;
            second[i][j] = default_handler_b;
            third[i][j] = default_handler_c;
            cell[i][j].weight = 100;
        }
    }
}

#include "havok_agent_table.h"

// Turns on or off the check that a new agent does not replace a more specialized one.
// The flag is passed in a class of its own to match the original's code.
// @retail 0x2e5a10
void s_havok_collision_dispatcher::havok_agent_table_check_overrides(s_havok_agent_override_check override_check)
{
    checks_overrides = override_check.checks_overrides;
}
