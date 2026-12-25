/* Tracking failures when uploading game results. */

#ifndef ONLINE_RESULT_UPLOAD_H
#define ONLINE_RESULT_UPLOAD_H

/* The failure limit is three times the server count across all attempts. Reaching it cancels the query and
   pending upload and invalidates the list. Without a valid list the first failure is enough. */
void __fastcall online_result_upload_record_failure(void);

#endif
