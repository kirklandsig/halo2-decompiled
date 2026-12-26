/* The browser shows the party leader's description, open slots and players in team and score order. */

#ifndef NETWORK_SESSION_BROWSER_SUMMARY_H
#define NETWORK_SESSION_BROWSER_SUMMARY_H

struct s_session_description;

/* Build a search or probe reply. Without a running manager, a network type and a live party, return false
   and leave output alone. A full list of machines closes all player slots to new arrivals. */
bool __stdcall network_session_build_browser_summary(s_session_description *output);

#endif
