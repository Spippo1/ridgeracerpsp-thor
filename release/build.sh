#!/bin/sh
# release/build.sh: build the downloads: the finished game for each system, with none of the disc's data in it. The
# player's disc image is asked for on the first start (native/setup). Runs on a Mac.
#
#   release/build.sh [macos] [windows] [linux] [ios] [android]      (none named: all)
#
#   build/release/dist/
#     RidgeRacer-VERSION-macOS.zip             Ridge Racer.app, universal, signed and notarized
#     RidgeRacer-VERSION-Windows.zip           a folder with Ridge Racer.exe, x64
#     RidgeRacer-VERSION-Linux-x86_64.tar.gz   a folder with the program
#     RidgeRacer-VERSION-Linux-arm64.tar.gz
#     RidgeRacer-VERSION-iOS.ipa               for iPhone and iPad, unsigned: the player signs it
#     RidgeRacer-VERSION-Android.apk           for 64-bit ARM and x86-64, signed with the key given
#     REV                                      the commit they are all from (empty: not all, or not from one)
#     NOT-READY                                why they are not to be published; not there when they are
#
# It is built from a commit laid out in build/release/tree, never from the files being worked on: what is released is
# what is committed. Every program is looked through before it is packaged: check_payload.py finds nothing of the disc
# in it, and check_starts.py nothing that starts another program.
#
#   env: REV        the commit (default HEAD); "work": the files being worked on, to try them
#        VERSION    default: the commit's release/VERSION
#        CLEAN=1    compile everything again, not only what changed since the last run
#        DISC, BOOT your disc image and its BOOT.BIN (default in references/ and orig/us/): to know where the game's tables
#                   are, the MD5 of every player's data, and for check_payload.py
#        MAC_IDENTITY     what signs the Mac's app (default: the Developer ID Application certificate, by its
#                         fingerprint); "-": nothing but the machine's own mark
#        NOTARIZE=1       the Mac's app is notarized, sent to Apple with the account Xcode is signed in to (Xcode, Settings,
#                         Accounts); without it it is not, and macOS stops the player
#        ANDROID_KEYSTORE, ANDROID_KEY_ALIAS, ANDROID_KEY_PASS   the key of the Android releases. Always the same one: an
#                         app is updated only by one with the same key. Default: the one release/android_key.sh made, its
#                         password from the keychain; without that a test key is used
#        AT_ONCE    systems built at the same time (default 3)
#        KEEP_DATA=1      leave the converted disc (1.9 GB) in build/release/made, for the next run
#        RR_TOOLCHAINS, ARM_SYSROOT, ANDROID_HOME, ANDROID_NDK_HOME   as native/tools/toolchains/env.sh
#
# Needs Xcode with the iOS SDK, CMake, Ninja, Python 3, the Android SDK and NDK with a JDK, mingw-w64, LLVM's lld, and the
# toolchains that native/tools/toolchains/env.sh names; FFmpeg's source is fetched once (atrac3p.sh, there).
set -e
WANT=" $* "
[ $# -gt 0 ] || WANT=" macos windows linux ios android "
for a in "$@"; do
    case $a in macos|windows|linux|ios|android) ;; *) echo "build.sh: macos, windows, linux, ios or android (got $a)" >&2; exit 2;; esac
