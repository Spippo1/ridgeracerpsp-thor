#!/bin/sh
# release/publish.sh: build the downloads (build.sh) and publish them on the repository's Releases page as vVERSION
# (release/VERSION).
#
# The release is tagged at HEAD as it is when this starts, which must already be on GitHub. Running it
# again at the same version replaces that release's files.
#
# Usage: release/publish.sh [--dry-run] [--no-build]
#   --dry-run   the notes and the files, nothing published
#   --no-build  publish what is in build/release/dist, which must have been built from HEAD
#               (build.sh writes the commit to dist/REV): for files checked before the release
# It needs the Android key (android_key.sh, once), and Xcode signed in to the team's account, which notarizes the Mac's app.
set -e
cd "$(dirname "$0")/.."
DRY=0 BUILD=1
for a in "$@"; do
    case $a in
        --dry-run) DRY=1 ;;
        --no-build) BUILD=0 ;;
        *) echo "publish: unknown argument $a" >&2; exit 2 ;;
    esac
done
VERSION=$(cat release/VERSION)
TAG=v$VERSION
DIST=build/release/dist
NAME=RidgeRacer-$VERSION
set -- "$DIST/$NAME-macOS.zip" "$DIST/$NAME-Windows.zip" "$DIST/$NAME-Linux-x86_64.tar.gz" "$DIST/$NAME-Linux-arm64.tar.gz" \
    "$DIST/$NAME-iOS.ipa" "$DIST/$NAME-Android.apk"

if [ $DRY = 0 ] && [ -n "$(git status --porcelain -- release native)" ]; then
    echo "publish: release/ or native/ has uncommitted changes; commit them first" >&2
    exit 1
fi
REV=$(git rev-parse HEAD)          # the commit checked here is the one tagged, whatever lands meanwhile
if [ $DRY = 0 ]; then
    git fetch -q origin
    git merge-base --is-ancestor "$REV" origin/main || { echo "publish: HEAD is not on origin/main; push it first" >&2; exit 1; }
fi
if [ $BUILD = 1 ] && [ $DRY = 0 ]; then
    CLEAN=1 NOTARIZE=1 REV=$REV VERSION=$VERSION release/build.sh
fi
if [ $DRY = 0 ]; then
    [ "$(cat $DIST/REV 2>/dev/null)" = "$REV" ] || { echo "publish: the files in $DIST are not built from HEAD ($REV); build them first" >&2; exit 1; }
    [ ! -f $DIST/NOT-READY ] || { echo "publish: not to be published:" >&2; cat $DIST/NOT-READY >&2; exit 1; }
    for f in "$@"; do [ -f "$f" ] || { echo "publish: no $f" >&2; exit 1; }; done
fi

NOTES=$(mktemp)
trap 'rm -f "$NOTES"' EXIT
cat > "$NOTES" <<EOF
The native game of **Ridge Racer** (PSP, 2005): the decompilation's C, compiled for your device, with nothing emulated.

### New in $VERSION
- **Menus laid out for large screens.** On a monitor or a TV they no longer fill the picture with a few large words: titles in the corners, the list at the left edge, the car or course in the middle with its figures below. The pause menu, dialogs and network screens follow. Small windows are as they were.
- **The race's display on phones** has room between its upper and lower halves, and its lower pieces stand at the bottom edge. The speedometer stays in the lower right corner, wherever you steer.
- **Phones and tablets** show the game in landscape only.
- **The loading screen** names the course, the class and the car.
- **Fixed:** the game could stop on a grey screen right after it was started, most of all in full screen.
- **Fixed:** "Get ready to race" was cut off, because the race loads so quickly. It is now heard to its end.
- **Fixed:** Escape opens the pause menu and it stays open.

### The first start
It asks for an image of your own disc, checks it by MD5 and makes the game's data from it. That takes a few minutes and about 2.7 GB, and is done once: after that you can archive or remove the image, and new versions do not ask for it again. The game's data is copyrighted, so it is not included.

**Updating on Windows and Linux:** unpack a new version over the folder you have, or start the new one once before you delete the old folder, so that it can copy your saves and data.

