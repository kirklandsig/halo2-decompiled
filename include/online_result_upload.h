/* The upload of game results gives up after too many failures. */

#ifndef ONLINE_RESULT_UPLOAD_H
#define ONLINE_RESULT_UPLOAD_H

/* Counts one failed attempt to upload game results. The limit is three times the number of upload servers
   in the list. At the limit, cancels the server list query, drops the pending upload and invalidates the list.
   Without a valid list the first failure is enough. */
void __fastcall online_result_upload_record_failure(void);

#endif
