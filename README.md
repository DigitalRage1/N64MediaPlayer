# N64 Media Player

This is a small libdragon-preview ROM that browses raw `.h264` elementary
streams on an SD card and decodes the selected video on the N64. A matching
same-basename `.wav64` file is played as its audio track when present.

## Important format limits

This does not open MP4/MKV containers or decode AAC/MP3 audio. It reads an
Annex-B H.264 elementary stream directly; the N64 decoder supports a constrained
H.264 feature set (Baseline plus weighted prediction), not every AVC profile or
bitstream. Playback speed depends on resolution and encoding and is not
guaranteed for arbitrary videos.

The player reads from `sd://` on demand and buffers up to four decoded frames
in N64 RDRAM; it does not preload a whole video or write directly into the
flashcart's SDRAM. ED64 Plus compatibility depends on its SD-card filesystem
being accessible through libdragon's flashcart support.

### Try the supplied MP4 without re-encoding its video

The sample is Constrained Baseline H.264, 640x360 at about 24 fps, with AAC-LC
audio. The video bitstream can be copied out of its MP4 container without
re-encoding:

```
ffmpeg -i source.mp4 -map 0:v:0 -c:v copy -bsf:v h264_mp4toannexb clip.h264
```

This preserves the encoded H.264 video; it only changes from MP4's
length-prefixed NAL units to the Annex-B elementary-stream format the N64
decoder reads. A host-side test decoded 120 frames from this extracted sample
with libdragon's decoder. This does not verify playback speed or stability on
the physical N64.

The `.wav64` audio sidecar is optional. AAC/MP3 cannot play directly; to add
audio, convert it on a computer with FFmpeg and libdragon's `audioconv64`:

```
ffmpeg -i source.mp4 -map 0:a:0 -ac 1 -ar 32000 -c:a pcm_s16le clip.wav
audioconv64 clip.wav
```

For videos that the native decoder cannot handle, libdragon's `videoconv64`
can re-encode a source into its recommended N64-friendly stream:

```
videoconv64 -o Movies --codec h264 --quality 70 --quick --seek 5 source.mp4
```

## SD card layout

Copy the ROM to the card, then put `.h264` files anywhere under the card's
root. The browser lists directories and `.h264` files. For audio, keep the
matching `.wav64` beside the video, for example:

```
Movies/
  clip.h264
  clip.wav64
```

## Controls

- D-pad up/down: select an item
- A: open a folder or play a video
- B: go to the parent folder
- A during playback: pause/resume
- D-pad left/right during playback: seek by 10 seconds
- Start during playback: stop and return to the browser

## Build

Install the libdragon toolchain and build/install the **preview** branch of
libdragon, then run `make` from this directory with `N64_INST` set. The result
is `n64mediaplayer.z64`. The player uses preview APIs, so it must be built
against a libdragon version that includes the H.264 video subsystem.
