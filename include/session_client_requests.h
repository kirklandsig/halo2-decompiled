/* The match host checks incoming players against the published roster. */

#ifndef SESSION_CLIENT_REQUESTS_H
#define SESSION_CLIENT_REQUESTS_H

/* An unavailable host refuses the whole queue. */
void __stdcall session_client_update_requests(void *object);

#endif
