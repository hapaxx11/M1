# M1 media apps

`music_player.m1app` plays Flipper Music Format (`.fmf`) and Standard MIDI File
(`.mid` / `.midi`) songs from `0:/Music/`. It is built as a relocatable external
app and packaged in the release asset archives under `apps/Media/`.

Install the archive and choose **Apps → Media → Music Player**. Select a file,
use BACK to stop playback, and BACK again to leave the file browser. For MIDI
files, OK pauses/resumes and LEFT/RIGHT transpose playback by up to three
octaves. The display shows the current note, octave offset, elapsed time, and
progress.

MIDI type 0 and 1 files support running status, multiple tracks, SysEx/meta
messages, and tempo changes. Playback is monophonic through the buzzer;
percussion-channel notes are skipped. Files are limited to 64 KiB and 4,096
retained tempo/note events. The worst-case combined file/event allocation is
128 KiB. Malformed or larger files are rejected.

The app uses the firmware's file browser and buzzer through the external-app
SDK. `external-game-apps` covers launch/exit, and `music-player-midi` covers
synthetic MIDI selection, transport controls, stop, exit, and fixture cleanup.
