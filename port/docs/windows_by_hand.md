# What only a Windows PC can show

The port tests Windows under Wine. Both player folders have their own `by-hand.txt`.

    python3 port/runtime/pc_check.py FOLDER

This writes `check-pc.exe`, `by-hand.txt`, `make-report.cmd` and `version.txt`. The check leaves
`pc-check.txt` without personal names, addresses or folders.

## What the check looks at by itself

| Item | What it looks at |
| --- | --- |
| 1. The game's fixed memory and start | 64-bit Windows, ten trials of the fixed addresses and what holds them, three starts of the program, its integrity and the build name against `play.cmd`'s |
| The last game | faults, disk space, window, sound, missing music, what drew the pictures and how many it showed per second |
| 2. A folder with other letters | a folder named in three languages, made and read |
| 3. A protected folder | whether the folder for the saves and the game's own can be written to, and what stands in the way |
| 4. A memory stick | the file system, the room left, a file replaced while it is open, files left half written |
| 5. Virus scanners | 200 small files made, renamed and deleted; whether the check runs from inside a ZIP file |
| 6. Keeping time | 200 waits of a millisecond, also behind a hidden window; the battery and its saver |
| 8. Ctrl+C | whether it ends a program that puts its things away first |
| 9. A gamepad | count, motor requests and low batteries for library pads, PlayStation and Switch pads and possible duplicates, other pads with or without button maps |
| 10. A synced folder | whether the files are local and open, the `maps` folder and `default.xbe`, the game's own look at them all (a file cut short, a map of another build), the films and whether their decoder loads |
| 11, 12. The sound device | whether one opens and plays silence at the right pace; whether Windows's decoder for the music is there and starts |
| 13. The microphone | whether Windows lets programs use one. It is not opened |
| 14, 15. The network inside the PC | a packet to nobody, a port asked for twice, the game's seven ports and the ones it takes when they are held, the firewall's rule for the game |
| 16. A virtual machine or a tunnel | which kind of network the game would use |
| 17, 21, 22. Displays, a remote desktop, other keyboards | how many, how large, and whether the items below apply |
| 23. Two copies on one folder | whether the second is kept out |
| The graphics card | whether a 32-bit program gets one to draw with |

## What a person looks at

The numbers are the same. Each line says what to do, then what should happen. The last line of
`pc-check.txt` names the items that have nothing to show on that PC.

