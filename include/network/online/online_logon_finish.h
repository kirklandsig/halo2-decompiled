/* The game checks the connection, accounts and required services to finish an Xbox Live sign-in or a change
   of users. */

#ifndef ONLINE_LOGON_FINISH_H
#define ONLINE_LOGON_FINISH_H

struct s_online_operation_record;

/* Checks a new sign-in or a change of users. Returns true on success and stores an e_online_logon_status in
   task->result. Success requires a connection, a user list, no account needing management and all required
   services. On success, either operation refreshes mute lists, presence, voice and user settings.
   Only a fresh sign-in starts the shared downloads and friends service and checks for new content. */
bool __stdcall online_logon_finish(s_online_operation_record *task);

#endif
