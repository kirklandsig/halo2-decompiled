/* The session browser shows the party's name, open slots and players from the session manager's session_a. */

#ifndef NETWORK_SESSION_BROWSER_SUMMARY_H
#define NETWORK_SESSION_BROWSER_SUMMARY_H

struct s_session_browser_summary;

/* The host builds this description for search replies and quality of service probes. A session needs a
   network type and a live membership before it can appear in the browser. */
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *output);

#endif
