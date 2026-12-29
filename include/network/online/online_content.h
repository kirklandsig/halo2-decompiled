/* Checks for new content to download. online_content.cpp also defines content_find_first and
   content_find_next to walk downloaded packages on the hard disk. multiplayer_map_packages.h defines
   s_content_item and declares level_load_map_patch, which loads a map from a package. */

#ifndef ONLINE_CONTENT_H
#define ONLINE_CONTENT_H

/* Cleared just before asking the service about new content, even if the request fails.
   Set when the service reports new content. */
extern bool g_online_offering_has_unseen_downloads;

/* Starts a check for new content and returns its task index, or NONE if the check cannot start. */
long __fastcall online_offering_check_new_content(void);

#endif
