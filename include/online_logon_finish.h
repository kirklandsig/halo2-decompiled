/* Xbox Live checks the local accounts and required services before starting downloads and the friends list. */

#ifndef ONLINE_LOGON_FINISH_H
#define ONLINE_LOGON_FINISH_H

struct s_online_operation_record;

/* Stores an e_online_logon_status in task->result. Success requires a connection, a user list,
   no account needing management and all required services. A change of users also refreshes mute lists,
   presence, voice and user settings. Only a fresh sign-in starts the shared downloads and friends service
   and checks for new content. */
bool __stdcall online_logon_finish(s_online_operation_record *task);

#endif
