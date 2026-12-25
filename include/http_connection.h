/* The game uploads match results over HTTP. */

#ifndef HTTP_CONNECTION_H
#define HTTP_CONNECTION_H

struct s_index_pair;
struct s_index_triple;
struct s_small_index;
struct s_http_upload;
struct s_http_connection;

/* The fixed-size formatters reserve the last byte for a terminator even when the text is too long. */
char *__cdecl csprintf_1024(char *buffer, const char *format, ...);

char *__cdecl csprintf_256(char *buffer, const char *format, ...);

/* A channel needs both a graph and an animation within that graph. */
bool __fastcall animation_channel_has_animation(const s_index_pair *pair);

/* Only the first channel supplies the base animation. The state also needs its own graph. */
bool __fastcall animation_state_has_animation(const s_index_triple *triple);

/* An index outside the component's rigid body array counts as NONE. */
short __fastcall havok_component_main_body_index(const s_small_index *data);

/* The request position resets even if the file fails to rewind. A failed seek returns false. */
bool __fastcall http_upload_rewind(s_http_upload *upload);

/* Content-Length covers the part header, the data and the closing boundary. The request header itself
   counts only toward the total bytes to send. */
void __fastcall http_upload_build_headers(s_http_upload *upload);

/* Closing prepares the upload for a retry. The connection closes even if the rewind fails. */
bool __stdcall http_connection_close(void *block);

/* Each update handles one phase of the upload. A true return with complete still false means the caller
   should poll again. Failure and a DONE reply both close the connection. */
bool __fastcall http_connection_update(s_http_connection *connection, bool *complete);

#endif
