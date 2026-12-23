#!/bin/sh
# port/runtime/linux/check-pc.sh: the first thing a player starts on a Linux
# PC. It looks at what the port needs from the PC, says in plain words what
# passed, what did not and what to install, and leaves the same words in one
# short text file, pc-check.txt, which the player can send.
#
#     sh check-pc.sh                      what the PC has; whether the game's
#                                         program beside this file, halo2-port,
#                                         starts on it; and the player's own
#                                         copy of the game that play.sh
#                                         remembers (or HALO2_PORT_DRIVE_D's)
#     sh check-pc.sh PROGRAM              the same with another program
#     sh check-pc.sh PROGRAM FOLDER       and with the folder that holds
#                                         another maps folder
#
# Why a script of the shell. The port is a 32-bit program, and most of what
# can be missing on a 64-bit desktop is the 32-bit half of its libraries: a
# program of the port's own would not start just where the check is needed.
# This one uses the shell and the small programs every system has.
#
# What it needs to know of the port: the libraries the game's program is
# linked with (port/link.py), and the ones it opens as it runs: the window's
# (port/window/window_library.c), the graphics driver's loader
# (port/graphics/graphics_vulkan.c), the sound's (port/sound/pulse.c,
# alsa.c) and the music's (port/sound/music_linux.c). A library is looked for
# as the system's loader does it, in the loader's own list (ldconfig -p), and
# only its 32-bit form counts.
#
# What the text file may hold. No user name, computer name, address or
# folder, and nothing out of the game's files: every line is a text of this
# file with numbers, a library's name or the system's own name in it.
#
# Started with no terminal (a double click in a file manager), it shows its
# words in a message window. It ends with 0 when all passed, 1 when
# something did not.
#
# For the test (port/runtime/linux/test.py): PORT_PC_CHECK_ROOT is a folder
# that stands in front of every place of the system's; the text says so.

root=${PORT_PC_CHECK_ROOT:-}
program=${1:-}
data=${2:-${HALO2_PORT_DRIVE_D:-}}
report=
failures=0
packages=
# the system's small programs in one language, and its folders for them
LC_ALL=C
export LC_ALL
PATH=$PATH:/usr/sbin:/sbin
# a double click gives no words: the program is the one beside this file
# (port/runtime/linux/folder.py puts it there)
beside=$(dirname "$(readlink -f "$0")")/halo2-port
[ -z "$program" ] && [ -e "$beside" ] && program=$beside

# ---- the text ----

put()
{
	report="$report$1
"
}

part()
{
	put ""
	put "$1"
}

# one line: its label, its words, folded behind the label
line()
{
	put "$(printf '%s\n' "$2" | fold -s -w 74 | {
		label=$1
		while IFS= read -r words
		do
			printf '  %-14s %s\n' "$label" "${words% }"
			label=
		done
	})"
}

passed() { line "passed" "$1"; }
to_know() { line "to know" "$1"; }
not_checked() { line "not checked" "$1"; }
failed()
{
	failures=$((failures + 1))
	line "DID NOT PASS" "$1"
}

# a package to install, by what lacks: the name of its family's own
want()
{
	case $family in
	debian) name=$2 ;;
	fedora) name=$3 ;;
	arch) name=$4 ;;
	suse) name=$5 ;;
	*) name=$1 ;;
	esac
	[ "$name" ] || return
	case " $packages " in
	*" $name "*) ;;
	*) packages="$packages${packages:+ }$name" ;;
	esac
}

# ---- the system ----

# the family of the system's packages
family=
release=
system="this system"
if [ -r "$root/etc/os-release" ]
then
	kind=$(sed -n 's/^ID=//p; s/^ID_LIKE=//p' "$root/etc/os-release" | tr -d "\"'" | tr '\n' ' ')
	# its own name first, then its release's number, or its name in the
	# system it was built on
	release=$(sed -n 's/^ID=/1/p; s/^VERSION_ID=/2/p; s/^UBUNTU_CODENAME=/3/p; s/^DEBIAN_CODENAME=/3/p; s/^VERSION_CODENAME=/4/p' \
		"$root/etc/os-release" | tr -d "\"'" | sort | cut -c 2- | tr '\n' ' ')
	system=$(sed -n 's/^PRETTY_NAME=//p' "$root/etc/os-release" | tr -d "\"'" | tr -cd 'A-Za-z0-9 ./()+-' | cut -c 1-60)
	case " $kind " in
	*" debian "* | *" ubuntu "*) family=debian ;;
	*" fedora "* | *" rhel "*) family=fedora ;;
	*" arch "*) family=arch ;;
	*suse*) family=suse ;;
	esac
