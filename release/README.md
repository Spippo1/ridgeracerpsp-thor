# The downloads

What is on the repository's Releases page: the finished game for each system, with none of the disc's data in it. The
first time it is started it asks for an image of the player's own disc, and makes its data from it. No program is made or
changed on the player's machine, and the game starts no other program.

| download | for |
|---|---|
| `…-macOS.zip` | `Ridge Racer.app`, Apple silicon and Intel, macOS 12 or later; signed with a Developer ID and notarized |
| `…-Windows.zip` | a folder with `Ridge Racer.exe`, x64, Windows 10 or later |
| `…-Linux-x86_64.tar.gz` | a folder with the program, glibc 2.31 or later, and the Steam Deck |
| `…-Linux-arm64.tar.gz` | the same for 64-bit ARM, glibc 2.35 or later |
| `…-iOS.ipa` | iPhone and iPad, iOS 16 or later; unsigned, for the player to sign |
| `…-Android.apk` | 64-bit ARM and x86-64 in one, Android 10 or later with Vulkan 1.1 |

## The first start

1. The disc image. The MD5 expected (Redump's *Ridge Racer (USA) (En,Fr,De,Es,It)*, ULUS-10001,
   `ef89c58442f1c17ca3d060f0077d67b0`) is shown beside the file's own. Another dump of the same disc is taken with a remark,
   when all that the game uses of it is the same; anything else is refused with the reason: another region, changed data, a
   compressed image, an archive.
2. The data is made, with progress, in a few minutes: 1.9 GB, and 0.7 GB kept of the disc.
3. It says that the image can be archived or removed, and Play starts the game.

Every later start only looks whether the data is there. A new version that wants it in another form makes it again
from what is kept, and asks for nothing. So does a start that finds it damaged.

| | the data | saves and settings |
|---|---|---|
| Windows, Linux | `data` beside the game | `saves` beside the game |
| macOS | `Ridge Racer Data/data` beside the app | `Ridge Racer Data/saves` beside the app |
| iPhone, iPad, Android | in the app's own storage, not in backups | in the app's own storage |

On the Mac they are beside the app and not in it: an update replaces the app with all that is in it, and a file written
into it breaks its signature.

- **A new version** unpacked over the old one, or an app put in place of the old one, finds both where they are. In another
  place it copies them from the copy played last, the first time it starts, if that is still there. Where that is stands in two
  notes in the player's own folder of the system (`%APPDATA%`, `~/.local/share`, `~/Library/Application Support`), which holds
  nothing else.
- **Saves from up to 1.05**, which were in that folder, are copied the first time, and stay there as they are.
- **Deleting the game's folder deletes the saves.**
- Where the game's folder cannot be written, saves and data are in the player's own folder of the system until it can.

`data` holds `rrdata.bin` (the data as the game reads it), `disc.bin` (the files it is made from, as they are on the disc) and
`setup.txt`, which is written last: without it the folder is not whole. It is made as `data.new` and renamed. The conversion
gives the same bytes on every system, so the game knows the MD5 its data must have (`rrconvert --identity`).

How it works: `native/setup/setup.h`, `native/platform/host/desktop/savedir.c`; the screens are `native/platform/host/*/setup_*`.

## Making them

| path | what |
|---|---|
| `VERSION` | the version of the game |
| `build.sh` | builds the downloads into `build/release/dist/` |
| `android_key.sh` | makes the key of the Android releases, once |
| `publish.sh` | builds and publishes them as a GitHub release |
| `check_payload.py` | proves that they hold none of the disc's data |
| `check_starts.py` | proves that nothing in them can start another program |
| `readme.sh` | the README.txt of the Windows and Linux downloads |
| `LICENSES.txt` | the notices of FFmpeg's decoder and SDL 3, in every download |

```sh
release/build.sh                 # all, from HEAD; or name some: macos windows linux ios android
release/publish.sh --dry-run     # the release notes and the files, nothing published
release/publish.sh               # tag vVERSION at HEAD (already pushed) and publish
```

It runs on a Mac, and builds from a commit (`REV`, default HEAD) and not from the files being worked on (`REV=work`
tries those). The head of `build.sh` says what it needs, your own disc image and its `BOOT.BIN` among it.

Two things are asked of whoever publishes:
- **Notarization.** Xcode signed in to the team's account (Settings, Accounts), and `NOTARIZE=1`, which `publish.sh` sets by
  itself. `build.sh` sends the app through Xcode, so no password is kept for it.
- **The Android key.** Once: `release/android_key.sh`, which asks for a password, makes `~/ridgeracer-android.keystore` and
  keeps the password in the keychain. Keep a copy of both somewhere else: an app is updated only by one with the same key.
  Neither belongs in the repository. (Another key: `ANDROID_KEYSTORE`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASS`.)

Without them the files are made all the same, `dist/NOT-READY` says what is missing, and `publish.sh` does not publish them.

## Without a hand on it

`--disc FILE` names the image beforehand, and `--go` sets up without a window and goes on to play. `RR_DATADIR` is another
place for the data, `RR_SAVEDIR` for the saves and `RR_HOMEDIR` for what is kept in the player's own folder of the system.
`RR_SNAPSHOT=1` makes the first start's window go on by itself with a good image; on the Mac a folder's name there gets a
picture of each page.
