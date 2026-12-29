# Playing together on a home network

System Link lets up to 16 people play together on Linux and Windows PCs on
one home network. Up to four can share a PC. Each PC needs the game's files.
No account or internet connection is needed. Use a [network you
trust](strangers_and_failures.md#what-a-stranger-on-the-network-can-send).

**1. Get the same build on every PC.** If you have matching player folders,
go to step 2. To make them, install [the tools](../../docs/building.md#the-tools)
on Linux. From the root of a Git clone run the command below. Replace `FOLDER`
and `OTHER` with two different folder names. It makes `FOLDER.tar.gz` for
Linux and `OTHER.zip` for Windows. Unpack the right archive on each PC.

    python3 port/link/player_folder.py --linux FOLDER --windows OTHER

**2. Start it.** Follow [the first start](../../docs/playing.md#the-first-start)
on each PC. Choose "Don't Sign In" if asked. You should reach the main menu.
If Windows asks about the firewall, allow private networks. See step 3 before
looking for another PC's game.

**3. Check the firewall.** Each PC must let in UDP ports 31000 to 31006.
A second copy on one PC usually takes 31100 to 31106.

On Windows allow the game on private networks. If you said no, Windows will
not ask again. In Windows Security choose "Allow an app through firewall" and
tick the game for private networks. Or run this command as administrator:

    netsh advfirewall firewall add rule name="Halo 2 port" dir=in action=allow protocol=UDP localport=31000-31006

On Linux, if a firewall is on, use the command for that firewall:

    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp

**4. Meet.** Choose "System Link", the fourth entry on the main menu. Press A
(Enter) on the sign-in screen. You should see a list with "Create New Game"
first.

- One person chooses "Create New Game". This PC is the host. Choose one that
  can show at least 15 pictures a second, preferably on a cable.
- The others should see the host's game in the list within seconds. Choose it
  to enter the same lobby. If several games are listed, choose the same one.
- Before the host starts, friends sharing a PC press START on their own
  gamepads in the lobby. Each can take an unused saved profile or "Default".
  Several can take "Default". Make any new profiles before entering the lobby.
- The host chooses the map and kind of game under "Game Setup" and starts the
  countdown. If anyone lacks the map, the lobby says so and A does nothing.
  Choose another map, or give that PC a complete copy of the game or the same
  [map pack](../../docs/map_packs.md).

**5. Two copies on one PC.** The second needs a place of its own for its files,
or it says that the game runs already and ends. Unpack the port a second time.
Make an empty folder `drives` beside the second program and start both. The
second asks for the game's files again. You can choose the same `default.xbe`.

The port can find [four sets of ports](strangers_and_failures.md#a-port-the-copy-cannot-bind)
by itself. With all four taken, a fifth copy reports no network until a set
comes free.

**6. When it does not work.** If "System Link" reports no network, check the
connection and look for "cannot bind" in the [log](../../docs/trouble.md).
`PORT_ONLINE_ADDRESS = off` and a build made with `--no-online-native` also
leave System Link off.

If the host has made a game but the other PC sees only "Create New Game",
look for "heard another copy of the game" in both logs. On Windows `log.txt`
is beside the program. On Linux it is with the [saves](../../docs/saves.md),
and a game started in a terminal writes there too.

Change `settings.txt` in the saves folder. Remove the `#` from the line you
want, save the file and start the game again.

- **Neither log has the line.** Check that both PCs are on the same network
  (a guest Wi-Fi may be separate) and check both firewalls. If the router
  keeps back broadcasts, put `PORT_ONLINE_BROADCAST = 203.0.113.11` on one
  PC, replacing the example with the **other PC's** IPv4 address. For a VPN
  between homes use the other PC's address on the VPN.
- **Only one log has the line.** Check the firewall on the PC without it.
- **A PC has several networks.** Try `PORT_ONLINE_ADDRESS = 192.0.2.7`,
  replacing the example with **this PC's** IPv4 address on the shared network.
- **The log says "built from another state of the port".** Get both folders
  from the same build.
- **Other players' vehicles hop.** Try a cable in place of wireless. Check
  the host's speed too. [What the tests showed](tried.md#a-full-house).

**7. A headset.** To use the PC's default microphone and sound output, set
these lines in [settings.txt](../../README.md#settings) and restart the game.
The number is the controller port, 0 to 3. Port 0 belongs to whoever pressed
Start or A first at the title. The other ports go by [the gamepads' order](../../runtime/docs/gamepads.md).

    PORT_ONLINE_HEADSET = 0
    PORT_ONLINE_HEADSET_MICROPHONE = host
    PORT_ONLINE_HEADSET_EARPIECE = host

You can leave out the first line for port 0. If you set only the microphone
or only the earpiece, `log.txt` says which is missing. With none of the three
set, you hear others on the speakers and cannot talk.

Try talking in the lobby. With both sound settings on, you should hear each
other. In play, nearby voices normally come from the speakers, from where
the players stand. In a team game hold the white button (F or the gamepad's
left shoulder) to speak to the whole team. The profile's voice mask halves
the pitch of your voice.