fi

# the first five bytes say a library's kind: 1 at the end for a 32-bit one
is_32()
{
	[ -r "$1" ] && [ "$(head -c 5 "$1" | od -An -tx1 | tr -d ' \n')" = 7f454c4601 ]
}

listed=$(ldconfig -p 2> /dev/null)

# where the 32-bit form of a library is; nothing where it is not
find_32()
{
	{
		printf '%s\n' "$listed" | sed -n "s|^[[:space:]]*$1 (.*) => ||p"
		for folder in /lib/i386-linux-gnu /usr/lib/i386-linux-gnu /usr/lib32 /lib32 /usr/lib /lib
		do
			echo "$folder/$1"
		done
	} | while IFS= read -r place
	do
		if is_32 "$root$place"
		then
			printf '%s\n' "$place"
			break
		fi
	done
}

put "What check-pc.sh found on this PC, for the game's port (text form 1)"
put ""
put "This file holds no name of a user or of this PC, no network address, no folder's name and"
put "nothing out of the game's files, so it can be sent as it is."
[ "$root" ] && put "" && put "A test of the check itself: parts of this PC were replaced by stand-ins."

part "The system"
machine=$(uname -m)
case $machine in
x86_64) passed "A 64-bit system for x86 processors: $system." ;;
i?86) failed "This is a 32-bit system. The game's graphics memory lies above the addresses it gives a program: the game needs a 64-bit one." ;;
*) failed "This PC's processor is no x86 one ($machine), and the port is a program for those." ;;
esac
library=$(getconf GNU_LIBC_VERSION 2> /dev/null | sed -n 's/^glibc //p')
if [ -z "$library" ]
then
	failed "This system's C library is not the GNU one, which the game's program needs."
elif [ "$program" ] && [ -r "$program" ]
then
	needed=$(grep -a -o 'GLIBC_2\.[0-9]*' "$program" | sed 's/^GLIBC_2\.//' | sort -n | tail -n 1)
	have=$(printf '%s\n' "$library" | sed 's/^2\.\([0-9]*\).*/\1/')
	if [ "${needed:-0}" -gt "${have:-0}" ] 2> /dev/null
	then
		failed "The game's program was made for a newer system: it needs version 2.$needed of the C library, and this system has $library. No package changes that: it takes a newer release of the system, or a program made on an older one."
	else
		passed "The C library is new enough ($library; the game's program needs 2.${needed:-0})."
	fi
else
	to_know "The C library is version $library."
fi

part "32-bit programs"
loader=/lib/ld-linux.so.2
runs=
if [ ! -e "$root$loader" ]
then
	failed "This system has no 32-bit programs' C library, so the game's program does not start: a terminal says that the file is not there, although it is, and a file manager says nothing."
	want "the 32-bit C library" libc6:i386 glibc.i686 lib32-glibc glibc-32bit
else
	# a kernel that starts none makes this shell try the file as a script of
	# its own, so any status but 0 says so
	if "$root$loader" --version > /dev/null 2>&1
	then
		passed "32-bit programs start here."
		runs=1
	else
		failed "This system's kernel starts no 32-bit programs. Some systems ship with that switched off: start the PC with ia32_emulation=1 added to the kernel's command line."
	fi
fi
# the C++ library and the compiler's support library are in the program itself
# (port/link.py), so the C library's mathematical part is left
if [ "$(find_32 libm.so.6)" ]
then
	passed "The library the game's program is linked with is here in its 32-bit form."
else
	want libm.so.6 libc6:i386 glibc.i686 lib32-glibc glibc-32bit
	failed "The game's program does not start without this library in its 32-bit form: libm.so.6."
fi

