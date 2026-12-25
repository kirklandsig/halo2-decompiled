/* Signs players in to Xbox Live and out again: the logon with up to four users at once, the services it
   asks for, and what depends on the users, such as mute lists, passcodes and the presence that friends
   see. */

#ifndef ONLINE_LOGON_H
#define ONLINE_LOGON_H

#include "base_definitions.h"

struct s_online_operation_record;

/* Tells how the logon went for its users: 2 if an account needs management, 1 if one has a message, else
   0. */
long __fastcall online_get_logon_users_status(void);

/* The same as online_get_logon_users_status, for a task that changed the users of the logon. */
long __fastcall online_task_get_change_logon_status(s_online_operation_record *task);

/* Gets the passcode key of a controller button, or 0 for a button that no passcode can use. */
byte __fastcall online_passcode_from_button(byte button);

/* With a logon task, cancels pending transfers and disposes of all online tasks. */
void __fastcall online_logon_end(void);

/* Turns the result code of an online file task into a status from 0 (success) to 5 and reports it to the
   request that the task was for. */
void __fastcall online_file_task_finished(long result, long task_index);

/* Signs a user out: closes the tasks of the controller and takes the user out of the logon (task type 1),
   or ends the logon if nobody else is left. Returns the task or NONE. */
long __stdcall online_logon_remove_user(long controller);

#endif
