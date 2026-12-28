#!/bin/sh
# readme.sh windows|linux: the README.txt of that download, to stdout (build.sh)
case $1 in
    windows) PROGRAM='Ridge Racer.exe' NEEDS='It needs Windows 10 or later, 64-bit, and a graphics card with Direct3D 12 or 11.'
        ALSO='A copy made by Ridge Racer Builder: this one takes its place. Its rrdata.bin, beside
the game, is not used any more and can be deleted.' ;;
    linux) PROGRAM='Ridge Racer' NEEDS='It needs a graphics driver with Vulkan 1.1 (a Steam Deck and most systems have it), and
GTK 3 for the first start.'
        ALSO='Add to Applications, at the end of the setup, puts the game in your desktop'"'"'s menu, where
Steam'"'"'s Add a Non-Steam Game finds it.

A copy made by Ridge Racer Builder: this one takes its place. Its rrdata.bin, beside
the game, is not used any more and can be deleted.' ;;
    *) echo "readme.sh: windows or linux" >&2; exit 2 ;;
esac
cat <<EOF
RIDGE RACER

$NEEDS

THE FIRST START

Open "$PROGRAM". It asks for an image (.iso) of your own disc of Ridge Racer for the USA
(ULUS-10001), checks it by MD5 and makes the game's data from it, in the folder "data"
beside this file. That takes a few minutes and about 2.7 GB.

The image is not needed after that: you can archive it or remove it. New versions do not
ask for it again.

YOUR SAVES

Saves and settings are in the folder "saves" beside this file. DELETING THIS FOLDER
DELETES THEM. Saves of an earlier version, which were in a folder of the system, are copied
here on the first start; the old ones stay where they are.

A NEW VERSION

Unpack it over this folder: saves and data stay. Or unpack it somewhere else and start it
once before you delete this folder: it copies the saves and the data from here.

If this folder cannot be written, the game keeps both in your own folder of the system
until it can.

$ALSO

THE CONTROLS

                    Controller                  Keyboard
  Steer             left stick or D-pad         arrows
  Gas               RT or A                     X
  Brake             LT or X                     S
  Nitrous           RB                          W
  View              LB                          Q
  Gears (manual)    B and Y                     Z and A
  Start             Menu                        Enter
  Pause menu        both sticks pressed in      Escape or F1
  Full screen                                   F11 or Alt+Enter

The pause menu shows every control, and changes them.

Licenses.txt has the notices of what others wrote in the game.
EOF
