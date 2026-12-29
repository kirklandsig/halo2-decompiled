# Finishing sign-in

`online_logon_finish` asks for the user list only if the connection is up. With a user list,
task type 0 checks the accounts in a new sign-in. Task type 1 checks the results of adding
or removing users.

The user status is separate from the task result below. Status 0 lets the checks continue.
Status 1 also sets the waiting message flag. Status 2 takes precedence if any account needs
attention. It marks the task as failed, sets the task result to 2 and skips the service checks.

The game checks up to 13 entries in `g_online_logon_service_table`. Only the last service,
`0x4d530064` for uploading game results, is optional. Each lookup sets the service's
`is_available` on success and clears it on failure. A missing required service stops
the scan and leaves the remaining flags untouched.

Once all required services pass, both paths refresh mute lists for signed-in users who
are not guests. They then report an empty state for these users. The service takes that as hidden, so friends
see them as offline until the game reports what they really do.
Next the game calls `voice_start_engine` and finds the first signed-in controller
whose user is not a guest. It keeps that controller for the three file requests below.

[User settings](../../src/network/online/bungienet_user_settings.cpp) use a separate
search. `bungienet_user_settings_request_all` checks each signed-in user whose access
level is unknown. All controllers share one request, so this call starts at most one
download. Guests get the default access level even while a download is running.

Only type 0 uses the controller lookup for three file requests, in order. It asks for the
network configuration, matchmaking playlists and message of the day. It then tries to
start the friends service and a check for new content.

| Task result | Meaning |
| --- | --- |
| 1 | Success, the only true return |
| 2 | Account needs attention |
| 5 | Connection down |
| 10 | No user list or a required service is unavailable |

For results 2, 5 and 10 both callers mark the task as finished and failed. The update for
a new sign-in still returns true on that call. The update for a change of users returns false,
but its caller ignores that.

[online_tasks.cpp](../../src/network/online/online_tasks.cpp) · [online_logon_finish.cpp](../../src/network/online/online_logon_finish.cpp) · [online_logon.cpp](../../src/network/online/online_logon.cpp)
