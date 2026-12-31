#!/bin/sh
# converter.sh: rrconvert as a release has it: FFmpeg's decoder linked in, and the game's tables taken by recipe.
#
#   native/tools/converter.sh SYSTEM TABLES OUT
#
# SYSTEM: macos-arm64, macos-x86_64, windows, linux-x86_64 or linux-arm64. TABLES: what tools/liftdata.py --tables made.
# release/build.sh runs it on the disc to know the size and the MD5 of every player's data (rrconvert --identity).
set -e
cd "$(dirname "$0")/../.."
[ $# -eq 3 ] || { sed -n 's/^#   //p' "$0" >&2; exit 2; }
SYS=$1 TABLES=$2 OUT=$3
. native/tools/toolchains/env.sh
native/tools/toolchains/atrac3p.sh "$SYS"
D=${RR_BUILD_TOOLS:-$PWD/build/toolchains}/atrac3plus/$SYS
case $SYS in
    macos-*) set -- clang -arch "${SYS#macos-}" -mmacosx-version-min=12.0 ;;
    windows) set -- x86_64-w64-mingw32-gcc -static -D__USE_MINGW_ANSI_STDIO=1 ;;
    linux-x86_64) set -- "$LINUXCC" x86_64 -static-libgcc ;;
    linux-arm64) set -- "$LINUXCC" aarch64 -static-libgcc ;;
    *) echo "converter.sh: unknown system $SYS" >&2; exit 2 ;;
esac
LIBS="-lm -lpthread"
[ "$SYS" != windows ] || LIBS="$LIBS -lbcrypt"
# shellcheck disable=SC2046,SC2086
"$@" -std=gnu17 -O2 -Wall -Wno-unused-function -ffp-contract=off -fno-strict-aliasing -fsigned-char -DRR_TABLES_DATA=1 \
    -Inative/include -Inative/platform -Inative/convert -Inative/setup "-I$D/include" \
    $(ls native/convert/*.c | grep -v conv_at3.c) native/setup/at3.c native/platform/audio/flac.c "$TABLES/rr_recipe.c" \
    "$D/lib/libavcodec.a" "$D/lib/libavutil.a" $LIBS -o "$OUT"