# a library the game opens as it runs: 0 when it is here with everything it
# needs in turn
opens()
{
	place=$(find_32 "$1")
	lacks=
	[ "$place" ] || return 1
	[ "$runs" ] || return 0
	lacks=$("$root$loader" --list "$root$place" 2> /dev/null | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p' | sort -u | tr '\n' ' ' | sed 's/ $//')
	[ -z "$lacks" ]
}

part "The window"
if opens libSDL2-2.0.so.0
then
	passed "The window library (SDL 2) is here in its 32-bit form."
else
	if [ "$lacks" ]
	then
		failed "The 32-bit window library (SDL 2) is here, but not what it needs in turn: $lacks. Without it the game runs with no window: nothing is seen of it."
	else
		failed "The window library (SDL 2) is not here in its 32-bit form. Without it the game runs with no window: nothing is seen of it."
	fi
	want libSDL2-2.0.so.0 libsdl2-2.0-0:i386 libSDL2-2.0.so.0 lib32-sdl2 libSDL2-2_0-0-32bit
fi
if [ "$DISPLAY$WAYLAND_DISPLAY" ]
then
	passed "There is a desktop to open a window on."
else
	failed "This was not started from a desktop: there is no display to open a window on."
fi

part "The graphics card"
# the makers of the cards the kernel lists
nvidia=
mesa=
for card in "$root"/sys/bus/pci/devices/*
do
	[ -r "$card/class" ] || continue
	case $(cat "$card/class") in
	0x03*) ;;
	*) continue ;;
	esac
	case $(cat "$card/vendor" 2> /dev/null) in
	0x10de) if [ -r "$root/proc/driver/nvidia/version" ]; then nvidia=1; else mesa="$mesa nouveau"; fi ;;
	0x1002) mesa="$mesa radeon" ;;
	0x8086) mesa="$mesa intel" ;;
	esac
done
if opens libvulkan.so.1
then
	passed "The graphics drivers' loader (Vulkan) is here in its 32-bit form."
else
	failed "The graphics drivers' loader (Vulkan) is not here in its 32-bit form: the processor would draw the game, far too slowly to play."
	want libvulkan.so.1 libvulkan1:i386 vulkan-loader.i686 lib32-vulkan-icd-loader libvulkan1-32bit
fi
# the drivers, by the lists they leave for the loader; the software driver
# is no card's
drivers=0
software=0
others=0
for list in "$root"/usr/share/vulkan/icd.d/*.json "$root"/etc/vulkan/icd.d/*.json "$root"/usr/local/share/vulkan/icd.d/*.json \
	"$root${XDG_DATA_HOME:-$HOME/.local/share}"/vulkan/icd.d/*.json
do
	[ -r "$list" ] || continue
	driver=$(tr -d '\n' < "$list" | sed -n 's/.*"library_path"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
	case $driver in
	"") continue ;;
	/*) if is_32 "$root$driver"; then found=1; else found=; fi ;;
	*/*) if is_32 "$(dirname "$list")/$driver"; then found=1; else found=; fi ;;
	*) found=$(find_32 "$driver") ;;
	esac
	if [ -z "$found" ]
	then
		others=$((others + 1))
	else
		case $driver in
		*lvp*) software=$((software + 1)) ;;
		*nvidia*) [ "$nvidia" ] && drivers=$((drivers + 1)) ;;
		*) drivers=$((drivers + 1)) ;;
		esac
	fi
done
if [ $drivers -gt 0 ]
then
	passed "A graphics card's driver is here in its 32-bit form."
else
	words="No graphics card's driver is here in its 32-bit form"
	[ $others -gt 0 ] && words="$words ($others in the 64-bit form alone)"
	if [ $software -gt 0 ]
	then
		failed "$words, only the one with which the processor draws, far too slowly to play."
	else
		failed "$words: the processor would draw the game, far too slowly to play."
	fi
	if [ "$nvidia" ]
	then
		version=$(sed -n 's/.*Kernel Module[^0-9]*\([0-9][0-9]*\)\..*/\1/p' "$root/proc/driver/nvidia/version" | head -n 1)
		gl=libnvidia-gl-$version:i386
		case " $kind " in *" ubuntu "*) ;; *) gl=nvidia-vulkan-icd:i386 ;; esac
		want "the 32-bit form of NVIDIA's driver" "$gl" libGLX_nvidia.so.0 lib32-nvidia-utils ""
		[ "$family" = suse ] && to_know "The card is NVIDIA's: its driver has a package of its own for 32-bit programs, of the same version as the driver."
	fi
	for card in ${mesa:-$([ "$nvidia" ] || echo any)}
	do
		case $card in
		intel) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-intel libvulkan_intel-32bit ;;
		radeon) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-radeon libvulkan_radeon-32bit ;;
		*) want "the 32-bit Mesa Vulkan drivers" mesa-vulkan-drivers:i386 mesa-vulkan-drivers.i686 lib32-vulkan-nouveau libvulkan_nouveau-32bit ;;
		esac
	done
