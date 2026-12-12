# AegisRT · OpenBot handover

**4 December 2026 · Recorder, saved-frame review and QNX**

Open the existing AegisRT project on Arch at `/home/protocolx/Projects/aegisrt`. The Android recorder source lives in `mobile/recorder/`. This checkpoint follows the older QNX project handoff and its v2 Word document alongside that project. The immediate work is checking recorded footage on the Xiaomi and understanding what detail survives recording.

The similarly named Python folder in the OpenBot agent workspace is a separate project. Start with the QNX checkout above. This handover is intended for the existing AegisRT OpenBot conversation.

## What is on the Xiaomi

The Xiaomi 12T runs Android 15. The installed **AegisRT Recorder 1.2** (`com.aegisrt.recorder`, version code 3) matched the signed release byte for byte. The original **AegisRT 1.0** (`com.aegisrt`) is also installed. Its green sight belongs to the original app. Recorder opens its own camera and reviews local clips and photos. Its saved-frame reader can read English print and suggest one of six broad outdoor scene types. Its camera preview has no adaptive object grid.

## Try these two offline examples

- [Desk grid preview](object-playback.html). Open it in a browser, select **Play**, or add and remove paper clips. Each main square stays clear with zero or one visible prop, splits into 2 × 2 with two, 4 × 4 with three to five and 8 × 8 with six or more. The grid thins when the eraser goes behind the index card. Browser checks covered zero through seven props, including on a narrow screen. The moving props and their visibility are scripted.
- [Trail sign review clip](trail-sign-review.mp4). In Recorder choose **Observe → Choose video**, pause at 1.5, 4.5 or 7.5 seconds, then tap **Read this frame**. The three shots show the same printed sign at different sizes. It is a synthetic clip with no assigned real-world distance. Recorder prefers 1280 × 720 when that size is available. Phone camera legibility at distance still needs a real recording.

In the finished 1280 × 720 clip, the desktop text reader used Recorder’s bundled English data and read **RIVER WALK** at 1.5 s and 4.5 s. At 7.5 s it returned no text. The letters in those frames were approximately 72, 43 and 4 pixels tall. This measures one illustrated sign.

The desk grid was copied to the Xiaomi at `Download/AegisRT-Desk-Grid-Preview.html` and its checksum was verified. The Xiaomi disconnected before the trail-sign clip could be copied. The MP4 is included in this handover for transfer when the phone reconnects.

## Recording and QNX evidence

| Check | Recorded result |
| --- | --- |
| Xiaomi install | Verified package, version, signing certificate and installed bytes. [Device and sync evidence](xiaomi-1.2-install-and-sync.json) |
| Recording interrupted by Home | Emulator clip duration differed from the logged capture window by 78 ms. Manual stop differed by 33 ms. Both were within the existing 250 ms tolerance. These fixtures used the same recording implementation as 1.2. |
| Abrupt process loss | The checker marked the clip incomplete when the final log entry was missing. |
| QNX 8 snapshot archive | The x86-64 guest saved the original JPEG and note, preserved the source bytes and rejected malformed input. ARM64 was cross-compiled only. [Guest results](qnx-guest-check.json) |

## Where to resume

1. When the Xiaomi reconnects, copy `trail-sign-review.mp4` to Downloads and open it in Recorder. Record the words the phone actually returns at each timestamp. A shape being visible and its lettering being readable are separate observations.
2. With the owner operating the camera, record a stationary public trail sign, then use Home to interrupt a second short clip. Save each MP4 and its matching timing log together. Run the existing checker in `mobile/recorder/check_sync.py` and record the measured gap or incomplete status. The physical interruption test is outstanding.
3. Keep the original local. If the owner selects a frame to share, include its timestamp and distinguish what a human can read, what the saved-frame reader returned and what remains unclear.

This package contains synthetic media and verification results. The current evidence supports local recording, saved-frame review and the illustrated grid preview. It establishes no live stream, long-range detection distance or measured quantum acceleration.
