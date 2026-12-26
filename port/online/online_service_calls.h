/* port: the online service calls recorded by online_offline.cpp's PORT_CALLED
   and online_accounts.cpp's PORT_NATIVE_CALLED, by address and name, for the tests
   that read the record (online_offline_test.cpp, online_service_test.cpp).
   It is included after xonline.h, which declares all of these calls but two. */
#ifndef PORT_ONLINE_SERVICE_CALLS_H
#define PORT_ONLINE_SERVICE_CALLS_H

/* the two that the game declares itself, as online_result_cache.cpp does */
extern "C" long __stdcall XOnlineQuerySearch(DWORD procedure, DWORD query,
	DWORD flags, DWORD maximum_results, DWORD attribute_count,
	const void *attributes, DWORD parameter_count, const void *parameters,
	void *event, void **task);
extern "C" long __stdcall XOnlineQuerySearchGetResults(void *task,
	DWORD *returned_size, DWORD *count, DWORD *buffer_size, void *buffer);

/* the stand-ins' record: up to maximum entries (the functions and their
   counts) in the order of the first calls; returns how many there are in
   all, and with reset nonzero then empties the record */
extern "C" int __cdecl port_online_offline_calls(const void **functions, unsigned long *counts, int maximum, int reset);

struct port_online_service_call
{
	const void *function;
	const char *name;
};

/* every online service stand-in that records its calls, in the order of
   online_offline.cpp */
