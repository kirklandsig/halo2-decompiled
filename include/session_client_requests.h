/* The match host checks incoming players against the published roster and ranks parties asking for places. */

#ifndef SESSION_CLIENT_REQUESTS_H
#define SESSION_CLIENT_REQUESTS_H

/* Answers the queued requests to join this machine's match session. session_client points to its c_session_client.
   A machine that is not the host or cannot accept joins refuses the whole queue. Otherwise requests that
   reserve no places come first. For parties that want places the client's mode (e_session_client_mode) tells
   whether to hold, refuse or rank them. Before admitting a party the host drops other parties still missing
   a player after the allotted wait, and it scores the queue again after each admission. */
void __stdcall session_client_update_requests(void *session_client);

#endif
