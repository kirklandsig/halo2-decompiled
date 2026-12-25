/* The current action of a unit. */

#ifndef UNIT_ACTION_STATUS_H
#define UNIT_ACTION_STATUS_H

/* The action type is an index into g_unit_request_definition_table, 0 to 59. The unit must exist. */
bool __fastcall unit_action_active(long unit_index, long action_type);

#endif
