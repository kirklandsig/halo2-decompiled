#!/bin/sh
# port/macos/app/launch.sh: what "Halo 2 Port.app" does when opened (port/macos/bundle.py puts it in Resources).
# The first time it asks for the player's own game: a folder, or a disc image, out of which it copies the game once. Then
# it reads the player's options.txt, runs the loader and tells the player if that fails. The steps stand at the end.
#   --choose-folder   forget the remembered folder and ask again
# For tests: HALO2_APP_SUPPORT (another folder for saves and logs), HALO2_APP_CHOOSER and HALO2_APP_MESSAGE (programs
# in place of the two dialogs), HALO2_APP_LOADER (in place of the loader).
NO_START=70   # the app's own files are not where they should be; stub.c ends with the same
contents=$(cd "$(dirname "$0")/.." && pwd) || exit "$NO_START"
support=${HALO2_APP_SUPPORT:-$HOME/Library/Application Support/Halo 2 Port}
loader=${HALO2_APP_LOADER:-$contents/MacOS/loader}
remembered=$support/game-folder
log=$support/logs/halo2.log

# choose QUESTION: ask for the game and print the path of the folder or the disc image. Fails if the player cancels or
# if the dialog cannot be shown.
choose() {
    if [ -n "${HALO2_APP_CHOOSER:-}" ]; then
        "$HALO2_APP_CHOOSER" "$1"
    else
        # One dialog cannot offer both a file and a folder.
        /usr/bin/osascript -e 'on run argv' -e 'activate' \
            -e 'set chosenButton to button returned of (display dialog (item 1 of argv) with title "Halo 2 Port" buttons {"Cancel", "A folder", "A disc image (ISO)"} default button 3 cancel button 1)' \
            -e 'if chosenButton is "A folder" then return POSIX path of (choose folder with prompt "The folder with the maps folder and default.xbe")' \
            -e 'return POSIX path of (choose file with prompt "Your Xbox disc image of the game")' -e 'end run' "$1"
    fi
}

# tell_player TEXT [LOG]: show a message, and with LOG a second button that shows that file in Finder. The message also
# goes to the log's folder, for where no dialog can be shown.
tell_player() {
    printf '%s\n' "$1" >>"$support/logs/dialog.log"
    if [ -n "${HALO2_APP_MESSAGE:-}" ]; then
        "$HALO2_APP_MESSAGE" "$@"
        return
    fi
    buttons='{"OK"}'
    [ -n "${2:-}" ] && buttons='{"Show Log", "OK"}'
    answer=$(/usr/bin/osascript -e 'on run argv' -e 'activate' \
        -e "return button returned of (display dialog (item 1 of argv) with title \"Halo 2 Port\" buttons $buttons default button \"OK\" with icon caution)" \
        -e 'end run' "$1" 2>>"$support/logs/dialog.log")
    [ "$answer" = "Show Log" ] && /usr/bin/open -R "$2"
}

# wrong_with FOLDER: print why it cannot be used as the game's folder, or nothing if it can.
wrong_with() {
    if [ ! -d "$1" ]; then
        echo "The folder is not there."
    elif ! ls "$1" >/dev/null 2>&1; then
        echo "The folder cannot be read. macOS may have refused access: see System Settings, Privacy & Security, Files and Folders."
    elif [ ! -d "$1/maps" ]; then
        echo "It has no maps folder in it."
    elif [ ! -f "$1/default.xbe" ]; then
        echo "It has no file default.xbe in it."
    fi
}

# image_or_folder FOLDER: print the disc image in it if it holds no game but exactly one image, as Downloads may.
# Otherwise print FOLDER itself.
image_or_folder() {
    if [ -d "$1" ] && [ ! -d "$1/maps" ]; then
        images=$(find "$1" -maxdepth 1 -type f -iname '*.iso' 2>/dev/null)
        if [ "$(printf '%s\n' "$images" | grep -c .)" = 1 ]; then
            printf '%s\n' "$images"
            return
        fi
    fi
    printf '%s\n' "$1"
}

# copy_game IMAGE: copy the game out of a disc image into the app's own folder. Tells the player and fails if the image
# cannot be read. The copy of an earlier image stays until the new one is whole.
copy_game() {
    rm -rf "$support/game.part"
    printf '%s\n' "Copying the game out of $1" >>"$support/logs/dialog.log"
    [ -n "${HALO2_APP_MESSAGE:-}" ] || /usr/bin/osascript -e 'display notification "This takes a minute or two. The game starts when it is done." with title "Halo 2 Port: copying your disc image"' >/dev/null 2>&1
    if ! "$contents/MacOS/xiso" "$1" "$support/game.part" >"$support/logs/xiso.log" 2>&1; then
        rm -rf "$support/game.part"
        tell_player "That disc image could not be read: $1

$(tail -n 1 "$support/logs/xiso.log" | cut -c 1-300)"
        return 1
    fi
    rm -rf "$support/game"
    mv "$support/game.part" "$support/game"
    return 0
}

# Set folder to the one of the last start. It stays empty if there is none or if that one cannot be used any more.
recall_folder() {
    folder=
    [ -f "$remembered" ] || return
    folder=$(cat "$remembered")
    [ -n "$folder" ] || return
    why=$(wrong_with "$folder")
    [ -n "$why" ] || return
    tell_player "The game folder used before cannot be used: $folder

$why

Choose it again."
    folder=
}

