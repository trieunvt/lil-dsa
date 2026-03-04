# AV1 Encoder

## Requirements

- C++17 compiler
- CMake >= 3.14
- FFmpeg development libraries:
  - `libavformat`
  - `libavcodec`
  - `libavutil`
- AV1 encoder available in FFmpeg (`libaom-av1` and/or `libsvtav1`)
- `ffprobe` and `ffmpeg` for the benchmark/report script

## Run

```bash
chmod +x setup.sh
./setup.sh
```

## Reference

**Description:**

- FourPeople (16:9 | 600 frames | public domain)
- Download: [720p (831 MB) | Lossy WebM (8.6 MB)]

**Link:**

- [https://media.xiph.org/video/derf](https://media.xiph.org/video/derf)
