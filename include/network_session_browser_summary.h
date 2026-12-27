/* The party's browser listing describes the session in search and probe replies.
   The leader supplies the party name and the host supplies the address. Players appear
   in order of decreasing team score, then individual score, with the lower player index first on a tie. */

#ifndef NETWORK_SESSION_BROWSER_SUMMARY_H
#define NETWORK_SESSION_BROWSER_SUMMARY_H

struct s_session_description;

/* Build the party's browser listing for a search or probe reply and return true on success.
   Without a running manager, a network type and a live party, return false and leave output alone.
   A full list of machines closes all player slots to new arrivals. */
bool __stdcall network_session_build_browser_summary(s_session_description *output);

#endif
