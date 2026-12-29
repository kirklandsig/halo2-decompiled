# Shattering a surface

`breakable_surface_play_effects` returns if effects are disabled or the hit material has no
breakable surface tag. Otherwise it starts at the hit face of the structure or a geometry
instance. An instance is a copy of a piece of geometry placed in the world.
The edges around a face form a ring. Following a shared edge reaches a neighbor, but the search
only adds a face once. Its `breakable_index` must match the bit number the caller supplies
to identify the breakable surface. Its `material_index` must match that of the hit face.

Each face has its own grid. The first grid starts at the damage origin projected onto the
hit face. Each neighboring face uses its first vertex as the grid origin.

`particle_spacing` sets the grid spacing in world units. A magnitude below 0.0001 selects
0.25. Each sample moves randomly by up to 0.75 cells along each grid axis. The game tries
to emit a particle only if the resulting point lies inside the face or on its boundary.

The game combines the bounds of all affected faces in world space and plays the optional
sound at the center of that box.

[breakable_surface_effects.cpp](../../src/effects/breakable_surface_effects.cpp)