done
want() { case $WANT in *" $1 "*) return 0;; *) return 1;; esac; }
cd "$(dirname "$0")/.."
ROOT=$PWD
B=$ROOT/build/release
DIST=$B/dist
TREE=$B/tree
LOG=$B/log
MADE=$B/made
MAC_IDENTITY=${MAC_IDENTITY:-E9985B2397FCF7554ACB8A8EC73B3F4F292C92B1}      # Developer ID Application: Strut B, LLC
file() { [ -f "$1" ] || { echo "build.sh: no file at $1 ($2)" >&2; exit 1; }; echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
DISC=$(file "${DISC:-references/Ridge Racer (USA) (En,Fr,De,Es,It).iso}" DISC)
BOOT=$(file "${BOOT:-orig/us/BOOT.BIN}" BOOT)
[ -n "$ANDROID_KEYSTORE" ] || [ ! -f "$HOME/ridgeracer-android.keystore" ] || ANDROID_KEYSTORE=$HOME/ridgeracer-android.keystore
if [ -n "$ANDROID_KEYSTORE" ]; then     # (native/android/build.sh has these names for it)
    RR_KEYSTORE=$(file "$ANDROID_KEYSTORE" ANDROID_KEYSTORE)
    RR_KEY_ALIAS=${ANDROID_KEY_ALIAS:-release}
    RR_KEY_PASS=${ANDROID_KEY_PASS:-$(security find-generic-password -a release -s "${ANDROID_KEY_ITEM:-ridgeracer-android-key}" -w)}
    export RR_KEYSTORE RR_KEY_ALIAS RR_KEY_PASS
fi
RR_BUILD_TOOLS=${RR_BUILD_TOOLS:-$ROOT/build/toolchains}
export RR_BUILD_TOOLS

# ---- the source ----------------------------------------------------------------------------------
[ -z "$CLEAN" ] || rm -rf "${B:?}/tree"
rm -rf "${B:?}/new" "${LOG:?}"
mkdir -p "$B/new" "$TREE" "$DIST" "$LOG"
if [ "$REV" = work ]; then
    git ls-files -co --exclude-standard | while IFS= read -r f; do [ ! -f "$f" ] || printf '%s\n' "$f"; done > "$B/files.txt"
    rsync -lp --files-from="$B/files.txt" "$ROOT/" "$B/new/"
else
    REV=$(git rev-parse "${REV:-HEAD}^{commit}")
    git archive "$REV" native release | tar -x -C "$B/new"
fi
rsync -rlp --checksum --delete --exclude /build "$B/new/" "$TREE/"      # (only what differs: the rest is not compiled again)
rm -rf "${B:?}/new"
cd "$TREE"
VERSION=${VERSION:-$(cat release/VERSION)}
case $VERSION in [0-9]*.[0-9]*) ;; *) echo "build.sh: VERSION is like 1.06 (got $VERSION)" >&2; exit 2;; esac
FRACTION=${VERSION#*.}
BUILD_NUMBER=$((${VERSION%%.*} * 1000 + 1$(printf '%s000' "$FRACTION" | cut -c1-3) - 1000))     # (1.06 is 1060)
export VERSION BUILD_NUMBER
NAME=RidgeRacer-$VERSION
echo "Ridge Racer $VERSION, from $REV"
. native/tools/toolchains/env.sh

# run LOG COMMAND...: all it says in a file
run() {
    name=$1; shift
    if ! "$@" > "$LOG/$name.log" 2>&1 < /dev/null; then
        { grep -E 'error|Error|undefined' "$LOG/$name.log" | head -20; tail -5 "$LOG/$name.log"; } >&2
        echo "build.sh: $name failed ($LOG/$name.log)" >&2
        return 1
    fi
    echo "done: $name"
}

# ---- what all of them share: where the game's tables are (no value of them), and what a player's data is -------------
tables() { (cd native && sh tools/layout32.sh include/rr/rr_types.h && python3 tools/liftdata.py "$BOOT" --tables "$MADE/tables"); }
identity() {
    native/tools/converter.sh "macos-$(uname -m)" "$MADE/tables" "$MADE/rrconvert" || return 1
    KEY=$(cat "$MADE/rrconvert" "$BOOT" | shasum -a 256)
    if [ -z "$CLEAN" ] && [ -f "$MADE/rrdata.bin" ] && [ "$(cat "$MADE/key" 2> /dev/null)" = "$KEY" ]; then
        return 0                        # (KEEP_DATA=1, and the converter is the same)
    fi
    rm -f "$MADE/key"
    "$MADE/rrconvert" --identity "$DISC" "$MADE/rrdata.bin" "$MADE/identity.new" && rm -f "$MADE/rrdata.bin.disc" &&
        echo "$KEY" > "$MADE/key"
}
mkdir -p "$MADE/tables"
run decoder native/tools/toolchains/atrac3p.sh
! want linux || run sdl3-arm64 native/tools/toolchains/sdl3-arm64.sh
run tables tables
run identity identity
cmp -s "$MADE/identity.new" "$MADE/identity.c" || cp "$MADE/identity.new" "$MADE/identity.c"

# ---- the game, for every system: AT_ONCE of them side by side, each in folders of its own ------------------------------
N=build/native
AT_ONCE=${AT_ONCE:-3}
CMAKE_BUILD_PARALLEL_LEVEL=$((($(sysctl -n hw.ncpu) + AT_ONCE - 1) / AT_ONCE))
export CMAKE_BUILD_PARALLEL_LEVEL
cross() {   # SYSTEM DECODER
    cmake -S native -B $N/release-$1 -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$TREE/native/tools/toolchains/$1.cmake" \
        "-DRR_TABLES_DIR=$MADE/tables" "-DRR_IDENTITY=$MADE/identity.c" "-DRR_DECODER_DIR=$RR_BUILD_TOOLS/atrac3plus/$2" \
        "-DRR_VERSION=$VERSION" && cmake --build $N/release-$1 --target ridgeracer
}
rm -f "$B"/failed
i=0
while [ $i -lt "$AT_ONCE" ]; do
    {   for a in macos android windows linux linux-arm64 ios; do echo $a; done | awk -v n="$AT_ONCE" -v i=$i 'NR % n == i' |
        while read -r s; do
            case $s in linux-arm64) want linux || continue ;; *) want $s || continue ;; esac
            case $s in
                macos) run macos native/package_app.sh --release "$MADE" ;;
                ios) run ios native/ios/build.sh --release "$MADE" ;;
                android) run android native/android/build.sh --release "$MADE" ;;
                windows) run windows cross windows windows ;;
                linux) run linux-x86_64 cross linux linux-x86_64 ;;
                linux-arm64) run linux-arm64 cross linux-arm64 linux-arm64 ;;
            esac || echo $s >> "$B/failed"
        done
    } &
    i=$((i + 1))
