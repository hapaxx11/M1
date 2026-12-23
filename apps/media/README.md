# M1 media apps

`music_player.m1app` plays Flipper Music Format (`.fmf`) files from
`0:/Music/`. It is built as a relocatable external app and packaged in
`m1-assets.zip` under `apps/Media/`.

Install the archive and choose **Apps → Media → Music Player**. Select a file,
use BACK to stop playback, and BACK again to leave the file browser.

The app uses the firmware's file browser and buzzer through the external-app
SDK. On-device file selection, playback, stop, and exit/re-entry are covered by
`external-game-apps` when the app is installed.
