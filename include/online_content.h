/* The check for new content to download. multiplayer_map_packages.h declares the walk through what is on the
   hard disk. */

#ifndef ONLINE_CONTENT_H
#define ONLINE_CONTENT_H

/* Cleared when a check starts and set when the service reports new content. */
extern bool g_online_offering_has_unseen_downloads;

/* Returns the task checking for new content, or NONE if the check could not start. */
long __fastcall online_offering_check_new_content(void);

#endif