done
wait
[ ! -f "$B/failed" ] || exit 1

# ---- put together --------------------------------------------------------------------------------------
P=$B/packed                             # what goes into the downloads, in the open: what is looked through
rm -rf "${P:?}"
mkdir -p "$P"
WHY=                                    # why they are not to be published
why() { WHY="$WHY$1
"; echo "build.sh: $1" >&2; }
[ $# = 0 ] && [ "$REV" != work ] || why "not all of them, or not from a commit"

if want macos; then
    APP="$P/macos/Ridge Racer.app"
    mkdir -p "$P/macos"
    ditto "$N/release-macos/Ridge Racer.app" "$APP"
    if [ "$MAC_IDENTITY" = - ]; then
        why "the Mac's app is not signed (MAC_IDENTITY)"
    else
        codesign --force --sign "$MAC_IDENTITY" --options runtime --timestamp "$APP"
    fi
    codesign --verify --deep --strict "$APP"
fi
if want windows; then
    D="$P/windows/Ridge Racer"
    mkdir -p "$D"
    x86_64-w64-mingw32-strip -o "$D/Ridge Racer.exe" $N/release-windows/ridgeracer.exe
    BAD=$(x86_64-w64-mingw32-objdump -p "$D/Ridge Racer.exe" | sed -n 's/.*DLL Name: //p' | grep -iE '^(lib|SDL)' || true)
    [ -z "$BAD" ] || { echo "build.sh: the Windows program needs $BAD" >&2; exit 1; }
    sh release/readme.sh windows | sed 's/$/\r/' > "$D/README.txt"
    sed 's/$/\r/' release/LICENSES.txt > "$D/Licenses.txt"
fi
if want linux; then
    for ARCH in x86_64 arm64; do
        case $ARCH in x86_64) S=linux;; arm64) S=linux-arm64;; esac
        D="$P/linux-$ARCH/Ridge Racer"
        mkdir -p "$D"
        "$LLVM_BIN/llvm-strip" -o "$D/Ridge Racer" $N/release-$S/ridgeracer
        # SDL's messages name files of the toolchains' folder: that folder's name written over, as long as it was
        python3 - "$D/Ridge Racer" "$RR_TOOLCHAINS" "$ROOT" <<'EOF'
import sys
body = open(sys.argv[1], 'rb').read()
for name in sys.argv[2:]:
    body = body.replace(name.encode(), b'.' + b'/' * (len(name.encode()) - 1))
open(sys.argv[1], 'r+b').write(body)
EOF
        chmod 755 "$D/Ridge Racer"
        cp native/icon/linux.png "$D/icon.png"
        sh release/readme.sh linux > "$D/README.txt"
        cp release/LICENSES.txt "$D/Licenses.txt"
    done
fi
if want ios; then
    xcrun vtool -show-build $N/release-ios/ridgeracer | grep -q 'platform IOS$' ||
        { echo "build.sh: the iPhone game is not built for a device" >&2; exit 1; }
    mkdir -p "$P/ios/Payload"
    ditto "$N/release-ios/Ridge Racer.app" "$P/ios/Payload/Ridge Racer.app"
fi
if want android; then
    [ -n "$ANDROID_KEYSTORE" ] || why "the Android app is signed with a test key (release/android_key.sh makes the real one, once)"
    mkdir -p "$P/android"
    cp $N/release-android/ridgeracer.apk "$P/android/"
fi

