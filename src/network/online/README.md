# The online service

This folder contains the console game's Xbox Live code for accounts, friends, clans, messages, matchmaking and ratings.
The [native port](../../../port/README.md#what-works-today) treats the service as unavailable.
A task is one request to the service. It runs in the background while play goes on.
A hopper is a playlist: it says who can play together, on which maps and by which rules.
A listing advertises a [session](../README.md) to other machines. The session can be a party or a match.
A round is one game registered with the service.

## How it works

1. **Tasks.** [`online_task_new`](online_tasks.cpp) reserves a slot in `g_online_tasks` and returns its index, or `NONE` if it fails.
   [`online_tasks_update`](online_tasks.cpp) advances tasks while sign-in is in progress or the service is connected. The caller passes the index to
   [`online_task_poll`](online_tasks.cpp) to check the task's state.
2. **Sign-in.** [`s_player_slot_profile::sign_in_live`](player_slot_sign_in.cpp) calls [`online_logon_add_user`](online_logon.cpp). All
   four controllers share one logon. When the service has answered, [`online_logon_finish`](online_logon_finish.cpp) checks the accounts
   and the services that the game needs. A new logon then requests three files: the network settings, the hoppers and the message of the
   day. It also starts the friends service and asks for new content.
3. **Files.** [`pending_message_request_receive`](pending_message_requests.cpp) queues a download for an idle request.
   It can skip the download if the request flags say it already has nondefault data.
   [`pending_messages_start_transfers`](pending_message_queue.cpp) runs one upload and one download at a time.
   [`pending_message_request_finish`](pending_message_requests.cpp) reports the result to the code that requested the file.
   After a failure or rejection, the request can use defaults such as the built-in hoppers, or retry if there are no defaults.
   The flag `_pending_request_no_retry_flag` skips both steps. A separate flag controls an earlier retry for an incomplete transfer.
4. **Friends.** [`friends_lists_create`](friends_and_clan_lists.cpp) starts the tasks that fill the lists of friends and clan members.
   [`friends_lists_update`](friends_and_clan_lists.cpp) takes the results and keeps up with who is online.
   [`online_messages_enumerate`](online_messages.cpp) lists inbox summaries. [`online_message_details`](online_messages.cpp)
   starts reading one message.
5. **Matchmaking.** [`c_session_state_matchmaking::update`](session_state_matchmaking.cpp) runs the step that the party's mode selects.
   The party host waits for the levels and ratings of players who are not guests. Then
   [`matchmaking_update_role_choice`](../session_states.cpp) starts with a search and alternates between hosting and searching
   when the party can host.
   - To search, [`session_search_update`](online_session_search.cpp) asks the service for matches, measures the connection to their hosts
     and scores them. [`matchmaking_update_search`](matchmaking_search.cpp) asks the host of the chosen match for places, and
     [`matchmaking_update_party_transfer`](matchmaking_join.cpp) brings the rest of the party there.
   - To host, [`matchmaking_update_gathering`](matchmaking_gather.cpp) waits for players, for their maps and for every machine to register
     for the round. If the playlist calls for teams, [`balance_teams`](team_balancing.cpp) then assigns the players.
6. **Results.** [`online_round_update`](online_session_and_ratings.cpp) follows the round from registration to report.
   At the end of a multiplayer game, [`game_results_finish`](../../game_rules/game_results_record_and_updates.cpp) checks whether
   the game belongs to a registered round. If so, each machine starts its own report with [`online_round_report_results`](online_session_and_ratings.cpp).
   Separately, if the results are complete, the host calls [`online_result_upload_game_results`](online_storage.cpp) to queue them.
   With a connection to the service, [`online_result_upload_update`](online_storage.cpp) tries to send the queued results to a server.

## Where to start

- [online_tasks.h](../../../include/network/online/online_tasks.h) names the kinds of task and their states.
- [online_logon_finish.cpp](online_logon_finish.cpp) shows what sign-in sets going, with the note on
  [finishing sign-in](../../../docs/notes/sign_in.md).
- [matchmaking_hopper_defaults.cpp](matchmaking_hopper_defaults.cpp) shows what a hopper is made of.
- [online_session_search.cpp](online_session_search.cpp) shows how the game compares matches and widens its search.
- [online_session_and_ratings.cpp](online_session_and_ratings.cpp) shows how a result changes a rating.
- [Multiplayer results](../../../docs/notes/multiplayer_results.md) describes the record that the host packs for upload.
  [Results servers](../../../docs/notes/results_servers.md) explains how the game finds a server and gets its address.
- [online_y_menu_screen.cpp](../../menus_and_screens/online_y_menu_screen.cpp) in [menus_and_screens](../../menus_and_screens/README.md) shows friends and
  messages on screen.

## The files

### Sign-in and online requests

| File | What it holds |
| --- | --- |
| [online_tasks.cpp](online_tasks.cpp) [.h](../../../include/network/online/online_tasks.h) | Allocates task slots, advances requests, tracks sign-in and receives notifications |
| [player_slot_sign_in.cpp](player_slot_sign_in.cpp) [.h](../../../include/network/online/player_slot_sign_in.h) | Signs local players in and out with saved profiles and optional online accounts |
| [online_auto_sign_in.cpp](online_auto_sign_in.cpp) | Finds the last stored account matching the profile's online name exactly |
| [online_logon.cpp](online_logon.cpp) [.h](../../../include/network/online/online_logon.h) | Starts, changes and ends the shared logon, checks passcodes and packs what friends see |
| [online_logon_finish.cpp](online_logon_finish.cpp) [.h](../../../include/network/online/online_logon_finish.h) | Checks accounts and services, restores voice and starts shared downloads and friends service |
| [bungienet_user_settings.cpp](bungienet_user_settings.cpp) [.h](../../../include/network/online/bungienet_user_settings.h) | Downloads user access levels, assigns guest defaults and reports changes to the session |
| [online_mutelist.cpp](online_mutelist.cpp) [.h](../../../include/network/online/online_mutelist.h) | Reads and changes the list of players that each user has muted |

### Friends, clans and recent players

| File | What it holds |
| --- | --- |
| [friends_and_clan_lists.cpp](friends_and_clan_lists.cpp) [.h](../../../include/network/online/friends_and_clan_lists.h) | Fills the lists of friends and clan members, and has the screen that waits for a request |
| [online_friends.cpp](online_friends.cpp) [.h](../../../include/network/online/online_friends.h) | Tracks friends and their games and answers requests and game invitations |
| [online_presence.cpp](online_presence.cpp) [.h](../../../include/network/online/online_presence.h) | Tracks friends' and clan members' activity and caches their clan names |
| [online_presence_clear.cpp](online_presence_clear.cpp) [.h](../../../include/network/online/online_presence_clear.h) | Resets what friends see of a user who signs in: in a menu, without a session |
| [online_teams.cpp](online_teams.cpp) [.h](../../../include/network/online/online_teams.h) | Creates and disbands clans, answers invitations, lists members and changes their ranks |
| [online_teams_enumerate.cpp](online_teams_enumerate.cpp) [.h](../../../include/network/online/online_teams_enumerate.h) | Requests the list of clans a player belongs to |
| [recent_players_cache.cpp](recent_players_cache.cpp) [.h](../../../include/network/online/recent_players_cache.h) | Stores recent players on disk and exchanges names, appearances and levels online |
| [player_configuration_appearance.cpp](player_configuration_appearance.cpp) [.h](../../../include/network/online/player_configuration_appearance.h) | Copies a cached player's colors, model and emblem into the display record |
| [player_configuration_cache_written.cpp](player_configuration_cache_written.cpp) [.h](../../../include/network/online/player_configuration_cache_written.h) | Clears change flags after a successful write by checking the returned property types |
| [online_feedback.cpp](online_feedback.cpp) [.h](../../../include/network/online/online_feedback.h) | Sends the service praise for another player or a complaint about one |

### Messages, invitations and voice mail

| File | What it holds |
| --- | --- |
| [online_messages.cpp](online_messages.cpp) [.h](../../../include/network/online/online_messages.h) | Retrieves text and voice messages and sends drafts, friend requests and invitations |
| [online_message_entry.cpp](online_message_entry.cpp) [.h](../../../include/network/online/online_message_entry.h) | Converts incoming summaries into inbox entries and prepares outgoing drafts |

### Finding and starting a match

| File | What it holds |
| --- | --- |
| [session_state_matchmaking.cpp](session_state_matchmaking.cpp) | Checks party eligibility, selects the current matchmaking step and reports its status |
| [matchmaking_player_levels.cpp](matchmaking_player_levels.cpp) [.h](../../../include/network/online/matchmaking_player_levels.h) | Checks playlist maps and calculates the party's lowest, highest and average player levels |
| [matchmaking_search.cpp](matchmaking_search.cpp) [.h](../../../include/network/online/matchmaking_search.h) | Starts the party's search, publishes progress and requests places in the chosen match |
| [online_session_search.cpp](online_session_search.cpp) [.h](../../../include/network/online/online_session_search.h) | Tests host connections, scores available games and widens the skill range when needed |
| [matchmaking_join.cpp](matchmaking_join.cpp) [.h](../../../include/network/online/matchmaking_join.h) | Moves party members into a match and resumes searching if the transfer fails |
| [matchmaking_gather.cpp](matchmaking_gather.cpp) [.h](../../../include/network/online/matchmaking_gather.h) | Controls admissions, checks start conditions and assigns teams after all consoles register |
| [team_balancing.cpp](team_balancing.cpp) [.h](../../../include/network/online/team_balancing.h) | Builds teams and swaps groups to reduce differences in player count and skill |

### Playlists and maps

| File | What it holds |
| --- | --- |
| [matchmaking_hopper_list.cpp](matchmaking_hopper_list.cpp) [.h](../../../include/network/online/matchmaking_hopper_list.h) | Caches downloaded or built-in playlists and chooses available maps and variants by weight |
| [matchmaking_hopper.cpp](matchmaking_hopper.cpp) [.h](../../../include/network/online/matchmaking_hopper.h) | Checks a playlist's level and player limits and calculates start delays by player count |
| [matchmaking_hopper_get.cpp](matchmaking_hopper_get.cpp) | Returns the playlist in a selected slot only if its rules are valid |
| [matchmaking_hopper_defaults.cpp](matchmaking_hopper_defaults.cpp) [.h](../../../include/network/online/matchmaking_hopper_defaults.h) | Builds seven default playlists with localized descriptions, team rules and start delays |

### Session listings and search requests

| File | What it holds |
| --- | --- |
| [session_listings.cpp](session_listings.cpp) [.h](../../../include/network/online/session_listings.h) | Initializes party and match listings and closes their creation and update tasks |
| [online_matchmaking.cpp](online_matchmaking.cpp) [.h](../../../include/network/online/online_matchmaking.h) | Submits Xbox Live searches, reads results and creates or updates session listings |
| [online_match_attributes.cpp](online_match_attributes.cpp) [.h](../../../include/network/online/online_match_attributes.h) | Encodes search limits and advertised party sizes and decodes seven listing properties |
| [session_listing_description.cpp](session_listing_description.cpp) | Packs a party's description into the host's reply when another machine measures the connection |

### Downloads and online storage

| File | What it holds |
| --- | --- |
| [pending_message_requests.cpp](pending_message_requests.cpp) [.h](../../../include/network/online/pending_message_requests.h) | Validates file headers and checksums, calls owners and handles defaults and retries |
| [pending_message_queue.cpp](pending_message_queue.cpp) [.h](../../../include/network/online/pending_message_queue.h) | Maintains separate upload and download queues with one active transfer each |
| [online_storage.cpp](online_storage.cpp) [.h](../../../include/network/online/online_storage.h) | Transfers online files and uploads compressed campaign and multiplayer results |
| [online_daily_message.cpp](online_daily_message.cpp) [.h](../../../include/network/online/online_daily_message.h) | Saves and reads the daily message and lobby lines in the game language |
| [online_content.cpp](online_content.cpp) [.h](../../../include/network/online/online_content.h) | Asks the service for new downloads and lists those on the hard disk |

### Ratings, rounds and results

| File | What it holds |
| --- | --- |
| [online_session_and_ratings.cpp](online_session_and_ratings.cpp) [.h](../../../include/network/online/online_session_and_ratings.h) | Updates listings, follows a round from registration to report and calculates ratings |
| [online_stats_and_rounds.cpp](online_stats_and_rounds.cpp) [.h](../../../include/network/online/online_stats_and_rounds.h) | Starts Xbox Live tasks for statistics, round registration, extensions and reports |
| [packed_game_results.cpp](packed_game_results.cpp) [.h](../../../include/network/online/packed_game_results.h) | Packs match statistics, player profiles and campaign completion details for upload |
| [online_result_cache.cpp](online_result_cache.cpp) [.h](../../../include/network/online/online_result_cache.h) | Finds results servers, shuffles their order and registers one at a time |
| [online_result_upload.cpp](online_result_upload.cpp) [.h](../../../include/network/online/online_result_upload.h) | Cancels after three failures per listed server or one without a valid list |
| [http_connection.cpp](http_connection.cpp) [.h](../../../include/network/online/http_connection.h) | Sends results over HTTP and checks the response body for `DONE` |
| [http_upload_read.cpp](http_upload_read.cpp) [.h](../../../include/network/online/http_upload_read.h) | Reads upload headers, file or memory data and closing boundaries in resumable chunks |

### Records and declarations

| File | What it holds |
| --- | --- |
| [online_stored_users.h](../../../include/network/online/online_stored_users.h) | Calls to find accounts on the console and memory units and check passcode requirements |
| [local_clan_info.h](../../../include/network/online/local_clan_info.h) | The signed-in player's clan identifier, name and member count |
| [online_clan_name_cache.h](../../../include/network/online/online_clan_name_cache.h) | Cached clan names and pending player lookups |
| [recent_player_records.h](../../../include/network/online/recent_player_records.h) | Recent players' identities, appearances, ranked levels and online statistics |
| [online_message_entries.h](../../../include/network/online/online_message_entries.h) | Incoming message summaries, inbox entries and outgoing drafts |
| [online_attributes.h](../../../include/network/online/online_attributes.h) | Matchmaking search and listing records for playlists, skill levels and party sizes |
| [matchmaking_progress.h](../../../include/network/online/matchmaking_progress.h) | Matchmaking progress while searching, gathering players and waiting to start |
| [pending_messages.h](../../../include/network/online/pending_messages.h) | Online file headers, owners, transfer requests and queued message records |
| [online_round_state.h](../../../include/network/online/online_round_state.h) | Round registration, renewal, result reporting and status shared between consoles |
| [upload_storage.h](../../../include/network/online/upload_storage.h) | Compressed game results buffer, upload retry count and deadline |
| [http_upload_state.h](../../../include/network/online/http_upload_state.h) | HTTP request headers, data source and progress through the upload |
