# What an owner of a console could settle

**Never compared with a console.** What the game's code does not settle is a
[choice](picture_rules.md#choices-the-games-code-does-not-settle). The stipple's leftmost bit, the water's texture mode,
what a fog factor of no number draws and the levels of detail are the ones a player could see. Where this text names
public tests on the console's hardware, their published pictures were read; the game's own picture was not beside them.

*What an owner of a console could settle with photographs*: one player on a split
screen, the camera straight before the television, each view twice.

| Where, and what to do | What this device draws | What would show that it is wrong |
| --- | --- | --- |
| Colour sign: in the shallow creek of a small canyon, looking along it and down at the water | reflections torn into closed rings and tongues that wander to both sides alike, from the first picture on that is not black | all of the reflection pushed to one side |
| Colour sign: at that creek's bank, a boulder standing in the water before you | the boulder's mirrored edge wavers about one place | it wavers beside that place |
| Marks: a grenade on a flat floor, seen from above it, from the room's far end, and lying low with the eye near the floor | a whole soft mark, no stripe, that ends where the floor does | stripes or missing parts, first from far off or near the floor |
| Marks: a burst at a wall right behind its corner, seen from round the corner | the mark ends at the wall's edge and nothing of it shines through | marks that shine through the corner |
| Detail: two players, in the campaign level after the one with the lift. From the dark passage with the first two small hover vehicles, look out at the far wall of the canyon, then go closer | from afar a strip of that wall is flat and lighter than the rock beside it, with straight edges; closer it is rock again. With two views and more the game draws a wall in its cheap form until it is large in the window (`render_set_split_screen_detail`) | rock all over from both places |
| Figure: one player, at the end of the level after that one, the figure of light on its stand, from a place where only the sky is behind its upper half | its dark parts are black before the sky; before the floor one looks through them. The game draws the sky after the figure's depth (`render_view_passes`), and that level has no colour of its own for what lies behind | the sky to be seen through the figure |
| Light: two players, on the campaign's last level, both looking at the great walking machine from clearly different distances | in the second window its body is one flat grey shape, with only its lamps drawn on it. The game lights an object once a picture, for the detail that the first window shows (`light_transfer_light_object`) | the body shaded in both windows |
