# AegisRT Mobile Demo

## Overview
This is a mobile demonstration of the AegisRT grid search algorithms for Android devices. It showcases the quantum-inspired search algorithms that provide significant performance improvements over traditional linear search methods.

## Features
- Interactive demonstration of grid-based search algorithms
- Real-time performance comparison between linear and grid search
- Visual display of speedup factors
- Touch controls for placing targets and hints

## Prerequisites
- Android Studio Flamingo or later (recommended)
- Android SDK API Level 33
- NDK version 25.1.8937393
- CMake 3.18.1 or later
- Gradle 7.4.2 or later

## Installing Dependencies

### Ubuntu/Debian:
```bash
sudo apt update
sudo apt install openjdk-11-jdk gradle
# Download Android Studio from https://developer.android.com/studio
```

### Arch Linux:
```bash
sudo pacman -S jdk11-openjdk gradle
# Install Android Studio from AUR or download from official site
```

## Building the Project

### Using Android Studio (Recommended)
1. Open Android Studio
2. Select "Open an existing project"
3. Navigate to the `mobile/android` directory
4. Wait for Gradle to sync the project
5. Build and run on an emulator or connected device

### Using Command Line with Gradle Wrapper
First, initialize the Gradle wrapper (requires Gradle to be installed):
```bash
cd mobile/android
gradle wrapper --gradle-version 7.4.2
chmod +x gradlew
```

Then build the project:
```bash
./gradlew assembleDebug
```

### Using System Gradle
```bash
cd mobile/android
gradle assembleDebug
```

The APK will be generated at `app/build/outputs/apk/debug/app-debug.apk`

## Project Structure
```
mobile/
├── android/
│   ├── app/
│   │   ├── src/main/
│   │   │   ├── java/com/aegisrt/     # Java source files
│   │   │   ├── cpp/                  # Native C source files
│   │   │   ├── res/                  # Resources
│   │   │   └── AndroidManifest.xml   # Application manifest
│   │   └── build.gradle              # App build configuration
│   ├── build.gradle                  # Root build configuration
│   ├── settings.gradle               # Project settings
│   └── gradle.properties             # Gradle properties
└── README.md                         # This file
```

## Core Algorithms

### Linear Search
Traditional approach that scans through all possible positions sequentially.

### Grid Search
Probability-weighted search that prioritizes areas most likely to contain the target based on:
- Last known position (hint)
- Gaussian probability distribution
- Spatial relationship between cells

## Performance
Typical performance improvements on mobile:
- 10-30x faster search times compared to linear search
- Results vary based on target position and hint accuracy
- More pronounced improvements on larger search spaces

## Usage
1. Launch the app
2. Tap "Place Target" to randomly position a target and hint
3. Tap "Run Test" to compare search algorithms
4. View results showing cells visited and speedup factors

## Customization
You can modify the following parameters in MainActivity.java:
- GRID_ROWS and GRID_COLS: Grid dimensions (default 10x10)
- sigma: Probability distribution spread (default 0.15)

## Limitations
- Simplified implementation for mobile demonstration
- Grid size limited for performance on mobile devices
- No real-time visualization of search paths (could be added in future versions)

## Future Enhancements
- Visual grid display showing probability distributions
- Animated search path visualization
- Multiple algorithm comparison (BSGS, Kangaroo, Stride walking)
- Historical performance tracking and charts
- Tutorial mode explaining the algorithms

## Integration with Main AegisRT Project
This mobile demo uses simplified versions of the core algorithms from the main AegisRT project:
- Same mathematical foundation for probability calculations
- Similar API design for consistency
- Reduced complexity for mobile performance

## Troubleshooting
- If the app crashes on launch, ensure NDK and CMake are properly installed
- If algorithms don't show speedup, try placing target far from hint
- For build issues, check that all prerequisites are installed

## License
This mobile demo is part of the AegisRT project and follows the same licensing terms.