# A campaign, held against the game's own rules

Use `campaign.py` to check that a campaign returns to the right place after a death, a restart or a save.
It starts `port/play/run.py` and compares the game's clock with its last checkpoint while the driver plays.

Run from the repository's root. `FOLDER` contains `maps`, `FILE` is your `default.xbe`, `OUT` is a
folder for the reports (`build/port/longrun/campaign` without `--out`) and `NAME` names the saves to keep
under `build/play/saves/`. Put `campaign.py`'s own options before the first option for `run.py`.

    python3 port/longrun/campaign.py --leave 4600 --out OUT --script campaign --drive \
        --difficulty easy --seconds 5000 --xbe FILE --data FOLDER --keep-saves NAME

`OUT/progress.tsv` has the lines below and the final `END` count. A `FAULT` in one gives the script status 1.
Each run begins the file anew. The script compares samples, so a few ticks can pass before it sees a
restored game. `BEGAN` marks a fresh start. After a level was left it is a `FAULT` on any other map: the
run goes on with the campaign it left.

| line | the game's rule |
| --- | --- |
| `SAVED` | a checkpoint keeps the game time it is made at (`game_state_write_next_copy`) |
| `SET BACK` | a death, and going back to the last save, come back to exactly that time on the same map (`main_perform_revert`, `game_state_restore_selected_save`); so does the end of a level's opening scene, to the save made at its first tick |
| `BEGUN AGAIN` | with no save yet in the level, it begins again |
| `LEFT` | save and quit restores the last checkpoint and writes it to the profile. With no checkpoint yet it keeps the current place (`game_state_save_to_profile`) |
| `WENT ON` | going on comes back to the time the profile has, on the same map, and makes a save of its own there (`game_state_load_from_profile`) |
| `NEW LEVEL` | a new level has no save of the level before |

`DIED` means the player's unit disappeared. It helps tell a death from a return the game script requested. On
the fifth death in a row within 8 seconds of a save, the game goes back to the checkpoint before it. That is
no fault of the game, though the script calls it `FAULT`.

At `--leave SECONDS` `campaign.py` takes over from the driver, saves and quits, then closes the game from the
menu. `OUT/kept.tsv` records the expected map and tick. To check the saved game, use the same `NAME`, give
the second run another report folder and choose the `resume` script.

    python3 port/longrun/campaign.py --kept OUT/kept.tsv --out OUT2 --script resume --drive \
        --seconds 500 --xbe FILE --data FOLDER --saves-from NAME

Look for `WENT ON` in `OUT2/progress.tsv`. If you see `BEGAN` instead, the game did not go on where the
level was left, or the level was left at tick 0. See [Runs from a kept
save](../../play/docs/driver.md#runs-from-a-kept-save) to have the driver continue towards a particular goal.
