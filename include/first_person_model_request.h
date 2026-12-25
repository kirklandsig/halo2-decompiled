/* Loading what the first person view needs before it is drawn. */

#ifndef FIRST_PERSON_MODEL_REQUEST_H
#define FIRST_PERSON_MODEL_REQUEST_H

/* Asks for the geometry of every section and for all textures of the materials of the first-person models
   that first_person_render_models_update has collected. The geometry is read in the background. */
void __fastcall first_person_models_request_resources(void);

#endif
