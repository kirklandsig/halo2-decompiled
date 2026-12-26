# A campaign, held against the game's own rules

`campaign.py` starts `port/play/run.py`, whose level driver plays, and looks
on between the run and the driver. It reads the game's record of its last
save beside the game's time and writes a line to `progress.tsv` for each
step that touches the progress, with the word `FAULT` where the game did not
do what its code says:

    python3 port/longrun/campaign.py --leave 4600 --out OUT --script campaign --drive \
        --difficulty easy --seconds 5000 --xbe FILE --data FOLDER --keep-saves NAME

| line | the game's rule |
| --- | --- |
| `SAVED` | a checkpoint keeps the game time it is made at (`game_state_write_next_copy`) |
| `SET BACK` | a death, and going back to the last save, come back to exactly that time on the same map (`main_perform_revert`, `game_state_restore_last_save`); so does the end of a level's opening scene, to the save made at its first tick |
| `BEGUN AGAIN` | with no save yet in the level, it begins again |
| `LEFT` | save and quit goes back to the last save first and keeps that (`game_state_save_to_profile`) |
| `WENT ON` | going on comes back to the time the profile has, on the same map, and makes a save of its own there (`game_state_load_from_profile`) |
| `NEW LEVEL` | a new level has no save of the level before |

`DIED` stands before a `SET BACK` that a death made: the player's unit is
gone then. `--leave SECONDS` saves, leaves and closes the game
from the menu. `OUT/kept.tsv` then says what the profile must hold; a second
run on the same saves (`--saves-from NAME`) with `--kept` of that file holds it
against what the game goes on with.
