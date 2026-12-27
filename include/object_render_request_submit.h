/* Submits the selected model sections to the visible geometry list, one region at a time. */

#ifndef OBJECT_RENDER_REQUEST_SUBMIT_H
#define OBJECT_RENDER_REQUEST_SUBMIT_H

struct s_object_render_request;

/* Submits the selected model sections to the visible geometry list. With first_object_only, submits only
   models whose shader inputs name the same object as the first model's. A depth group keeps transparent
   surfaces together in the draw order. Objective weapons in a camouflage group use a copy of the request
   without camouflage, depth group or material override. */
void __fastcall object_render_request_submit(s_object_render_request const *record, bool first_object_only);

#endif
