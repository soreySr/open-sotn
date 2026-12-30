# Requiem on iPhone and iPad

Requiem builds as an iOS app from the same CMake project. SDL3 is fetched and
built for iOS automatically (the Mac's Homebrew SDL3 is only for the Mac).

## Make the Xcode project

```bash
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 -DREQUIEM_IOS_TEAM=<your team id>
```

`REQUIEM_IOS_TEAM` is optional: you can also choose your team in Xcode under the
`requiem` target's Signing & Capabilities. A free Apple ID ("Personal Team")
works for running on your own phone. If the bundle id `local.requiem.engine`
is taken, pass `-DREQUIEM_IOS_BUNDLE_ID=com.yourname.requiem`.

Then open `build-ios/Requiem.xcodeproj`, pick the `requiem` scheme and your
iPhone, and press Run. The first time, the phone asks you to trust the
developer: Settings > General > VPN & Device Management.

Run uses the Debug configuration. The game's core is optimised in it all the
same (`REQUIEM_FAST_DEBUG`, on by default): unoptimised, drawing takes about six
times as long and a phone can't always keep up. If the game still slows down,
switch on "Debug Info" in the pause menu's System page and send a picture of the
yellow lines: the second one names the last late picture and what took its time.

## The app's icon

`platform/sdl3/ios/Assets.xcassets` holds one 1024 x 1024 picture, from which iOS
makes every size. It is our own art, drawn by `tools/app_icon.py`: change the drawing
there and run it again, rather than editing the picture.

An Xcode project made before the icon was added needs CMake once more, in the same
folder (it remembers your team and bundle id):

```bash
cmake build-ios
```

If the phone goes on showing the old icon, restart it. Don't delete the app for that:
its saves and the imported disc go with it.

## Give it your disc

The app reads the disc image through the system's file picker, so the files
can be anywhere the Files app reaches (On My iPhone, iCloud Drive, a USB
drive):

1. Put your disc's `.cue` and `.bin` files on the phone. From a Mac, select
   the phone in Finder, open Files, and drop them on Requiem; or use AirDrop
   or iCloud Drive.
2. Start Requiem and tap the import screen. In the picker, tap Select and
   choose the `.cue` together with all of its `.bin` files, then Open. The
   app copies them into its own temporary folder (on the same drive this is
   a quick clone, not a second copy), checks it's the right disc and imports
   it, as on the Mac. The copies are removed when the import ends.

If only the `.cue` is chosen, the app can still find its `.bin` files when
they sit in Requiem's own folder; anywhere else it asks you to pick them too.

Once imported you can delete the `.cue` and `.bin` from the phone to save
space; the imported cache is kept in the app's own data.

## Controls

On-screen controls appear whenever no gamepad is connected:

- Left: the cross pad (8 directions; slide your thumb between them).
- Right: Jump (bottom), Attack (left), Backdash (top) and the second hand
  (right), in a diamond like a PlayStation pad.
- Above them: Mist on the left, Wolf and Bat on the right.
- Bottom middle: MAP and START.

A connected gamepad (MFi, Xbox, PlayStation) hides them and works as on the
Mac.

## Foldable iPhones

On a foldable held part way open, like a little laptop, the picture goes on
the upper half and the controls on the lower half, clear of the fold. Fully
open or closed it uses the normal layout for the screen's shape: the picture
in the middle with the controls on each side when wide, or the picture on top
and the controls under it when tall.

## On a television or monitor

Join a display by cable, or by AirPlay from Control Center (Screen Mirroring).
The game fills it, in its own shape and size, and the phone or iPad shows only
the touch controls. A gamepad works as usual. Unplug it or stop mirroring and
the picture is back on the phone; nothing is lost.

With "fit to screen" (the options' own setting) the room is as wide as the
display. The other two shapes are kept, as large as they go. While a disc is
being imported, both screens show it: the file picker is on the phone.

An iPad that uses the display as a second desktop (Stage Manager) isn't
mirroring: there the app's own window can be moved to the display instead.

If the display only repeats the phone, switch on Debug Info: a third yellow line
says "SECOND SCREEN" with its size, or why it isn't used. No such line means iOS
hasn't given the app the display.

## Trying it on a computer

`requiem --touch` shows the touch controls on the Mac, with the mouse acting as
one finger.
