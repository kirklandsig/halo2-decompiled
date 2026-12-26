# Finishing sign-in

`online_logon_finish` first checks the connection and asks for the user list. Task type 0
checks a new sign-in. Task type 1 checks a change of users.

The user status is separate from the task result below. User status 1 sets the waiting
message flag and the checks continue. User status 2 marks the task as failed and skips
the service checks.

The game checks up to 13 entries in `g_online_logon_service_table`. Only the last service,
`0x4d530064`, is optional. A missing service clears its connection flag. A missing required
service stops the scan.

Both paths refresh mute lists, clear presence, start voice and request user settings. Only type
0 requests the network configuration, matchmaking playlists and message of the day. It also
starts the friends list and checks for new content.

| Task result | Meaning |
| --- | --- |
| 1 | Success, the only true return |
| 2 | Account needs attention |
| 5 | Connection down |
| 10 | No user list or a required service is unavailable |

For results 5 and 10 the caller marks the task as failed.

[online_tasks.cpp](../../src/online_tasks.cpp) · [online_logon_finish.cpp](../../src/online_logon_finish.cpp) · [online_logon.cpp](../../src/online_logon.cpp)