static const port_online_service_call port_online_service_calls[] =
{
	{ (const void *)&XOnlineLogon, "XOnlineLogon" },
	{ (const void *)&XOnlineLogonTaskGetResults, "XOnlineLogonTaskGetResults" },
	{ (const void *)&XOnlineGetLogonUsers, "XOnlineGetLogonUsers" },
	{ (const void *)&XOnlineGetUsers, "XOnlineGetUsers" },
	{ (const void *)&XOnlineChangeLogonUsers, "XOnlineChangeLogonUsers" },
	{ (const void *)&XOnlineChangeLogonUsersTaskGetResults, "XOnlineChangeLogonUsersTaskGetResults" },
	{ (const void *)&XOnlineSaveLogonState, "XOnlineSaveLogonState" },
	{ (const void *)&XOnlineGetServiceInfo, "XOnlineGetServiceInfo" },
	{ (const void *)&XOnlineGetNatType, "XOnlineGetNatType" },
	{ (const void *)&XOnlineTitleIdIsSameTitle, "XOnlineTitleIdIsSameTitle" },
	{ (const void *)&XOnlineTaskContinue, "XOnlineTaskContinue" },
	{ (const void *)&XOnlineTaskClose, "XOnlineTaskClose" },
	{ (const void *)&XOnlineFriendsStartup, "XOnlineFriendsStartup" },
	{ (const void *)&XOnlineFriendsEnumerate, "XOnlineFriendsEnumerate" },
	{ (const void *)&XOnlineFriendsEnumerateFinish, "XOnlineFriendsEnumerateFinish" },
	{ (const void *)&XOnlineFriendsGetLatest, "XOnlineFriendsGetLatest" },
	{ (const void *)&XOnlineFriendsRemove, "XOnlineFriendsRemove" },
	{ (const void *)&XOnlineFriendsAnswerRequest, "XOnlineFriendsAnswerRequest" },
	{ (const void *)&XOnlineFriendsGameInvite, "XOnlineFriendsGameInvite" },
	{ (const void *)&XOnlineFriendsAnswerGameInvite, "XOnlineFriendsAnswerGameInvite" },
	{ (const void *)&XOnlineFriendsJoinGame, "XOnlineFriendsJoinGame" },
	{ (const void *)&XOnlineFriendsGetTitleName, "XOnlineFriendsGetTitleName" },
	{ (const void *)&XOnlineFriendsRequestEx, "XOnlineFriendsRequestEx" },
	{ (const void *)&XOnlineFriendsRequestByNameEx, "XOnlineFriendsRequestByNameEx" },
	{ (const void *)&XOnlineFriendsGetAcceptedGameInvite, "XOnlineFriendsGetAcceptedGameInvite" },
	{ (const void *)&XOnlineGameInviteAnswer, "XOnlineGameInviteAnswer" },
	{ (const void *)&XOnlineGameInviteSend, "XOnlineGameInviteSend" },
	{ (const void *)&XOnlineMutelistStartup, "XOnlineMutelistStartup" },
	{ (const void *)&XOnlineMutelistGet, "XOnlineMutelistGet" },
	{ (const void *)&XOnlineMutelistAdd, "XOnlineMutelistAdd" },
	{ (const void *)&XOnlineMutelistRemove, "XOnlineMutelistRemove" },
	{ (const void *)&XOnlinePresenceInit, "XOnlinePresenceInit" },
	{ (const void *)&XOnlinePresenceAdd, "XOnlinePresenceAdd" },
	{ (const void *)&XOnlinePresenceSubmit, "XOnlinePresenceSubmit" },
	{ (const void *)&XOnlinePresenceGetLatest, "XOnlinePresenceGetLatest" },
	{ (const void *)&XOnlinePresenceClear, "XOnlinePresenceClear" },
	{ (const void *)&XOnlineNotificationSetState, "XOnlineNotificationSetState" },
	{ (const void *)&XOnlineGetNotificationEx, "XOnlineGetNotificationEx" },
	{ (const void *)&XOnlineMessageEnumerate, "XOnlineMessageEnumerate" },
	{ (const void *)&XOnlineMessageDelete, "XOnlineMessageDelete" },
	{ (const void *)&XOnlineMessageDetails, "XOnlineMessageDetails" },
	{ (const void *)&XOnlineMessageDetailsGetResultsProperty, "XOnlineMessageDetailsGetResultsProperty" },
	{ (const void *)&XOnlineMessageDownloadAttachmentToMemory, "XOnlineMessageDownloadAttachmentToMemory" },
	{ (const void *)&XOnlineMessageDownloadAttachmentToMemoryGetResults, "XOnlineMessageDownloadAttachmentToMemoryGetResults" },
	{ (const void *)&XOnlineMessageCreate, "XOnlineMessageCreate" },
	{ (const void *)&XOnlineMessageSetProperty, "XOnlineMessageSetProperty" },
	{ (const void *)&XOnlineMessageSend, "XOnlineMessageSend" },
	{ (const void *)&XOnlineMessageDestroy, "XOnlineMessageDestroy" },
	{ (const void *)&XOnlineTeamCreate, "XOnlineTeamCreate" },
	{ (const void *)&XOnlineTeamDelete, "XOnlineTeamDelete" },
	{ (const void *)&XOnlineTeamEnumerateByUserXUID, "XOnlineTeamEnumerateByUserXUID" },
	{ (const void *)&XOnlineTeamEnumerateGetResults, "XOnlineTeamEnumerateGetResults" },
	{ (const void *)&XOnlineTeamGetDetails, "XOnlineTeamGetDetails" },
	{ (const void *)&XOnlineTeamMembersEnumerate, "XOnlineTeamMembersEnumerate" },
	{ (const void *)&XOnlineTeamMembersEnumerateGetResults, "XOnlineTeamMembersEnumerateGetResults" },
	{ (const void *)&XOnlineTeamMemberGetDetails, "XOnlineTeamMemberGetDetails" },
	{ (const void *)&XOnlineTeamMemberSetProperties, "XOnlineTeamMemberSetProperties" },
	{ (const void *)&XOnlineTeamMemberRemove, "XOnlineTeamMemberRemove" },
	{ (const void *)&XOnlineTeamMemberRecruit, "XOnlineTeamMemberRecruit" },
	{ (const void *)&XOnlineTeamMemberRecruitByName, "XOnlineTeamMemberRecruitByName" },
	{ (const void *)&XOnlineTeamMemberAnswerRecruit, "XOnlineTeamMemberAnswerRecruit" },
	{ (const void *)&XOnlineMatchSearchResultsLen, "XOnlineMatchSearchResultsLen" },
	{ (const void *)&XOnlineMatchSearch, "XOnlineMatchSearch" },
	{ (const void *)&XOnlineMatchSearchGetResults, "XOnlineMatchSearchGetResults" },
	{ (const void *)&XOnlineMatchSearchParse, "XOnlineMatchSearchParse" },
	{ (const void *)&XOnlineMatchSessionCreate, "XOnlineMatchSessionCreate" },
	{ (const void *)&XOnlineMatchSessionUpdate, "XOnlineMatchSessionUpdate" },
	{ (const void *)&XOnlineMatchSessionGetInfo, "XOnlineMatchSessionGetInfo" },
	{ (const void *)&XOnlineMatchSessionDelete, "XOnlineMatchSessionDelete" },
	{ (const void *)&XOnlineMatchSessionFindFromID, "XOnlineMatchSessionFindFromID" },
	{ (const void *)&XOnlineStatRead, "XOnlineStatRead" },
	{ (const void *)&XOnlineStatReadGetResult, "XOnlineStatReadGetResult" },
	{ (const void *)&XOnlineStatWrite, "XOnlineStatWrite" },
	{ (const void *)&XOnlineStatWriteGetResult, "XOnlineStatWriteGetResult" },
	{ (const void *)&XOnlineArbitrationCreateRoundID, "XOnlineArbitrationCreateRoundID" },
	{ (const void *)&XOnlineArbitrationRegister, "XOnlineArbitrationRegister" },
	{ (const void *)&XOnlineArbitrationExtendRound, "XOnlineArbitrationExtendRound" },
	{ (const void *)&XOnlineArbitrationReport, "XOnlineArbitrationReport" },
	{ (const void *)&XOnlineStorageCreateServerPath, "XOnlineStorageCreateServerPath" },
	{ (const void *)&XOnlineStorageDownload, "XOnlineStorageDownload" },
	{ (const void *)&XOnlineStorageDownloadToMemory, "XOnlineStorageDownloadToMemory" },
	{ (const void *)&XOnlineStorageDownloadToMemoryGetResults, "XOnlineStorageDownloadToMemoryGetResults" },
	{ (const void *)&XOnlineStorageUploadByServerPath, "XOnlineStorageUploadByServerPath" },
	{ (const void *)&XOnlineStorageUploadFromMemory, "XOnlineStorageUploadFromMemory" },
	{ (const void *)&XOnlineStorageGetProgress, "XOnlineStorageGetProgress" },
	{ (const void *)&XOnlineFeedbackSend, "XOnlineFeedbackSend" },
	{ (const void *)&XOnlineOfferingIsNewContentAvailable, "XOnlineOfferingIsNewContentAvailable" },
	{ (const void *)&XOnlineQuerySearch, "XOnlineQuerySearch" },
	{ (const void *)&XOnlineQuerySearchGetResults, "XOnlineQuerySearchGetResults" },
};

const int port_online_service_call_count = sizeof(port_online_service_calls) / sizeof(port_online_service_calls[0]);

/* a recorded function's name, or NULL for one not in the table */
static inline const char *port_online_service_call_name(const void *function)
{
	for (int i = 0; i < port_online_service_call_count; i++)
		if (port_online_service_calls[i].function == function)
			return port_online_service_calls[i].name;
	return 0;
}

#endif
