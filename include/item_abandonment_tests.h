/* Two tests before a match takes back an item that lies about: whether a player runs toward it, and whether it
   fell out of the level. */

#ifndef ITEM_ABANDONMENT_TESTS_H
#define ITEM_ABANDONMENT_TESTS_H

/* Ignoring height, tests for a player within 10 units moving faster than 1.5 units per second
   and less than 15 degrees off a direct approach. */
bool __fastcall object_has_approaching_player(long object_index);

/* Tests the item's carried position against the first kill plane. A zero height disables the test. The
   item index check rejects zero and lets NONE through. */
bool __fastcall item_is_below_kill_plane(long item_index);

#endif
