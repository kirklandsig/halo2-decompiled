/* Submits the selected model sections to the visible geometry list, one region at a time. */

#ifndef OBJECT_RENDER_REQUEST_SUBMIT_H
#define OBJECT_RENDER_REQUEST_SUBMIT_H

struct s_object_render_request;

/* Submits the selected model sections to the visible geometry list. With first_object_only, submits only
   models whose shader inputs name the same object as the first model's. A depth group keeps transparent
   surfaces together in the draw order. Objective weapons (a flag, bomb or ball) stay out of a camouflage
   group and keep their own material. They use a copy of the request without the depth group or material
   override. The copy turns off the camouflage pass and sets its strength to zero. It keeps the batch flags. */
void __fastcall object_render_request_submit(s_object_render_request const *record, bool first_object_only);

#endif
