# SNS Camera

Native C++17 webcam application for Ubuntu 24.04 on AMD64 and ARM64. Qt 6 draws frosted controls over the live image. GStreamer handles capture, conversion, audio and H.264 encoding. The preview drops stale frames independently of the recording queue.

## Install or upgrade

Download the matching package from [Releases](https://github.com/Vinay-Singh-sns/Camera/releases/latest). In the download folder run:

```bash
sudo apt update
sudo apt install ./sns-camera_1.0.0_$(dpkg --print-architecture).deb
sns-camera
```

From 0.1.0 choose **⋯ → Update SNS Camera → Install and restart**. From 1.0.0 click **Update** once. The app checks GitHub, downloads the matching package, verifies SHA-256 against the published checksum, invokes APT through Ubuntu authorization and restarts after installation. Finish recordings and bursts first. Captures stay local.

## Controls

- **Camera** selects a V4L2 device and discrete MJPG or YUYV resolution and frame rate. The default favors high resolution at 24 fps or above. Select a smaller mode or faster encoding preset if your machine struggles. The fps counter measures displayed preview throughput.
- **Mirror preview** affects only the viewfinder. **Flip output**, rotation, digital zoom and color changes affect saved files as well. Grid lines and adjustable glass opacity stay on screen.
- **Color** adjusts brightness, contrast, saturation and hue. Reset returns color and zoom to their defaults.
- **Device** shows driver controls, which can include focus, exposure, white balance, sharpness and anti-flicker. Disable the corresponding automatic mode before adjusting a manual value. The driver manages hardware settings.
- **Capture** sets PNG or JPEG, JPEG quality, photo timestamps, countdown, burst count and interval. Click Cancel to end a burst. Slow storage can extend the interval.
- Choose MKV with Opus audio or MP4 with AAC audio. Set the H.264 bitrate, encoder preset, optional default microphone and automatic stop interval. Starting a recording reopens the stream. Wait for the file to finish saving before disconnecting the camera.
- **Gallery** opens the selected save directory, initially `~/SNS Captures`. Settings are stored per user.

Space takes a photo, Ctrl+R toggles recording, F11 toggles fullscreen and Escape closes settings and exits fullscreen.

## Build and test

```bash
sudo apt install build-essential cmake pkg-config qt6-base-dev libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev
bash build.sh
sudo apt install ./sns-camera_*_$(dpkg --print-architecture).deb
sns-camera --smoke-test
```

The test uses synthetic audio and video. Physical camera capabilities, microphone routing and achieved latency depend on the host. GitHub Actions builds and tests both architectures before publishing a new VERSION with installers and SHA256SUMS.
