# AegisRT Recorder 1.2

Use the Xiaomi on its own to keep a visual field notebook. The app can read
English print, suggest one of six outdoor scene types, and keep the selected
image beside the result. Both models are bundled in the APK. The app requests
camera access and uses Android's picker for individual photos and videos.

- **Observe → Use camera view** captures the view currently on screen. **Choose
  photo** reads an existing local photograph. Either action saves one field note.
- **Observe → Choose video** opens a local video. Play, pause or drag the timeline.
  **Read this frame** saves the displayed still with its approximate clip position.
- **Start recording** records silent MP4 video. **Stop recording** or leaving the
  recorder finishes the clip. Under **Recordings**, choose a clip to review, share
  the video, save its MP4, or save the MP4 and timing log together as a ZIP.
- **Field notes → select a note → Share photo & text** opens Android's share sheet.
  Pick the destination yourself. **Save photo** also writes a JPEG you can attach to an existing conversation. To attach a whole recording in an existing chat,
  save its MP4 and choose it from Files in that chat. A video still can also be
  shared on its own. Notes remain on the phone until you choose to share them.

## Live viewing on a connected phone

Tap **Live viewing** before starting a recording. It opens the installed ChatGPT
app when you choose **Open ChatGPT**. Select a mobile Voice conversation that
offers **Share Screen**. With background conversations enabled, share just
AegisRT Recorder in the Android prompt if offered. Return to the recorder and tap
**Start recording**. Use Android’s sharing indicator to end the broadcast.
Ending a recording and ending screen sharing are separate actions.

Availability depends on the ChatGPT account, voice mode and Android version.
The phone's ChatGPT conversation receives the shared screen. This recorder has
no network permission and does not create a connection to a desktop chat.
The system sharing indicator shows whether a broadcast is active. Without a
connection, the same app can record, read photos, and save frames for later.
[ChatGPT Voice availability and screen-sharing controls](https://help.openai.com/en/articles/20001274-chatgpt-voice)

## On-device observations

The six outdoor categories are buildings, forest, glacier, mountain, sea and
street. The model can mistake one for another. A confident prediction is still an
estimate. Frames with readable text prioritize the transcription. The original
photo or selected frame accompanies each result so you can check it.

The package name and signer match Recorder 1.0. Version 1.2 upgrades that
companion in place. It runs on 64-bit ARM and x86-64 Android 8 or newer.

Android may kill a process before it can finish writing the MP4. On the next
launch the recorder labels an unclosed session as interrupted and excludes it
from completed exports.

## Build

Use a JDK, Android SDK platform 36 and Build Tools 36.0.0, OpenSSL, zip and
flock. Run `bash build.sh` to build and sign a local APK. An optional argument
sets the output APK path. Use the same private signing directory as the installed release for an upgrade.
`RECORDER_SIGNING_DIR` selects that directory. The default is
`~/.local/share/aegisrt-recorder/signing` when XDG_DATA_HOME is unset.

## Check a recording

Extract the exported ZIP locally and run
`python3 check_sync.py /path/to/aegisrt-SESSION.mp4` with ffprobe installed.
Keep the matching JSONL beside the MP4. The checker compares decoded playback
duration with the independently logged interval between recorder start and the
stop request. It checks session identity, closure, monotonic timestamps and
readable video frames. The default tolerance is 250 ms. Individual scene events
need a separate visible timing reference to establish absolute alignment.

## Bundled scene classifier

The Android ONNX Runtime 1.23.2 JAR and native libraries came from the publisher’s
Android AAR. The scene model uses the original ONNX graph and weights packed into
one file for offline loading. The APK includes third-party notices under
assets/notices and assets/licenses. See ocr/README.md for the text reader.
[Scene model and training information](https://huggingface.co/TheSon2202/SceneViT-Nano-P8-64/tree/ee11afba6d885d81fc4db21f76aeed536403e236) · [Android runtime distribution](https://repo.maven.apache.org/maven2/com/microsoft/onnxruntime/onnxruntime-android/1.23.2/)
