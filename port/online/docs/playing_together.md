# Playing together on a home network

For two or more people, each with a PC (Linux or Windows), their own copy of the
game's files, and the same home network. No account, no internet.

**1. The game with the network in it.** Everybody needs a folder made from the same state of this repository. [Building
it](../../docs/building.md) lists the tools; the network is in the folders it makes for a player:

    # for a Linux PC, and for a Windows PC, also made on Linux
    python3 port/link/player_folder.py --linux FOLDER --windows OTHER

**2. Start it.** Linux: double-click `halo2-port` in that folder. Windows:
double-click `halo2-port.exe`. The first time it asks for the copy of the game:
the image of the disc, or `default.xbe` in the folder that holds it and `maps`;
without the executable no game starts.

**3. Meet.** Take a profile, the main menu's fourth entry, "System Link", and A
on the sign-in screen. One person takes "Create New Game"; the others see that
game in the same list seconds later and pick it. In the lobby the first person
picks map and kind of game under "Game Setup" and starts. That person's PC runs
the game for all, so it ought to be near the others, on a cable, and show 15
pictures a second or more, or everybody's game suffers. Friends on the same PC
press START on their own gamepads in the lobby and take "Default", all of them
if they like. A profile of one's own is made before that, with A on the sign-in
screen. 16 players is the most; a second game can go on beside the first on the
same network, and the list shows both. When a map is missing from somebody's
folder the lobby says so and A does nothing: take another map, or give that PC a
whole copy of the game.

**4. The firewall** has to let in UDP ports 31000 to 31006. Windows asks at the
first start: allow private networks. Whoever said no gets no second question:
Windows Security, "Allow an app through firewall", tick the game. Or type, as
administrator, and on Linux where a firewall is on, one of the others (a second
copy on the PC has 31100 to 31106):

    netsh advfirewall firewall add rule name="Halo 2 port" dir=in action=allow protocol=UDP localport=31000-31006
    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp

**5. Two copies on one PC.** The second needs a place of its own for its files,
or it says that the game runs already and ends. Copy the port's folder, make an
empty folder `drives` in the copy, beside the program, and start both. The
second finds ports by itself. Four copies are the most: "System Link" in a fifth
says that there is no network, until one ends.

**6. When it does not work.** With no network, or in a build made with
`--no-online-native`, "System Link" answers "Network Problems: we could not
detect a network connection". When there is only "Create New Game" in the list,
look at `log.txt` on both PCs: on Windows beside the program, on Linux in
`.local/share/halo2-port` in the home folder, or in the terminal it was started
from. A copy that hears another writes "heard another copy of the game":

- Neither has one: they are on two networks (a guest Wi-Fi is one), both
  firewalls said no, or the router keeps back what is sent to everybody. For the
  last, name the other PC's address in the `settings.txt` of one:
  `PORT_ONLINE_BROADCAST = 203.0.113.11` (put in the address its system shows).
  A VPN between two homes often needs it too, with the other PC's address in it.
- One has it and the other has not: the firewall of the one without it.
- A PC with a VPN, two network cards or a virtual machine: keep the game to one
  of its networks, by its address there in its `settings.txt`, as in
  `PORT_ONLINE_ADDRESS = 192.0.2.7`.
- A line "built from another state of the port": make both folders anew.
- In the game the others' vehicles hop: the network's delay is uneven. Try a
  cable in place of wireless.

**7. A headset.** Three lines of `settings.txt` make the PC's microphone and sound the headset of one player. They are
in the file ([Settings](../../README.md#settings) with a `#` in front, which has to go. The number 0 is who pressed
first at the title, 1 the next one:

    PORT_ONLINE_HEADSET = 0
    PORT_ONLINE_HEADSET_MICROPHONE = host
    PORT_ONLINE_HEADSET_EARPIECE = host

It takes all three: `log.txt` says when the microphone or the earpiece is
missing. Without them you hear the others on the speakers and cannot talk. The
profile's "voice mask" makes your voice another's, half as high. In a map only
players near you hear you, from the speakers and from where you stand. In a team
game, hold the white button (F, or a gamepad's left shoulder) for your whole team.
