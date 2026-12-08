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

## Give it your disc

The app can't browse your Mac, so it reads the disc image from its own
folder:

1. Copy your disc's `.cue` and `.bin` files to the phone, into Requiem's
   folder. In Finder, select the phone, open Files, and drop them on Requiem.
   Or on the phone, use the Files app: On My iPhone > Requiem.
2. Start Requiem and choose to import. It uses the first `.cue` it finds
   there, checks it's the right disc and imports it, as on the Mac.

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

## Trying it on a computer

`requiem --touch` shows the touch controls on the Mac, with the mouse acting as
one finger.
