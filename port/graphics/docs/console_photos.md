# What an owner of a console could settle

If you have a console, these photographs would help check the port's
[choices where the game's code leaves the answer open](picture_rules.md#choices-the-games-code-does-not-settle),
and three sights that look like faults but come from the game's own code.
Nobody here has compared the game's picture on a console with the port's.

Put the camera straight in front of the television and photograph each view twice.
Use two players on a split screen where the table asks for two. For those tests keep both views in the picture.

The colour sign tells the device to read a texture's bytes as signed numbers.
The game sets it for the water's ripples. The marks on floors and walls test how far
the device moves a mark towards the eye to keep the surface from hiding it.

| Where, and what to do | What the port draws | What would show that it is wrong |
| --- | --- | --- |
| Colour sign: in the shallow creek of a small canyon, looking along it and down at the water | reflections torn into closed rings and tongues that wander to both sides alike, from the first picture on that is not black | all of the reflection pushed to one side |
| Colour sign: at that creek's bank, a boulder standing in the water before you | the boulder's mirrored edge wavers about one place | it wavers beside that place |
| Marks: a grenade on a flat floor, seen from above it, from the room's far end, and lying low with the eye near the floor | a whole soft mark, no stripe, that ends where the floor does | stripes or missing parts, first from far off or near the floor |
| Marks: a burst at a wall right behind its corner, seen from round the corner | the mark ends at the wall's edge and nothing of it shines through | marks that shine through the corner |
| Detail: two players, in the campaign level after the one with the lift. From the dark passage with the first two small hover vehicles, look out at the far wall of the canyon, then go closer | from afar a strip of that wall is flat and lighter than the rock beside it, with straight edges; closer it is rock again. With two views and more the game draws a wall in its cheap form until it is large in the window (`render_set_split_screen_detail`) | rock all over from both places |
| Figure: one player, at the end of the level after the one in the Detail row. Look at the figure of light on its stand with only the sky behind its upper half | its dark parts look black against the sky. Where the floor is behind them, you can see through them. The game writes the figure's depth before it draws the sky (`render_view_passes`), and that level has no colour of its own for what lies behind | the sky visible through the figure |
| Light: two players, on the campaign's last level, both looking at the great walking machine from clearly different distances | in the second window its body is one flat grey shape, with only its lamps drawn on it. The game reuses the first window's lighting even when the second shows the machine at another level of detail (`light_transfer_light_object`) | the body shaded in both windows |