# Ask until the player has chosen a game that can be used. Set folder to it and remember it. Ends the app if the player
# cancels.
ask_for_folder() {
    while [ -z "$folder" ]; do
        if ! chosen=$(choose "Where is your own copy of the game? Pick its disc image, or a folder that holds the maps folder and default.xbe." \
            2>"$support/logs/chooser.log"); then
            # -128: the player pressed Cancel
            grep -q -- '-128' "$support/logs/chooser.log" && exit 0
            tell_player "Halo 2 Port could not ask for the game folder.

$(tail -n 3 "$support/logs/chooser.log" | cut -c 1-300)"
            exit 1
        fi
        chosen=${chosen%/}
        [ -n "$chosen" ] || exit 0
        chosen=$(image_or_folder "$chosen")
        if [ -f "$chosen" ]; then
            copy_game "$chosen" || continue
            chosen=$support/game
        fi
        why=$(wrong_with "$chosen")
        if [ -n "$why" ]; then
            tell_player "That folder cannot be used: $chosen

$why"
        else
            folder=$chosen
            printf '%s\n' "$folder" >"$remembered"
        fi
    done
}

# Take over the player's own settings from options.txt, one NAME=VALUE a line without spaces around the sign. A value
# that the environment has already counts more. Write the file with examples if there is none. (The Mac build does not
# read the port's settings.txt yet.)
read_options() {
    options=$support/options.txt
    if [ ! -f "$options" ]; then
        cat >"$options" <<'END'
# Settings for Halo 2 Port: take the # off a line to use it. They count from the next start.
# Full screen from the start (in the game: Option+Return, or F11):
# HALO2_PORT_WINDOW_FULLSCREEN=1
# The window's size in multiples of the game's picture, 1 to 16, or auto:
# HALO2_PORT_WINDOW_SCALE=2
# The keyboard and each gamepad a player of its own:
# HALO2_PORT_WINDOW_PLAYER=
END
    fi
    carriage_return=$(printf '\r')
    while IFS= read -r line || [ -n "$line" ]; do
        line=${line%"$carriage_return"}
        case $line in
        HALO2_PORT_*=* | PORT_ONLINE_*=*)
            name=${line%%=*}
            case $name in *[!A-Z0-9_]*) continue ;; esac
            eval "[ -n \"\${$name+set}\" ]" || export "$name=${line#*=}"
            ;;
        esac
    done <"$options"
}

# Give the loader what the app decides: how to draw, the window, the sound, the libraries in the bundle, and where the
# game and the saves are. The player's settings count more, but for the last three.
set_defaults() {
    export HALO2_PORT_GRAPHICS="${HALO2_PORT_GRAPHICS:-vulkan}"
    export HALO2_PORT_WINDOW="${HALO2_PORT_WINDOW-1}"
    export HALO2_PORT_WINDOW_NEEDED="${HALO2_PORT_WINDOW_NEEDED-$HALO2_PORT_WINDOW}"
    export HALO2_PORT_WINDOW_SCALE="${HALO2_PORT_WINDOW_SCALE-auto}"
    export HALO2_PORT_WINDOW_PLAYER="${HALO2_PORT_WINDOW_PLAYER-first}"
    export HALO2_PORT_SOUND_OUTPUT="${HALO2_PORT_SOUND_OUTPUT-coreaudio}"
    [ -n "$HALO2_PORT_SOUND_OUTPUT" ] || unset HALO2_PORT_SOUND_OUTPUT
    export HALO2_PORT_WINDOW_LIBRARY="${HALO2_PORT_WINDOW_LIBRARY:-$contents/Frameworks/libSDL2-2.0.0.dylib}"
    export HALO2_PORT_MACOS_VULKAN="${HALO2_PORT_MACOS_VULKAN:-$contents/Frameworks/libMoltenVK.dylib}"
    export HALO2_PORT_MACOS_LIBRARIES="${HALO2_PORT_MACOS_LIBRARIES:-$contents/Frameworks}"
    export HALO2_PORT_DRIVE_D="$folder" HALO2_PORT_XBE="$folder/default.xbe" HALO2_PORT_ROOT="$support/saves"
}

# Run the loader with its output in the log, and set status to its exit status. A signal that ends the app ends the
# loader too, and asked_to_stop is set then.
run_loader() {
    "$loader" "$contents/Resources/game.elf" >>"$log" 2>&1 &
    child=$!
    asked_to_stop=
    trap 'asked_to_stop=1; kill "$child" 2>/dev/null' TERM INT HUP
    wait "$child"
    status=$?
    # A signal ends the wait before the loader has ended.
    while kill -0 "$child" 2>/dev/null; do
        wait "$child"
        status=$?
    done
}

# ------------------------------------------------------------- what happens when the app is opened

mkdir -p "$support/saves" "$support/logs" || {
    tell_player "Halo 2 Port cannot make its folder: $support"
    exit 1
}
[ "${1:-}" = "--choose-folder" ] && rm -f "$remembered"
recall_folder
ask_for_folder
read_options
set_defaults

[ -f "$log" ] && mv -f "$log" "$support/logs/halo2.previous.log"
echo "Halo 2 Port, $(date), macOS $(sw_vers -productVersion), game folder: $folder" >"$log"
cd "$support" || exit "$NO_START"
run_loader
echo "ended with status $status" >>"$log"
if [ "$status" -ne 0 ] && [ -z "$asked_to_stop" ]; then
    said=$(grep -E '^(STOP:|window:|no window|port link:|dyld)' "$log" | tail -n 1 | cut -c 1-300)
    tell_player "The game stopped unexpectedly (status $status).
${said:+
$said
}
The log is at $log" "$log"
    exit "$status"
fi
exit 0
