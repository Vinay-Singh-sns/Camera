# SNS Camera

A desktop camera for Ubuntu 24.04 with a GTK preview and GStreamer capture pipeline.

## Install

Download the matching package from [GitHub Releases](https://github.com/Vinay-Singh-sns/Camera/releases/latest).
In the download directory, run the following commands for version 0.1.0.

    sudo apt install "./sns-camera_0.1.0_$(dpkg --print-architecture).deb"
    sns-camera

## Capture

Select an integrated or USB V4L2 webcam. The first mode prioritizes resolutions supporting at least 24 fps. Choose a different mode for slower, higher-resolution stills or faster video.
Use Take photo for PNG images or Record for H.264 video in Matroska. Enable Microphone before recording for Opus audio. Stop recording to finalize the file. Open captures shows the files in ~/SNS Captures.

## Compatibility

This experimental release detects discrete MJPG and YUYV modes with explicit frame rates. Image quality depends on the sensor, lighting, focus and selected mode. If the list is empty, close other camera apps and check v4l2-ctl --list-formats-ext before pressing Refresh.

## Updates

Choose ⋯ → Update SNS Camera. The app checks the latest public GitHub release, downloads the package for your architecture, compares its SHA-256 digest against SHA256SUMS and checks Debian package metadata. Select Install and restart to authorize installation.

## Build and release

    bash build.sh "$(dpkg --print-architecture)"

Update VERSION using major.minor.patch and push the change to main. GitHub Actions builds both installers, tests the amd64 package with a simulated camera, and creates a version tag and release with SHA256SUMS.