### Download
- **macOS** (12 or later, Apple silicon and Intel): \`$NAME-macOS.zip\`. Unzip it, move Ridge Racer to Applications and open it. It is signed and notarized.
- **Windows** (10 or later, 64-bit, Direct3D 12 or 11): \`$NAME-Windows.zip\`. Unzip all of it and open \`Ridge Racer.exe\`. It is not signed: if SmartScreen stops it, choose More info, then Run anyway.
- **Linux** (Vulkan 1.1; GTK 3 for the first start): \`$NAME-Linux-x86_64.tar.gz\` for PCs and the Steam Deck (glibc 2.31 or later), \`$NAME-Linux-arm64.tar.gz\` for 64-bit ARM (glibc 2.35 or later). Unpack it and open \`Ridge Racer\` in the folder. Add to Applications, at the end of the setup, puts it in your desktop's menu, where Steam's Add a Non-Steam Game finds it.
- **Android** (10 or later, with Vulkan 1.1): \`$NAME-Android.apk\`, one file for ARM (64-bit) and x86-64 devices. Copy it and the disc image to the device and open it there.
- **iPhone and iPad** (iOS 16 or later): \`$NAME-iOS.ipa\`. It is unsigned: sign and install it with a tool such as AltStore or Sideloadly and your own Apple ID, and put the disc image in Files. With a free Apple ID it has to be signed again every 7 days, which the tool does; the game's data and your saves stay as long as you use the same Apple ID and do not delete the app.

### If you have a game made by the Builder
- **Mac, Windows, Linux:** your saves are copied into the game's folder. The \`rrdata.bin\` beside a Builder-made game on Windows and Linux is not used any more and can be deleted.
- **Android:** a game from the Builder was signed with a key of your own, so this one cannot be installed over it. Uninstall the old one first. **That deletes its saves.** From 1.06 on, updates install over the game and keep them.
- **iPhone and iPad:** signed with the same Apple ID and bundle identifier it installs over the old one and keeps the saves.

### What it needs
| Your disc image | MD5 |
|---|---|
| Ridge Racer (USA) (En,Fr,De,Es,It), ULUS-10001, a plain \`.iso\` | \`ef89c58442f1c17ca3d060f0077d67b0\` |

Another dump of the same disc is taken too when all that the game uses of it is the same. A compressed image (.cso, .chd) has to be expanded first. The European and Japanese discs are not supported.

### Where your saves are
- **Windows, Linux:** the folder \`saves\` beside the game.
- **Mac:** \`Ridge Racer Data/saves\` beside the app.
- **Phones and tablets:** in the app.

**Deleting the game's folder (on a Mac, \`Ridge Racer Data\`; on a phone, the app) deletes your saves.**

### The game
- 60 steps a second exactly, and pictures at your display's own rate, blended between the steps.
- Any window and any shape, at the window's own pixels; a wider window sees more of the course.
- The menus' lettering drawn anew in high resolution, in all five languages.
- The original movies, bit for bit; music, voices and sounds converted without loss.
- Network battle: races for two to four players on one local network, Mac, Windows, Linux, iPhone, iPad and Android together. Everybody needs this same version.
- iPhones, iPads and Android phones near each other can race without a network: Apple's devices by direct Wi-Fi with each other, Android phones by Wi-Fi Direct, and any mix of them by Bluetooth, without pairing. When the Wi-Fi drops in a race, they go on over Bluetooth.
- The race's display fits the screen. Small windows show it as large as the PSP did; on phones it is a little smaller, and on a larger screen it takes up less of the picture. The speedometer keeps clear of the lap times.
- The other cars are drawn in full detail at any distance, in the mirror and in replays too.
- Hits, landings, drifts, nitro, rough ground and the start's wheel spin are felt in the controller, or in the phone when it is played by touch. The pause menu turns it off.
- Keyboard and game controllers; touch controls on phones and tablets, held sideways.
- A pause menu over anything (Escape, both sticks pressed in, or three fingers): change every control, full screen, a frame counter, restart or quit the race, back to the title.

Source: [native/](https://github.com/jeff-strutb/ridgeracerpsp/tree/$REV/native), [release/](https://github.com/jeff-strutb/ridgeracerpsp/tree/$REV/release). The game contains FFmpeg's ATRAC3plus decoder, under the LGPL 2.1; its notice is in each download and in [release/LICENSES.txt](https://github.com/jeff-strutb/ridgeracerpsp/blob/$REV/release/LICENSES.txt).
EOF

if [ $DRY = 1 ]; then
    cat "$NOTES"
    ls -la "$@" || true
    [ ! -f $DIST/NOT-READY ] || { echo "not to be published yet:"; cat $DIST/NOT-READY; }
    exit 0
fi
if gh release view "$TAG" >/dev/null 2>&1; then
    # the same version again: its tag moves to the source these files are from
    git tag -f "$TAG" "$REV" >/dev/null
    git push -q -f origin "refs/tags/$TAG"
    gh release upload "$TAG" "$@" --clobber
    gh release edit "$TAG" --notes-file "$NOTES"
else
    gh release create "$TAG" "$@" --target "$REV" --title "Ridge Racer $VERSION" --notes-file "$NOTES"
fi
gh release view "$TAG" --json url -q .url
