# Building the AegisRT Mobile App

## Prerequisites

Before building the Android app, you need to install the following:

1. **Android Studio** (recommended) or
2. **Android SDK** with command-line tools
3. **Gradle** build tool

## Installing Prerequisites on Ubuntu/Debian

```bash
# Install Java (required for Android development)
sudo apt update
sudo apt install openjdk-11-jdk

# Install Android SDK command-line tools
# Download from: https://developer.android.com/studio#command-tools
# Extract to ~/Android/Sdk

# Install Gradle
sudo apt install gradle
```

## Installing Prerequisites on Arch Linux

```bash
# Install Java
sudo pacman -S jdk11-openjdk

# Install Android SDK tools
# Can be installed from AUR: android-tools or through Android Studio

# Install Gradle
sudo pacman -S gradle
```

## Building with Gradle Wrapper (Recommended)

To create a Gradle wrapper for easier building:

```bash
# Navigate to project directory
cd /home/protocolx/Projects/aegisrt/mobile/android

# Initialize Gradle wrapper (requires Gradle to be installed)
gradle wrapper --gradle-version 7.4.2
```

This will create:
- `gradlew` - Unix wrapper script
- `gradlew.bat` - Windows wrapper script
- `gradle/wrapper/` - Wrapper files

## Building the App

### Using Gradle Wrapper (after initialization)
```bash
# Make wrapper script executable
chmod +x gradlew

# Build debug APK
./gradlew assembleDebug

# Build and install on connected device
./gradlew installDebug

# Clean build
./gradlew clean
```

### Using System Gradle
```bash
# Build debug APK
gradle assembleDebug

# Build and install on connected device
gradle installDebug
```

## Output Location

After a successful build, the APK will be located at:
```
app/build/outputs/apk/debug/app-debug.apk
```

## Project Structure

```
mobile/android/
├── app/
│   ├── build.gradle              # App build configuration
│   └── src/
│       ├── main/
│       │   ├── java/             # Java source files
│       │   ├── cpp/              # Native C source files
│       │   ├── res/              # Resources
│       │   └── AndroidManifest.xml
├── build.gradle                  # Root build configuration
├── settings.gradle               # Project settings
├── gradle.properties            # Gradle properties
└── README-BUILD.md              # This file
```

## Troubleshooting

### Common Issues

1. **NDK not found**
   - Install Android NDK through Android Studio SDK Manager
   - Or download and extract NDK to ~/Android/Sdk/ndk/

2. **CMake not found**
   - Install CMake through Android Studio SDK Manager
   - Or install system CMake (version 3.18.1 or later)

3. **SDK location not found**
   - Set ANDROID_HOME environment variable:
     ```bash
     export ANDROID_HOME=$HOME/Android/Sdk
     export PATH=$PATH:$ANDROID_HOME/tools
     export PATH=$PATH:$ANDROID_HOME/platform-tools
     ```

4. **Permission denied on gradlew**
   ```bash
   chmod +x gradlew
   ```

## Development Workflow

1. Make changes to Java or C code
2. Run `./gradlew assembleDebug` to build
3. Install APK on device or emulator
4. Test functionality
5. Repeat

## Release Builds

To build a release version:
```bash
./gradlew assembleRelease
```

Note: Release builds require signing configuration in app/build.gradle.