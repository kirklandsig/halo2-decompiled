/* Xbox Live checks the local accounts and required services before starting downloads and the friends list. */

#ifndef ONLINE_LOGON_FINISH_H
#define ONLINE_LOGON_FINISH_H

struct s_online_operation_record;

/* Stores the result and returns true only with a connection, users needing no account management
   and all required services. Only a fresh sign-in requests the three files, friends and new content. */
bool __stdcall online_logon_finish(s_online_operation_record *task);

#endif
