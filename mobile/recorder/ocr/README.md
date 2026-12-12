# Offline English text

`OfflineText.read(context, bitmap)` reads one upright photo on a worker thread.
An empty result means the engine found no sufficiently clear print. Spelling can
be wrong, especially with small letters, handwriting, glare or rotated text.
The English model ships inside the APK and is installed in private app storage
on first use. Reading works immediately after an offline installation.

The Android build includes `ocr/src` in its Java sources, `ocr/assets` as an
Android asset directory, and `ocr/vendor/tesseract-android.jar` on both the
compiler classpath and the D8 program input list. Run `bash ocr/pack-native.sh
<unsigned-apk>` before 16 KiB zip alignment and signing. The binary dependencies
are included for arm64-v8a and x86_64. Building and running this component
requires no network connection.

The jar and native libraries are unmodified entries from the standard
Tesseract4Android 4.9.0 AAR. The upstream archive SHA-256 is
`bce5d6413a1a5ae3d7240033fbbc851ba3217d0a08d9769400e17a077f42cb2a`.
The source release supplies the license notices in `assets/licenses`.
[Release sources](https://github.com/adaptech-cz/Tesseract4Android/releases/tag/4.9.0)
· [Publisher's AAR](https://jitpack.io/cz/adaptech/tesseract4android/tesseract4android/4.9.0/tesseract4android-4.9.0.aar)

The English tessdata_fast file SHA-256 is
`7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2`.
The model and license came from the locally installed Debian tesseract-ocr-eng
package. [English model source](https://github.com/tesseract-ocr/tessdata_fast)
