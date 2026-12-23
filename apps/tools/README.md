# M1 tool apps

`hex_viewer.m1app` provides the SD-card hex/ASCII file viewer and is packaged
in `m1-assets.zip` under `apps/Tools/`.

Install the archive and choose **Apps → Tools → Hex Viewer**. Select a file,
then use UP/DOWN to scroll by row, LEFT/RIGHT to change page, OK to browse for
another file, and BACK to exit.

The app uses the firmware's file browser and FatFs implementation through the
external-app SDK. File selection, navigation, and exit/re-entry are covered by
`external-game-apps` when installed.