fi
for node in "$root"/dev/dri/renderD*
do
	[ -e "$node" ] || continue
	if [ -r "$node" ] && [ -w "$node" ]
	then
		passed "Your account may use the graphics card."
	else
		failed "Your account may not use the graphics card: it is not in the group the card's device belongs to (render or video on most systems)."
	fi
	break
done

part "The sound"
if opens libpulse-simple.so.0
then
	passed "The sound library is here in its 32-bit form."
elif opens libasound.so.2
then
	passed "The sound card's library (ALSA) is here in its 32-bit form; the desktop's own is not, so the game may find the card taken by another program."
	want libpulse-simple.so.0 libpulse0:i386 pulseaudio-libs.i686 lib32-libpulse libpulse0-32bit
else
	failed "No sound library is here in its 32-bit form: the game runs without a sound."
	want libpulse-simple.so.0 libpulse0:i386 pulseaudio-libs.i686 lib32-libpulse libpulse0-32bit
fi

# the game's music is packed; the system's libavcodec unpacks it, any
# version from 58 to 63 (one system names 58's file by its second number too)
music=
half=
for number in 63 62 61 60 59 58 58.134
do
	if opens libavcodec.so.$number
	then
		music=$number
		break
	fi
	[ "$lacks" ] && half=$lacks
done
if [ "$music" ]
then
	passed "The music's decoder (libavcodec) is here in its 32-bit form."
else
	if [ "$half" ]
	then
		failed "The game's music will be silent: its decoder, the 32-bit libavcodec, is here, but not what it needs in turn: $half."
	else
		failed "The game's music will be silent: its decoder, libavcodec, is not here in its 32-bit form (any version from 58 to 63 does)."
	fi
	# one name a system does not know stops the whole command, so a name goes
	# into it only where it is known
	package=
	case $family in
	debian)
		# the number goes with the release: the system's own list has it, and
		# the public lists of these releases had
		number=$(apt-cache search --names-only '^libavcodec[0-9]+$' 2> /dev/null | sed -n 's/^libavcodec\(5[89]\|6[0-3]\) .*/\1/p' | sort -n | tail -n 1)
		[ "$number" ] || case " $release" in
		*" jammy "* | " ubuntu 22.04 "* | *" bullseye "* | " debian 11 "*) number=58 ;;
		*" bookworm "* | " debian 12 "*) number=59 ;;
		*" noble "* | " ubuntu 24.04 "*) number=60 ;;
		*" trixie "* | " debian 13 "*) number=61 ;;
		" ubuntu 26.04 "* | " ubuntu 26.10 "*) number=62 ;;
		esac
		[ "$number" ] && package=libavcodec$number:i386
		;;
	fedora) case $release in "fedora "*) package=libavcodec-free.i686 ;; esac ;;
	suse)
		case $release in
		"opensuse-tumbleweed "*) package=libavcodec62-32bit ;;
		"opensuse-leap 15.6 "*) package=libavcodec58_134-32bit ;;
		esac
		;;
	arch) to_know "The decoder's package on this system is lib32-ffmpeg, from the AUR; pacman alone does not find it." ;;
	"") package="libavcodec, version 58 to 63" ;;
	esac
	if [ "$package" ]
	then
		want "$package" "$package" "$package" "" "$package"
	elif [ "$family" != arch ]
	then
		to_know "This check does not know the decoder's package on this release: look for a 32-bit libavcodec in the system's list of packages."
	fi
fi

