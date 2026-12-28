/* port: the online service calls recorded by online_offline.cpp's PORT_CALLED
   and online_accounts.cpp's PORT_NATIVE_CALLED, by address and name, for the tests
   that read the record (online_offline_test.cpp, online_service_test.cpp).
   The tests also use all_zero to check cleared output buffers.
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
#define PORT_SERVICE_CALL(function) { (const void *)&function, #function }
static const port_online_service_call port_online_service_calls[] =
{
	PORT_SERVICE_CALL(XOnlineLogon),
	PORT_SERVICE_CALL(XOnlineLogonTaskGetResults),
	PORT_SERVICE_CALL(XOnlineGetLogonUsers),
	PORT_SERVICE_CALL(XOnlineGetUsers),
	PORT_SERVICE_CALL(XOnlineChangeLogonUsers),
	PORT_SERVICE_CALL(XOnlineChangeLogonUsersTaskGetResults),
	PORT_SERVICE_CALL(XOnlineSaveLogonState),
	PORT_SERVICE_CALL(XOnlineGetServiceInfo),
	PORT_SERVICE_CALL(XOnlineGetNatType),
	PORT_SERVICE_CALL(XOnlineTitleIdIsSameTitle),
	PORT_SERVICE_CALL(XOnlineTitleIdIsSamePublisher),
	PORT_SERVICE_CALL(XOnlineTitleUpdate),
	PORT_SERVICE_CALL(XOnlineTaskContinue),
	PORT_SERVICE_CALL(XOnlineTaskClose),
	PORT_SERVICE_CALL(XOnlineFriendsStartup),
	PORT_SERVICE_CALL(XOnlineFriendsEnumerate),
	PORT_SERVICE_CALL(XOnlineFriendsEnumerateFinish),
	PORT_SERVICE_CALL(XOnlineFriendsGetLatest),
	PORT_SERVICE_CALL(XOnlineFriendsRemove),
	PORT_SERVICE_CALL(XOnlineFriendsAnswerRequest),
	PORT_SERVICE_CALL(XOnlineFriendsRevokeGameInvite),
	PORT_SERVICE_CALL(XOnlineFriendsAnswerGameInvite),
	PORT_SERVICE_CALL(XOnlineFriendsJoinGame),
	PORT_SERVICE_CALL(XOnlineFriendsGetTitleName),
	PORT_SERVICE_CALL(XOnlineFriendsRequestEx),
	PORT_SERVICE_CALL(XOnlineFriendsRequestByNameEx),
	PORT_SERVICE_CALL(XOnlineFriendsGetAcceptedGameInvite),
	PORT_SERVICE_CALL(XOnlineGameInviteAnswer),
	PORT_SERVICE_CALL(XOnlineGameInviteSend),
	PORT_SERVICE_CALL(XOnlineMutelistStartup),
	PORT_SERVICE_CALL(XOnlineMutelistGet),
	PORT_SERVICE_CALL(XOnlineMutelistAdd),
	PORT_SERVICE_CALL(XOnlineMutelistRemove),
	PORT_SERVICE_CALL(XOnlinePresenceInit),
	PORT_SERVICE_CALL(XOnlinePresenceAdd),
	PORT_SERVICE_CALL(XOnlinePresenceSubmit),
	PORT_SERVICE_CALL(XOnlinePresenceGetLatest),
	PORT_SERVICE_CALL(XOnlinePresenceClear),
	PORT_SERVICE_CALL(XOnlineNotificationSetState),
	PORT_SERVICE_CALL(XOnlineGetNotificationEx),
	PORT_SERVICE_CALL(XOnlineMessageEnumerate),
	PORT_SERVICE_CALL(XOnlineMessageDelete),
	PORT_SERVICE_CALL(XOnlineMessageDetails),
	PORT_SERVICE_CALL(XOnlineMessageDetailsGetResultsProperty),
	PORT_SERVICE_CALL(XOnlineMessageDownloadAttachmentToMemory),
	PORT_SERVICE_CALL(XOnlineMessageDownloadAttachmentToMemoryGetResults),
	PORT_SERVICE_CALL(XOnlineMessageCreate),
	PORT_SERVICE_CALL(XOnlineMessageSetProperty),
	PORT_SERVICE_CALL(XOnlineMessageSend),
	PORT_SERVICE_CALL(XOnlineMessageDestroy),
	PORT_SERVICE_CALL(XOnlineTeamCreate),
	PORT_SERVICE_CALL(XOnlineTeamDelete),
	PORT_SERVICE_CALL(XOnlineTeamEnumerateByUserXUID),
	PORT_SERVICE_CALL(XOnlineTeamEnumerateGetResults),
	PORT_SERVICE_CALL(XOnlineTeamGetDetails),
	PORT_SERVICE_CALL(XOnlineTeamMembersEnumerate),
	PORT_SERVICE_CALL(XOnlineTeamMembersEnumerateGetResults),
	PORT_SERVICE_CALL(XOnlineTeamMemberGetDetails),
	PORT_SERVICE_CALL(XOnlineTeamMemberSetProperties),
	PORT_SERVICE_CALL(XOnlineTeamMemberRemove),
	PORT_SERVICE_CALL(XOnlineTeamMemberRecruit),
	PORT_SERVICE_CALL(XOnlineTeamMemberRecruitByName),
	PORT_SERVICE_CALL(XOnlineTeamMemberAnswerRecruit),
	PORT_SERVICE_CALL(XOnlineMatchSearchResultsLen),
	PORT_SERVICE_CALL(XOnlineMatchSearch),
	PORT_SERVICE_CALL(XOnlineMatchSearchGetResults),
	PORT_SERVICE_CALL(XOnlineMatchSearchParse),
	PORT_SERVICE_CALL(XOnlineMatchSessionCreate),
	PORT_SERVICE_CALL(XOnlineMatchSessionUpdate),
	PORT_SERVICE_CALL(XOnlineMatchSessionGetInfo),
	PORT_SERVICE_CALL(XOnlineMatchSessionDelete),
	PORT_SERVICE_CALL(XOnlineMatchSessionFindFromID),
	PORT_SERVICE_CALL(XOnlineStatRead),
	PORT_SERVICE_CALL(XOnlineStatReadGetResult),
	PORT_SERVICE_CALL(XOnlineStatWrite),
	PORT_SERVICE_CALL(XOnlineStatWriteGetResult),
	PORT_SERVICE_CALL(XOnlineArbitrationCreateRoundID),
	PORT_SERVICE_CALL(XOnlineArbitrationRegister),
	PORT_SERVICE_CALL(XOnlineArbitrationExtendRound),
	PORT_SERVICE_CALL(XOnlineArbitrationReport),
	PORT_SERVICE_CALL(XOnlineStorageCreateServerPath),
	PORT_SERVICE_CALL(XOnlineStorageDownload),
	PORT_SERVICE_CALL(XOnlineStorageDownloadToMemory),
	PORT_SERVICE_CALL(XOnlineStorageDownloadToMemoryGetResults),
	PORT_SERVICE_CALL(XOnlineStorageUploadByServerPath),
	PORT_SERVICE_CALL(XOnlineStorageUploadFromMemory),
	PORT_SERVICE_CALL(XOnlineStorageGetProgress),
	PORT_SERVICE_CALL(XOnlineFeedbackSend),
	PORT_SERVICE_CALL(XOnlineOfferingIsNewContentAvailable),
	PORT_SERVICE_CALL(XOnlineQuerySearch),
	PORT_SERVICE_CALL(XOnlineQuerySearchGetResults),
};
#undef PORT_SERVICE_CALL

const int port_online_service_call_count = sizeof(port_online_service_calls) / sizeof(port_online_service_calls[0]);

/* a recorded function's name, or NULL for one not in the table */
static inline const char *port_online_service_call_name(const void *function)
{
	for (int i = 0; i < port_online_service_call_count; i++)
		if (port_online_service_calls[i].function == function)
			return port_online_service_calls[i].name;
	return 0;
}

/* Returns true if every byte in the output buffer is zero. */
static bool all_zero(const void *data, unsigned size)
{
	const BYTE *bytes = (const BYTE *)data;
	for (unsigned i = 0; i < size; i++)
		if (bytes[i])
			return false;
	return true;
}

#endif
