---
title: Replays
description: Record, inspect, and share recent camera footage.
group: Using GoatVision
order: 4
---

# Replays

## Record recent footage

Open **Replays** and enter how many seconds to save, then select **Record replay**. GoatVision keeps a rolling buffer for each active camera, so recording includes footage from before you pressed the button. The saved file contains as much of that interval as is available. The default memory limit is 512 MB per active camera; you can change it in Global Settings or on the Replays page.

The robot can also request a recording over its serial connection. The request specifies the number of seconds to save. If a camera was inactive or had no buffered frames, it does not contribute footage.

## Inspect a replay

Select a replay to download it once over the WebSocket connection. Playback, seeking, and stepping happen locally in your browser; they do not repeatedly request video from the device. Use the camera selector to inspect a single camera or switch to the grid to compare cameras.

The timeline provides play/pause, playback speed, scrubbing, and previous/next frame controls. The frame counter and elapsed/total time describe the selected camera. The field view can show raw pose markers for multiple cameras simultaneously; each camera has a color and a visibility toggle. These colors and visibility choices are local to the viewer and are not saved in the replay.

## Download and delete

Use the download icon to save the `.replay` archive locally, or the delete icon to remove it from the device. The archive is a ZIP container with `goatvision.log.gz`, plus `[camera id].avi` and `[camera id].msgpackl` for each active camera. The AVI contains JPEG frames at 512×320 or the closest aspect-correct size, at quality 40. The MessagePack stream contains frame indexes, playback times, camera state, device state, and raw pose data.
