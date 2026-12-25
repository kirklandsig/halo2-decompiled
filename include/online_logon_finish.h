/* The last step of an Xbox Live logon, once its connection is up: checks the users and services, then
   starts everything that needs the logon. */

#ifndef ONLINE_LOGON_FINISH_H
#define ONLINE_LOGON_FINISH_H

struct s_online_operation_record;

/* Only a new logon (type 0) requests the three files, friends list and content check. */
bool __stdcall online_logon_finish(s_online_operation_record *task);

#endif
