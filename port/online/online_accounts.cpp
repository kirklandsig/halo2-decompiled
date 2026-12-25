/* port: the machine's accounts and an attempt to sign in with one
   (README.md, "The native families"). */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- accounts and sign-in -----------------------------------
   The machine's accounts are the port's setting (PORT_ONLINE_ACCOUNTS,
   online_host.h); without it there are none and every answer here is the
   offline one (online_offline.cpp's, which leaves these five out with the
   switch on). There is no service behind them: a sign-in with one of the
   accounts starts a task that ends as an attempt to reach a service that
   does not answer ends, and nobody is ever signed in.
   - XOnlineGetUsers (online_get_users 0x6c800, from the gamertag select
     screen 0x24ae45 and online_find_automatic_signin_user 0x24ab0c, each with
     an array of 16 users): S_OK and the accounts, each a user record with its
     gamertag at +0xc, an id that is not 0 (xuid_valid,
     src/player_slot_sign_in.cpp: the slot profile signs in to the service only
     with one), no guest number and no options (no pass code:
     online_user_requires_passcode 0x6c830) and S_OK at +0x6c. The id is the
     gamertag's own hash, so an account keeps its id from run to run. With no
     accounts: S_OK and 0.
   - XOnlineLogon (online_logon_add_user 0x6c8b0, from the slot profile's
     sign_in_live 0x24b824, with four users, the signing-in one at its
     controller's place): when one of the four is an account of this
     machine's (its id and gamertag), S_OK and a sign-in task, which
     online_logon_add_user keeps as g_online_logon_task_index (type 0) and the
     online task screen (online_task_screen_open 0x1487c3) waits for. Otherwise
     (no accounts, or a user the machine does not have) the offline answer: a
     failure and no task, so sign_in_live runs sign_in_failed 0x24ba33 at once.
   - The task, each frame (online_tasks_update 0x6b4a0 ->
     online_task_update_by_type -> online_logon_task_update 0x6c2a0):
     XOnlineTaskContinue (online_task_continue 0x6c670; its result is not read
     for a sign-in task), then XOnlineLogonTaskGetResults
     (online_task_get_logon_status 0x6cd50). For PORT_LOGON_ATTEMPT_MS after
     XOnlineLogon the task runs: both give XONLINETASK_S_RUNNING (0, which
     online_task_get_logon_status maps to status 0: still going, and the screen
     keeps waiting). The first XOnlineTaskContinue after that ends it with
     XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE, which both then give: status 4.
     online_logon_task_update marks the task finished and failed with that
     status (online_task_logon_failed), the screen's wait ends
     (online_logon_update_qos_probe 0x2bb04e: not status 1, so no service
     lookup), and its callback player_slot_on_logon_update 0x24b869 runs
     sign_in_failed: the profile stays off the service. A status of 1
     (connected) is never given, so the service lookup, XOnlineGetLogonUsers'
     users and everything behind online_logon_connected() stay as they are
     offline.
   - XOnlineTaskClose (online_task_close 0x6b640, as the game frees the task
     slot): frees the sign-in task. Any other handle (none ever starts)
     gets S_OK and XOnlineTaskContinue's offline failure. */

/* the online service record and trace (online_offline.cpp), so these calls
   show in both as the stand-ins' do */
extern "C" void __cdecl port_online_note_call(const void *function, const char *name, const void *frame);
#define PORT_NATIVE_CALLED(function) \
	port_online_note_call((const void *)&function, #function, __builtin_frame_address(0))

/* a sign-in task (XONLINETASK_HANDLE points at one) */
struct port_xonlinetask
{
	bool used;
	bool ended;
	unsigned started;          /* port_net_milliseconds at XOnlineLogon */
	HRESULT result;            /* once ended */
};

/* long enough for the online task screen to show the attempt */
const unsigned PORT_LOGON_ATTEMPT_MS = 1000;
const int port_logon_task_room = 4;
static port_xonlinetask port_logon_tasks[port_logon_task_room];

static port_xonlinetask *port_logon_task(XONLINETASK_HANDLE task)
{
	for (int i = 0; i < port_logon_task_room; i++)
		if (task == &port_logon_tasks[i] && port_logon_tasks[i].used)
			return &port_logon_tasks[i];
	return NULL;
}

/* FNV-1a over the gamertag; never 0 */
static ULONGLONG port_account_id(const char *name)
{
	ULONGLONG hash = 0xcbf29ce484222325ull;
	for (; *name; name++)
		hash = (hash ^ (unsigned char)*name) * 0x100000001b3ull;
	return hash ? hash : 1;
}

/* the index-th account's user record; false when there are not that many */
static bool port_account_user(int index, XONLINE_USER *user)
{
	char name[PORT_ONLINE_GAMERTAG_ROOM];
	memset(name, 0, sizeof(name));
	if (!port_online_account(index, name))
		return false;
	memset(user, 0, sizeof(*user));
	user->xuid.qwUserID = port_account_id(name);
	user->xuid.dwUserFlags = 0;
	memcpy(user->szGamertag, name, sizeof(user->szGamertag));
	user->dwUserOptions = 0;
	user->hr = S_OK;
	return true;
}

/* whether the user is one of this machine's accounts */
static bool port_is_account(const XONLINE_USER *user)
{
	XONLINE_USER account;
	if (!user->xuid.qwUserID)
		return false;
	for (int i = 0; port_account_user(i, &account); i++)
		if (account.xuid.qwUserID == user->xuid.qwUserID &&
			strncmp(account.szGamertag, user->szGamertag, XONLINE_GAMERTAG_SIZE) == 0)
			return true;
	return false;
}

HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count)
{
	PORT_NATIVE_CALLED(XOnlineGetUsers);
	DWORD found = 0;
	XONLINE_USER user;
	while (found < PORT_ONLINE_ACCOUNTS_MAX && port_account_user((int)found, &user))
	{
		if (users)
			memcpy(&users[found], &user, sizeof(user));   /* a constant size: no library call */
		found++;
	}
	if (count)
		*count = found;
	return S_OK;
}

HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count, HANDLE event, PXONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogon);
	(void)services; (void)service_count; (void)event;
	if (task)
		*task = NULL;
	bool known = false;
	for (int i = 0; users && i < XONLINE_MAX_LOGON_USERS; i++)
		known = known || port_is_account(&users[i]);
	if (!known || !task)
		return E_FAIL;
	for (int i = 0; i < port_logon_task_room; i++)
	{
		port_xonlinetask *entry = &port_logon_tasks[i];
		if (!entry->used)
		{
			entry->used = true;
			entry->ended = false;
			entry->started = port_net_milliseconds();
			entry->result = XONLINETASK_S_RUNNING;
			*task = entry;
			return S_OK;
		}
	}
	return E_FAIL;
}

HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskContinue);
	port_xonlinetask *entry = port_logon_task(task);
	if (!entry)
		return E_FAIL;
	if (!entry->ended && port_net_milliseconds() - entry->started >= PORT_LOGON_ATTEMPT_MS)
	{
		entry->ended = true;
		entry->result = XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE;
	}
	return entry->result;
}

HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineLogonTaskGetResults);
	port_xonlinetask *entry = port_logon_task(task);
	return entry ? entry->result : E_FAIL;
}

HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task)
{
	PORT_NATIVE_CALLED(XOnlineTaskClose);
	port_xonlinetask *entry = port_logon_task(task);
	if (entry)
		memset(entry, 0, sizeof(*entry));
	return S_OK;
}

#endif