- **1. The game itself.** Start the game twice with a double click on halo2-port.exe, and once with play.cmd. Its window opens with a picture each time. The text window behind it goes away with the game, and stays after play.cmd.
- **2. A folder with other letters.** Put the game's folder under one with a space and letters outside English in its name, play, save and start again. The profile and the save are there.
- **4. A memory stick.** Play from a stick (FAT32 or exFAT) and start a second time. The second start is quicker than the first. Then run check-pc.exe from the stick: it finds no half-written file.
- **5. The download check.** Start halo2-port.exe after bringing the folder to the PC by a download. If Windows asks, "More info" and "Run anyway" start the game, and nothing asks at the next start.
- **6. The window covered.** Cover the game's window with another one for a minute while it plays (Windows 11 above all). The sound goes on evenly, and the game has not slowed down.
- **7. A click in the text window.** Click into the text window behind the game, so that words there are selected. The game goes on, and what it says there comes once a key is pressed in that window.
- **9. A real gamepad.** Play with it, let it rumble, and end the game while it does, once by closing the window and once with Ctrl+C; also pull it out and put it back. Every button does what it should, the motors stop each time, and the pad works again. A PlayStation pad and a Switch Pro Controller rumble too, on a cable and without, and so do a left and a right Joy-Con, which play as one gamepad. With two pairs, let the halves come back in a different order. Each pair plays together again. To change partners, hold L and R on the two waiting halves at once. The lamps of Nintendo's say which player it is: one is lit for the first, two for the second. Carry a pad without a cable out of reach while you walk: after about two seconds the game asks for it, and goes on once it is back. A pad for the PlayStation 3, one with a cable for the Switch and one of Logitech's with its switch at D play without rumble. With any of these, check each of its buttons, both sticks to their ends and both triggers, and say which kind it is.
- **10. A synced folder.** Give the game its files from a synced folder. It plays, with waits the first time a file is needed and none the second time.
- **11. The headset pulled out.** While the game plays, pull the headset out and put it back, switch a wireless one off and on, change the default device in Windows's sound settings, and once start the game with no device at all. The sound comes back within about two seconds on the new device, without a restart. The music plays from the title screen on, and after the PC slept in the middle of a spoken line the line goes on where it was.
- **12. A device another program has.** Play music with a program that takes the sound device for itself, then start the game and end the music. The game is silent at first and then sounds.
- **13. The microphone switched off.** Switch the microphone off for programs in Windows's privacy settings during a network game, then on again. The game goes on, and the others hear you again.
- **14. The firewall and a copy that goes.** At the first system link game allow it on private networks; then end one of three copies in the middle of a game, once by its window and once by its network cable. The others see each other's games, their game goes on, and they can join a new one without a restart.
- **16. A virtual machine or a tunnel.** If the check says that the PC is on more than one network, start a system link game. A PC with the port on your own network finds it. If it does not, write this PC's address on that network into settings.txt, in the line PORT_ONLINE_ADDRESS, without the # in front (ipconfig in a command prompt shows it as IPv4 Address), and start the game again.
- **17. Two displays.** With two, drag the window from one to the other, then unplug the second while the game is in full screen there, and leave full screen. The window keeps its size to the eye and stays sharp, and it is on the display that is left.
- **18. The title bar held.** Hold the title bar with the mouse, drag a border, and leave the window's menu open, half a minute each, in a level, while one loads and in a system link game. The picture, the sound and the other players go on, and no key or button stays held. (If not, HALO2_PORT_WINDOW_THREAD=0 brings back the old way, in which the game stops until the button is up.)
- **19. The screen locked, the PC asleep.** Lock and unlock the screen, then put the PC to sleep and wake it. The picture and the sound go on, the pointer is the window's again, and no key or button stays held.
- **20. The PC shut down.** Shut the PC down while the game runs, once right after a save. Windows does not ask about a program that does not answer, and the last save is whole.
- **21. A remote desktop.** If you play through one, or in a virtual machine that shares the mouse: the mouse turns the view, as far as the pointer can go in the window.
- **22. Other keyboards.** If the check names this item, press the right alt key of the German or French layout, or type with the Japanese, Chinese or Korean one. The left stick is not pressed, and no window for entering text opens over the game.
- **23. Two copies on one folder.** While the game runs, start halo2-port.exe of the same folder once more. The second one says that a game runs already and does not start, and the first goes on.
- **24. A maximised window.** Maximise the game's window, press F11 for full screen and F11 again, then click the button that makes the window smaller. It comes back from full screen maximised, the smaller window has the size and place it had before, and the mouse still turns the view.
- **25. The way to the first menu.** Give the ZIP file to someone who has not seen the game's port, with nothing else said, and watch: unpacking, check-pc.exe, halo2-port.exe, the title (Escape), a new profile and its name, the main menu. They get there with the folder's own words alone. Write down each place where they stopped or asked.
- **26. The disk pulled out.** Put your copy of the game on a USB stick, start the game with it, pull the stick out at the main menu, then start a new campaign. The game says that it has problems reading the disc and goes back to its menu, and the text window behind it says the true reason: the folder is no longer there. Put the stick back and start the game again: the campaign starts.
- **27. A program that draws over games.** If you use one (an overlay with the frame rate, a chat window over the game, a screen recorder), start the game five times with it running. The window opens each time. If it does not, the text window names what sits in the game's memory: write that name down.
- **28. The end in the middle of a save.** Let the game save, and close its window at that moment; then the same with the text window's own close button. At the next start the save is there each time, and the game had gone within a few seconds.
- **29. The game's language.** If Windows speaks French, German, Spanish, Italian, Japanese, Korean, Chinese or Portuguese to you, start the game. It speaks the same one, as far as your copy has it.
- **30. The speakers.** Stand beside something that sounds steadily, a machine or a fire, and turn round once. With six speakers the sound goes once round you with no gap and no jump, people talk from the middle, and the low-frequency speaker is silent unless the PC gives it the low tones of the others. With two, or a headset, left and right are right and what is behind you is a little quieter. In a fight the talk can be understood over the music and nothing crackles. Then change the PC's speaker setting while the game plays: the sound goes on with no jump, and the new speakers play from the next start on.
- **31. The virus scanner.** If Windows says that it found a threat, or halo2-port.exe is gone from the folder, leave the scanner on and take nothing back yet. In a command prompt type certutil -hashfile "%USERPROFILE%\Downloads\NAME.zip" SHA256, with the ZIP file's own name and place, and compare the checksum with the one on the release page. If they differ, delete the ZIP file and the folder. If they are the same, the ZIP file is the one that was put there; that is no promise that it is safe, and the choice is yours. The file is in Windows Security under Protection history, with Restore among its actions. A threat's name that ends in !ml is a guess: send that name with your report.
- **32. Aiming with the mouse itself.** Put HALO2_PORT_WINDOW_MOUSE_AIM = 1 into settings.txt and play a level with a mouse. The same way on the desk turns the view by the same angle, whether the hand goes slowly or quickly. The view does not jump when a menu closes, a level begins or the window is clicked again, and it is steady while you aim through a scope.
- **33. The wide picture.** With a wide display, 16:9, take the # away from HALO2_PORT_WIDESCREEN in settings.txt, put 1 behind its =, start the game and press F11. The picture fills the display with no bars. In a level the people and the wheels have their right shape, a scene has no bars above and below, and two players on one screen sit side by side. The menus, the letters and the display over a level are a third wider than usual: so they were on the console.
- **34. The campaign for four.** This one is an experiment. Take the # away from HALO2_PORT_CAMPAIGN_PLAYERS in settings.txt, put 4 behind its =, and start the game with three gamepads beside the keyboard, or with four. Choose the campaign, there the cooperative game, let each player press A and choose a profile, and play the first level. All four begin together, are still together when the level goes on to its next part, and come back beside each other when they fall. Tell us what went wrong: who was left behind, stuck or without a picture, and what you all did just before.
- **35. Map packs of your own.** If you own map packs, put them into a folder content beside the maps folder, one folder with all its files for each, and start a custom game. Every map of each pack is in the list with its name and its picture, and a match on it goes to its end. If one is missing or its match does not begin, make report.txt with check-pc.exe --report and send it: it says what is wrong with which pack.
