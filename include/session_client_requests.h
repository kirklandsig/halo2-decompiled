/* The match host checks incoming players against the published roster and ranks parties asking for places. */

#ifndef SESSION_CLIENT_REQUESTS_H
#define SESSION_CLIENT_REQUESTS_H

/* session_client points to the match host's c_session_client. An unavailable host refuses the whole queue.
   Otherwise it checks requests that reserve no places first. Its mode determines whether to hold,
   refuse or rank party reservations. Before admitting parties it drops other parties still missing
   a player after the allotted wait and scores the queue again after each admission. */
void __stdcall session_client_update_requests(void *session_client);

#endif
