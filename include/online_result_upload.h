/* The upload of game results gives up after too many failures. */

#ifndef ONLINE_RESULT_UPLOAD_H
#define ONLINE_RESULT_UPLOAD_H

/* Counts one failed attempt to upload game results and gives up at the limit, three times the server count across
   all attempts. Giving up cancels the query and pending upload and invalidates the list. Without a valid list the
   first failure is enough. */
void __fastcall online_result_upload_record_failure(void);

#endif
