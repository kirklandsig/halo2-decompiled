// @flags /O2 /Gr
// Runs the actions that a unit has under way, once a tick. unit_request_dispatch.cpp has the request types
// that start them and their handlers.
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "unit_request_ticks.h"
#include "unit_request_dispatch.h"

struct s_unit_request;
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

// The handlers of a request type, as unit_request_dispatch.cpp describes them.
struct s_unit_request_definition
{
    t_unit_request_proc perform;
    t_unit_request_update_proc update;
    t_unit_request_end_proc finished;
    t_unit_request_end_proc interrupted;
};

struct s_request_owner_object_slot
{
    byte unknown00[8];
    byte *object;
};

// The start of a unit's actions, at the offset that the unit holds at +0x346: a bit for each active request
// type.
struct s_unit_action_flags
{
    dword unknown00;
    dword active[2];
};

// Updates each active action and clears those whose update handler returns false. Returns whether any goes
// on. Actions without an update handler stay active here and do not count.
// @retail 0xe6830
bool __stdcall unit_action_advance_active_requests(long unit_index)
{
    s_unit_record *object = (s_unit_record *)((s_request_owner_object_slot *)g_object_headers->data)[unit_index & 0xffff].object;
    s_unit_action_flags *block = (s_unit_action_flags *)((byte *)object + object->actions_offset);
    bool result = false;
    for (long type = 0; type < k_unit_request_count; type++)
    {
        dword mask = 1UL << (type & 31);
        if (block->active[type >> 5] & mask)
        {
            t_unit_request_update_proc update = g_unit_request_definition_table[type]->update;
            if (update)
            {
                if (update(unit_index, type))
                    result = true;
                else
                {
                    // Written this way to match the original's code.
                    long byte_offset = (type >> 5) * 4;
                    *(dword *)(byte_offset + (byte *)block + 4) &= ~mask;
                }
            }
        }
    }
    return result;
}
