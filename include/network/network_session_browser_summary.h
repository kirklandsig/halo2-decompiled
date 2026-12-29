/* The party's browser listing describes the session in search and probe replies.
   The leader supplies the party name and the host supplies the address. Players appear
   in order of decreasing team score, then individual score, with the lower player index first on a tie. */

#ifndef NETWORK_SESSION_BROWSER_SUMMARY_H
#define NETWORK_SESSION_BROWSER_SUMMARY_H

struct s_session_description;

/* Build the party's browser listing for a search or probe reply and return true if the manager
   is running, the party is live and its network type is not _network_session_type_offline.
   Otherwise return false and leave output alone. When the machine limit is reached, the listing
   shows no open player slots. */
bool __stdcall network_session_build_browser_summary(s_session_description *output);

#endif
