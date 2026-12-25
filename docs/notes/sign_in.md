# Finishing sign-in

`online_logon_finish` first checks the connection and asks for the user list. Type 0 checks a
new sign-in. Type 1 checks a change of users. A status of 1 sets the waiting message flag.
Status 2 marks the task as failed and ends the check before the services.

The game checks up to 13 entries in `g_online_logon_service_table`. A missing optional service
clears its connection flag. A missing required service stops the scan.

Both paths refresh mute lists, clear presence, start voice and request user settings. Only type
0 requests the network configuration, matchmaking playlists and message of the day. It also
starts the friends list and checks for new content.

| Task result | Meaning |
| --- | --- |
| 1 | Success, the only true return |
| 2 | Account needs attention |
| 5 | Connection down |
| 10 | No user list or a required service is unavailable |

[online_logon_finish.cpp](../../src/online_logon_finish.cpp) · [online_logon.cpp](../../src/online_logon.cpp)