# ---- looked through -------------------------------------------------------------------------------------
rm -f "$B"/failed
for d in "$P"/*; do
    n=$(basename "$d")
    { python3 release/check_payload.py "$DISC" "$BOOT" "$MADE/rrdata.bin" "$d" > "$LOG/check-$n.log" 2>&1 &&
          python3 release/check_starts.py "$LLVM_BIN" "$d" >> "$LOG/check-$n.log" 2>&1 || echo "$n" >> "$B/failed"
      sed "s/^/$n: /" "$LOG/check-$n.log"; } &
done
wait
[ ! -f "$B/failed" ] || { echo "build.sh: not packaged" >&2; exit 1; }
[ -n "$KEEP_DATA" ] || rm -f "$MADE/rrdata.bin"

# the Mac's app sent to Apple's notary service and fetched back with its ticket, into notary/done: as an archive Xcode
# would make, which it sends with the Apple account it is signed in to, so no password or key is kept for this
notarize() {
    W=$B/notary
    AR="$W/ridgeracer.xcarchive"
    rm -rf "${W:?}"
    mkdir -p "$AR/Products/Applications"
    ditto "$APP" "$AR/Products/Applications/Ridge Racer.app"
    TEAM=$(codesign -dvv "$APP" 2>&1 | sed -n 's/^TeamIdentifier=//p')
    HEAD='<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>'
    cat > "$AR/Info.plist" <<EOF
$HEAD
<key>ApplicationProperties</key><dict>
<key>ApplicationPath</key><string>Applications/Ridge Racer.app</string>
<key>CFBundleIdentifier</key><string>com.strutb.ridgeracer</string>
<key>CFBundleShortVersionString</key><string>$VERSION</string>
<key>CFBundleVersion</key><string>$VERSION</string>
<key>Team</key><string>$TEAM</string>
</dict>
<key>ArchiveVersion</key><integer>2</integer>
<key>CreationDate</key><date>$(date -u +%Y-%m-%dT%H:%M:%SZ)</date>
<key>Name</key><string>Ridge Racer</string>
<key>SchemeName</key><string>Ridge Racer</string>
</dict></plist>
EOF
    cat > "$W/options.plist" <<EOF
$HEAD
<key>method</key><string>developer-id</string>
<key>destination</key><string>upload</string>
<key>teamID</key><string>$TEAM</string>
<key>signingStyle</key><string>manual</string>
<key>signingCertificate</key><string>$MAC_IDENTITY</string>
</dict></plist>
EOF
    xcodebuild -exportArchive -archivePath "$AR" -exportOptionsPlist "$W/options.plist" -exportPath "$W/sent" || return 1
    for n in $(seq 1 60); do            # (usually a minute; it fails until Apple has answered)
        xcodebuild -exportNotarizedApp -archivePath "$AR" -exportPath "$W/done" && return 0
        sleep 10
    done
    return 1
}

# ---- the downloads ----------------------------------------------------------------------------------------
drop() { rm -f "${DIST:?}"/RidgeRacer-*-"$1"; }      # (an earlier version's)
if want macos; then
    drop macOS.zip
    Z=$DIST/$NAME-macOS.zip
    if [ -n "$NOTARIZE" ] && [ "$MAC_IDENTITY" != - ]; then
        notarize > "$LOG/notary.log" 2>&1 || { tail -30 "$LOG/notary.log" >&2; echo "build.sh: not notarized ($LOG/notary.log)" >&2; exit 1; }
        APP="$B/notary/done/Ridge Racer.app"
        codesign --verify --deep --strict "$APP"
        xcrun stapler validate -q "$APP"
        echo "notarized"
    else
        why "the Mac's app is not notarized (NOTARIZE=1)"
    fi
    ditto -c -k --keepParent "$APP" "$Z"
fi
if want windows; then
    drop Windows.zip
    (cd "$P/windows" && zip -qrX "$DIST/$NAME-Windows.zip" "Ridge Racer")
fi
if want linux; then
    for ARCH in x86_64 arm64; do
        drop Linux-$ARCH.tar.gz
        COPYFILE_DISABLE=1 tar --no-xattrs --uid 0 --gid 0 --uname root --gname root -czf "$DIST/$NAME-Linux-$ARCH.tar.gz" \
            -C "$P/linux-$ARCH" "Ridge Racer"
    done
fi
if want ios; then
    drop iOS.ipa
    (cd "$P/ios" && zip -qrX "$DIST/$NAME-iOS.ipa" Payload)
fi
if want android; then
    drop Android.apk
    cp "$P/android/ridgeracer.apk" "$DIST/$NAME-Android.apk"
fi
if [ $# = 0 ] && [ "$REV" != work ]; then echo "$REV" > "$DIST/REV"; else : > "$DIST/REV"; fi
if [ -n "$WHY" ]; then printf '%s' "$WHY" > "$DIST/NOT-READY"; else rm -f "$DIST/NOT-READY"; fi
ls -la "$DIST"
