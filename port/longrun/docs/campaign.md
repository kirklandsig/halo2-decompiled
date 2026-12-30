# A campaign, held against the game's own rules

Use `campaign.py` to check that a campaign returns to the right place after a death, a restart or a save.
It starts `port/play/run.py`. While [the driver](../../play/docs/driver.md) plays, `campaign.py`
compares the game's clock with the time of its last checkpoint. Both are in ticks, normally 30 a second.

Run from the repository's root. `FOLDER` contains `maps`, `FILE` is your `default.xbe`, `OUT` is a
folder for the reports (`build/port/longrun/campaign` without `--out`) and `NAME` names the saves to keep
under `build/play/saves/`. Choose a fresh `NAME` and report folder. Reusing a name replaces its saves.
Put `campaign.py`'s own options before the first option for `run.py`. Keep `--drive` in both commands.

    python3 port/longrun/campaign.py --leave 4600 --out OUT --script campaign --drive \
        --difficulty easy --seconds 5000 --xbe FILE --data FOLDER --keep-saves NAME

`OUT/progress.tsv` has the lines below and the final `END` count. A `FAULT` gives the script status 1.
Each run begins the file anew. `BEGAN` marks a fresh start. The script gives maps letters in the order
it sees them. With `--kept` it reserves A for the map it expects to resume.

The table gives the game's rules. The script allows for ticks between samples. It reports `NEW LEVEL`
without checking that the old save is gone. On `WENT ON` it checks the map and time, but does not
check that the game made another save.

| line | the game's rule |
| --- | --- |
| `SAVED` | a checkpoint keeps the game time it is made at (`game_state_write_next_copy`) |
| `SET BACK` | a death, and going back to the last save, come back to exactly that time on the same map (`main_perform_revert`, `game_state_restore_selected_save`); so does the end of a level's opening scene, to the save made at its first tick |
| `BEGUN AGAIN` | with no save yet in the level, it begins again |
| `LEFT` | save and quit restores the last checkpoint and writes it to the profile. With no checkpoint yet it keeps the current place (`game_state_save_to_profile`) |
| `WENT ON` | going on comes back to the time the profile has, on the same map, and makes a save of its own there (`game_state_load_from_profile`) |
| `NEW LEVEL` | a new level has no save of the level before |

`DIED` means the script lost sight of the first player's unit after tick 60. It helps tell a death from a return
the game script requested.

If the game has two checkpoints, it counts each countdown to a return that starts less than 8 seconds
of game time after the latest save. On the fifth in a row it selects the older checkpoint
(`game_state_count_quick_reverts`). The script can report `FAULT` for that return even when the game
did what it should.

At second 4600 of this run, `--leave` takes control from the driver. In a campaign level it asks to
save and quit. Outside the campaign it waits 15 seconds for the profile write before asking the game
to close. `--keep-saves` can also make the driver [save and resume earlier](../../play/docs/driver.md#runs-from-a-kept-save).

Before the second run, look for `LEFT` near the end of `OUT/progress.tsv`, `END` with `0 faults`
and the message `saved game files kept as NAME`. Check that `OUT/kept.tsv` has the expected map
and tick. `--kept` reads that prediction. `--saves-from` supplies the actual saves. Use the same
`NAME` and another report folder.

    python3 port/longrun/campaign.py --kept OUT/kept.tsv --out OUT2 --script resume --drive \
        --seconds 500 --xbe FILE --data FOLDER --saves-from NAME

Look for `WENT ON` without `FAULT` in `OUT2/progress.tsv` and `0 faults` on the `END` line.
`BEGAN` with `FAULT` means the map changed. `BEGAN` without `FAULT` on return means the expected
tick was zero. If neither line appears, the script has yet to see a nonzero tick on return.
See [Runs from a kept save](../../play/docs/driver.md#runs-from-a-kept-save) to have the driver
continue toward a particular goal.
