# Playing together on a home network

System Link lets up to 16 people play on one home network. Each device needs the game.
Use a [network you trust](strangers_and_failures.md#what-a-stranger-on-the-network-can-send).
No account or internet connection is needed. See [how PCs find each other](how_it_works.md#broadcasts),
[network play on a Mac](../../macos/README.md#network-play) or [Wi-Fi on Android](../../android/docs/playing.md#system-link-in-your-wi-fi).

## 1. Use builds from the same source revision

For matching PC builds,
[make both player folders](../../link/docs/player_folder.md#a-folder-for-a-player-on-windows-and-on-linux)
and unpack the right archive on each PC.

## 2. Start it

Follow [the first start](../../docs/playing.md#the-first-start)
on each PC. Choose "Don't Sign In" if asked. You should reach the main menu.

## 3. Check the firewall

Each PC must let in UDP on the ports the game uses. These are usually 31000 to 31006 for the first copy
and 31100 to 31106 for the second. If the game takes other ports, the [log](../../docs/trouble.md)
says which. Use those numbers in the commands below.

On Windows allow the game on private networks. If you said no, Windows will
not ask again. In Windows Security choose "Allow an app through firewall" and
tick the game for private networks. Or run this command as administrator:

    netsh advfirewall firewall add rule name="Halo 2 port" dir=in action=allow protocol=UDP localport=31000-31006 profile=private

On Linux, if a firewall is on, use the command for that firewall:

    sudo ufw allow 31000:31006/udp
    sudo firewall-cmd --add-port=31000-31006/udp

## 4. Meet

Choose "System Link" on the main menu. Press A (Enter) at sign-in. The list should begin with "Create New Game".

- One person chooses "Create New Game". This PC is the host. Choose one that
  can show at least 15 pictures a second, preferably on a cable.
- The others should see the host's game in the list within seconds. Choose it
  to enter the same lobby. If several games are listed, choose the same one.
- Before the host starts, friends sharing a PC press START on their own
  gamepads in the lobby. Each can take an unused saved profile or "Default" if listed.
  Several can take "Default". Make any new profiles before entering the lobby.
- The host chooses the map and kind of game under "Game Setup", returns to
  the first tab of the lobby and presses A to start the countdown.
  If anyone lacks the map, the lobby says so and A does nothing.
  Choose another map, or give that PC a complete copy of the game or the same
  [map pack](../../docs/map_packs.md).

## 5. Two copies on one PC

Give each copy [its own saves](../../docs/saves.md#where-the-saves-are).
Follow step 4 in both windows. See [what happens if all the ports are taken](strangers_and_failures.md#a-port-the-copy-cannot-bind).

## 6. When it does not work

If "System Link" reports no network, check the connection
and look for "cannot bind" in the [log](../../docs/trouble.md).
`PORT_ONLINE_ADDRESS = off` and a build made with `--no-online-native` also
leave System Link off.

If the other PC sees only "Create New Game", look for "heard another copy of the game"
in [both logs](../../link/docs/player_folder.md#after-a-game). For the changes below see
[how to edit the settings](../../docs/settings.md#the-players-file).

- **Neither log has the line.** Check that both PCs are on the same network
  (a guest Wi-Fi may be separate) and check both firewalls. If the router
  keeps back broadcasts, put `PORT_ONLINE_BROADCAST = 203.0.113.11` on one
  PC, replacing the example with the **other PC's** IPv4 address. For a VPN
  between homes use the other PC's address on the VPN.
- **Only one log has the line.** Check the firewall on the PC without it.
- **Both logs have the line.** Check that one player created a lobby. Both PCs must allow
  [searches and replies](how_it_works.md#broadcasts) on UDP port 31001 by default.
- **A PC has several networks.** Try `PORT_ONLINE_ADDRESS = 192.0.2.7`,
  replacing the example with **this PC's** IPv4 address on the shared network.
- **The log says "built from another state of the port".** Get both folders
  from the same build.
- **Other players' vehicles hop.** Try a cable in place of wireless. Check
  the host's speed too. [What the tests showed](tried.md#a-full-house).

## 7. A headset on Linux or Windows

To use the PC's default microphone and sound output, set these lines
in [settings.txt](../../README.md#settings) and restart the game.
The setting counts ports from 0 to 3. Use 0 for [the game's first port](../../runtime/docs/gamepads.md#gamepads).

    PORT_ONLINE_HEADSET = 0
    PORT_ONLINE_HEADSET_MICROPHONE = host
    PORT_ONLINE_HEADSET_EARPIECE = host

You can leave out the first line for port 0. If you set only the microphone or only
the earpiece, `log.txt` says which is missing unless `PORT_ONLINE_HEADSET_TALK=on`.
With none of the three set, you normally hear others on the speakers and cannot
talk.

Try talking in the lobby. With both sound settings on, you should hear each
other. In play, nearby voices normally come from the speakers, from where
the players stand. In a team game hold the white button (F or the gamepad's
left shoulder) to speak to the whole team for up to ten seconds at a time. While
you speak, other voices get quieter in your earpiece. The speakers stay at their
usual level.
The anonymous voice mask in your profile makes your voice softer and
breathier and changes its resonances. Your pitch stays the same.
