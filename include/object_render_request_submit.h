/* Submits the selected model sections to the visible geometry list, one region at a time. */

#ifndef OBJECT_RENDER_REQUEST_SUBMIT_H
#define OBJECT_RENDER_REQUEST_SUBMIT_H

struct s_object_render_request;

/* With first_object_only, submits every model belonging to the first model's object and skips the rest.
   In a camouflage group, objective weapons use a copy without camouflage, depth group or material override. */
void __fastcall object_render_request_submit(s_object_render_request const *record, bool first_object_only);

#endif