part "Gamepads"
pads=0
closed=0
if [ -r "$root/proc/bus/input/devices" ]
then
	for event in $(sed -n '/^H: Handlers=.*js[0-9]/s/.*\(event[0-9][0-9]*\).*/\1/p' "$root/proc/bus/input/devices")
	do
		pads=$((pads + 1))
		[ -r "$root/dev/input/$event" ] || closed=$((closed + 1))
	done
	if [ $closed -gt 0 ]
	then
		failed "$closed of $pads gamepads may not be read by your account. The package with the rules for gamepads mends that (steam-devices on most systems); plug the gamepad in again after it."
	elif [ $pads -gt 0 ]
	then
		passed "Gamepads that can be read: $pads."
	else
		to_know "No gamepad is plugged in. The keyboard and the mouse play the game too."
	fi
else
	not_checked "The system does not say which gamepads are plugged in."
fi

part "The folder for saves and settings"
# the runtime's own rule (port/runtime/paths.c, port_root_folder): in the
# user's home, or beside the program for a user with none
home=${HOME:-$(getent passwd "$(id -u)" 2> /dev/null | cut -d : -f 6)}
[ "$home" ] || home=$(dirname "$(readlink -f "${program:-$0}")")
case ${XDG_DATA_HOME:-} in
/*) folder=$XDG_DATA_HOME/halo2-port ;;
*) folder=$home/.local/share/halo2-port ;;
esac
folder=${HALO2_PORT_ROOT:-$folder}
# the player's copy of the game, as play.sh wrote it down
[ -z "$data" ] && [ -r "$folder/data-folder.txt" ] && data=$(cat "$folder/data-folder.txt")
nearest=$folder
while [ ! -d "$nearest" ] && [ "$nearest" != / ] && [ "$nearest" != . ]
do
	nearest=$(dirname "$nearest")
done
if [ -w "$nearest" ]
then
	passed "The folder can be written to."
else
	failed "The folder cannot be written to: the game can keep no profile and no saved game."
fi
room=$(df -Pk "$nearest" 2> /dev/null | awk 'NR == 2 { print int($4 / 1024) }')
if [ -z "$room" ]
then
	not_checked "The system does not say how much room the folder's disk has."
elif [ "$room" -lt 1700 ]
then
	# what earlier games left there is room the game has already
	kept=$(du -skx "$folder" 2> /dev/null | awk '{ print int($1 / 1024) }')
	if [ $((room + ${kept:-0})) -lt 1700 ]
	then
		failed "The folder's disk has $room MB free. The game keeps copies of its maps there, up to 1500 MB, and says that the disc is dirty or damaged when the disk is full. Make room first."
	else
		passed "The folder's disk has $room MB free beside the copies of the maps that are there."
	fi
else
	passed "The folder's disk has room for the game's copies of its maps ($room MB free)."
fi
for name in log.txt log-before.txt
do
	[ -r "$folder/$name" ] || continue
	fault=$(sed -n 's/^port runtime: the game crashed: \([a-z ]* (signal [0-9]*)\).*/\1/p' "$folder/$name" | head -n 1)
	when="The last game"
	[ $name = log-before.txt ] && when="The game before the last"
	[ "$fault" ] && to_know "$when started with no terminal ended in a crash: $fault. Its lines are in $name, in the folder for saves."
done

if [ "$program" ]
then
	part "The game's program"
	if [ ! -r "$program" ]
	then
		failed "The game's program could not be opened."
	elif [ ! -x "$program" ] && case $(ls -ld "$program") in -??x*) ;; *) false ;; esac
	then
		failed "This folder is on a disk that runs no programs (a USB stick, a disk shared with Windows or a system folder is often set up so). Move the whole folder into your home folder and start it there."
	elif [ ! -x "$program" ]
	then
		failed "The game's program is not marked as one: some ways of unpacking lose the mark. In the file manager: its properties, \"executable as a program\"; in a terminal: chmod +x and its name."
	elif [ -z "$runs" ]
	then
		failed "The game's program does not start here: no 32-bit program does."
	else
		# its look at the player's data, which ends before the game begins
		words=$(HALO2_PORT_DATA_CHECK=1 HALO2_PORT_DRIVE_D="$data" timeout 60 "$program" 2>&1 < /dev/null)
		status=$?
		case $status in
		0 | 1)
			passed "The game's program starts here."
			if [ -z "$data" ]
			then
				:
			elif [ $status = 0 ]
			then
				passed "The folder of your copy of the game's files is in order."
			else
				failed "Something is wrong with the folder of your copy of the game's files. Its words, with the folder's name, are on the screen when you start the game's program in a terminal with HALO2_PORT_DATA_CHECK=1 and HALO2_PORT_DRIVE_D set to the folder."
			fi
			;;
		2) failed "The game's program starts and cannot have the memory it needs at its fixed places. A program that adds itself to every other one takes them (an overlay, LD_PRELOAD): start the game without it." ;;
		*)
			lacks=$(printf '%s\n' "$words" | sed -n 's/.*error while loading shared libraries: \([A-Za-z0-9_.+-]*\):.*/\1/p' | head -n 1)
			failed "The game's program does not start here (status $status${lacks:+: the library $lacks is not here in its 32-bit form})."
			;;
		esac
	fi
