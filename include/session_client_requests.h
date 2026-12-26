/* The match host checks incoming players against the published roster and ranks parties asking for places. */

#ifndef SESSION_CLIENT_REQUESTS_H
#define SESSION_CLIENT_REQUESTS_H

/* An unavailable host refuses the whole queue. Otherwise the session client checks individual joins
   first. Its mode determines whether parties wait, get refused or compete for the remaining places. */
void __stdcall session_client_update_requests(void *session_client);

#endif
