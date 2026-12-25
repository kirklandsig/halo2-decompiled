# Shattering a surface

`breakable_surface_play_effects` starts at the hit face of the structure or a geometry instance.
The edges around a face form a ring. Following a shared edge reaches a neighbour, but the search
only spreads to faces with the same breakable number and material.

`particle_density` acts as grid spacing. A magnitude below 0.0001 selects 0.25. Each sample can
move by up to 0.75 cells along each grid axis. The point must lie inside the face to emit
particles. This lets the particles cover the break instead of clustering around the hit point.

The sound uses a different position. The game combines the bounds of the affected faces and
plays the optional sound at the centre of that box.

[breakable_surface_effects.cpp](../../src/breakable_surface_effects.cpp)
