/* A unit can have several actions in progress, including a reload in either hand. */

#ifndef UNIT_ACTION_STATUS_H
#define UNIT_ACTION_STATUS_H

/* Test the action's active bit. The unit must exist and action_type must index
   g_unit_request_definition_table (0 to 59). */
bool __fastcall unit_action_active(long unit_index, long action_type);

#endif
