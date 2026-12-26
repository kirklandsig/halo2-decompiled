/* Geometry and texture requests for the arms, weapons and body in the first person view. */

#ifndef FIRST_PERSON_MODEL_REQUEST_H
#define FIRST_PERSON_MODEL_REQUEST_H

/* Requests every geometry section of the models collected by first_person_render_models_update.
   An urgent geometry read can block on the last frame of a cache wait.
   Requests every image of each material texture at full size with raised priority. */
void __fastcall first_person_models_request_resources(void);

#endif