fi

# the game's executable: the port reads the first level's own data in it, so
# without it the menus work and a level does not begin. (A folder with no maps
# folder is the wrong one, and the program has said so)
maps=
executable=
for name in "$data"/[Mm][Aa][Pp][Ss] "$data"/[Dd][Ee][Ff][Aa][Uu][Ll][Tt].[Xx][Bb][Ee]
do
	[ -d "$name" ] && maps=$name
	[ -f "$name" ] && executable=$name
done
if [ "$data" ] && [ "$maps" ] && [ -z "${HALO2_PORT_XBE:-}" ]
then
	if [ "$executable" ]
	then
		passed "Your copy of the game's executable is beside the maps folder, for the first level."
	else
		failed "Your copy of the game's executable (default.xbe) is not beside the maps folder. The menus work without it, and the game stops as a level or a match begins: copy it there. The game's files must be the console's, not another edition's."
	fi
fi

# ---- what to do ----

put ""
if [ $failures = 0 ]
then
	put "All passed."
else
	put "What did not pass: $failures."
fi
if [ "$packages" ]
then
	put ""
	case $family in
	debian)
		put "What is missing, in a terminal:"
		put "    sudo dpkg --add-architecture i386"
		put "    sudo apt update"
		put "    sudo apt install $packages"
		;;
	fedora)
		if [ -e "$root/run/ostree-booted" ]
		then
			put "What is missing, in a terminal. Restart the PC after it:"
			put "    sudo rpm-ostree install $packages"
		else
			put "What is missing, in a terminal (a library's file name alone names its 32-bit package):"
			put "    sudo dnf install $packages"
		fi
		;;
	arch)
		put "What is missing, in a terminal, once the multilib part of /etc/pacman.conf is on:"
		put "    sudo pacman -Syu $packages"
		;;
	suse)
		put "What is missing, in a terminal:"
		put "    sudo zypper install $packages"
		;;
	*)
		put "What is missing: the 32-bit (i386 or i686) packages of your system for"
		put "    $packages"
		;;
	esac
fi

printf '%s' "$report"
here=$(dirname "$0")
if ! printf '%s' "$report" 2> /dev/null > "$here/pc-check.txt"
then
	here=$nearest
	printf '%s' "$report" 2> /dev/null > "$here/pc-check.txt" || here=
fi
[ "$here" ] && printf '\nThe same words are in %s: that is the file to send.\n' "$here/pc-check.txt"

# started with no terminal: a message window. (Older desktops collect every
# program's words in one file, which nobody reads)
read_by_somebody=
{ [ -t 1 ] || [ -p /dev/stdout ] || [ -f /dev/stdout ]; } && read_by_somebody=1
case $(readlink "/proc/$$/fd/1") in
*/.xsession-errors*) read_by_somebody= ;;
esac
if [ -z "$read_by_somebody" ] && [ "$DISPLAY$WAYLAND_DISPLAY" ]
then
	if command -v zenity > /dev/null
	then
		printf '%s' "$report" | zenity --text-info --title "Halo 2 (native port)" --width 860 --height 640 > /dev/null 2>&1
	elif command -v kdialog > /dev/null && [ "$here" ]
	then
		kdialog --title "Halo 2 (native port)" --textbox "$here/pc-check.txt" 860 640 > /dev/null 2>&1
	elif command -v xmessage > /dev/null
	then
		xmessage -center "$report" > /dev/null 2>&1
	fi
fi
[ $failures = 0 ]
