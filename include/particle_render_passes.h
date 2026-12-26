/* The model and sprite passes draw one location at a time. System and location are the addresses
   of an s_particle_system_datum and an s_particle_location_datum. */

#ifndef PARTICLE_RENDER_PASSES_H
#define PARTICLE_RENDER_PASSES_H

/* the start of a particle or particle model tag (include/particle_tag_views.h) */
struct s_interface_definition;

/* Select the mesh variant for this shader stage and pass. Skip drawing if the geometry
   cache cannot supply the model. */
void __stdcall particle_render_model_pass(
	s_interface_definition *definition, long system, long location,
	long stage, long pass);

/* Bind the particle tag's shader. A missing bitmap gives a square sprite. An empty bitmap
   tag, a missing shader or a failed pass binding cancels the draw. */
void __stdcall particle_render_sprite_pass(
	s_interface_definition *definition, long system, long location,
	long tag_index, long stage, long pass);

#endif
