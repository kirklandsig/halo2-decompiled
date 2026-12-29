/* The model and sprite passes draw one location at a time. Both take the addresses
   of an s_particle_system_datum and an s_particle_location_datum.
   stage is an e_render_mode (render_modes.h). Its number selects a list of shader passes in the material.
   pass is the place in that list, from 0. */

#ifndef PARTICLE_RENDER_PASSES_H
#define PARTICLE_RENDER_PASSES_H

/* the start of a particle or particle model tag (include/effects/particle_tag_views.h) */
struct s_interface_definition;

/* Draw the particles at one location as models. Use the second variant of the shader pass
   and the mesh entry of its vertex shader. Skip drawing if the geometry cache cannot supply the model. */
void __stdcall particle_render_model_pass(
	s_interface_definition *definition, long system_address, long location_address,
	long stage, long pass);

/* Draw the particles at one location as sprites using the shader of the particle tag at tag_index.
   A missing bitmap leaves the aspect ratio at 1. A fixed quad still uses the tag's geometry.
   A bitmap tag with no images, a missing shader or a failed pass binding cancels the draw. */
void __stdcall particle_render_sprite_pass(
	s_interface_definition *definition, long system_address, long location_address,
	long tag_index, long stage, long pass);

#endif
