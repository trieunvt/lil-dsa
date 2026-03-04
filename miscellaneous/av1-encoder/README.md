# AV1 Encoder

This project demonstrates a compact **C++ AV1 encoding pipeline** for converting `Y4M` input into `WEBM (AV1)` using FFmpeg C APIs.

This project:

- Reads Y4M input and encodes into a WebM container.
- Supports encoder profiles for speed/quality trade-offs:
  - `fast`
  - `balanced`
  - `quality`
- Prefers AV1 backends in this order:
  - `libsvtav1`
  - `libaom-av1`
  - FFmpeg default AV1 encoder fallback.
- Provides a simple benchmark script that generates a Markdown report.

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
# Or
./setup.sh 10 fast
```

The script will:

1. Configure and build the project.
2. Encode `FourPeople_1280x720_60.y4m` to `FourPeople_1280x720_60.webm`.
3. Print the encoded output file.

### CLI

```bash
./build/av1_encoder <input_file.y4m> <output_file.webm> [quant_step] [profile]
```

- `quant_step`: `1..63` (default `8`)
- `profile`: `fast | balanced | quality` (default `balanced`)

## Benchmark + Report

```bash
chmod +x scripts/benchmark_profiles.sh
./scripts/benchmark_profiles.sh
```

The benchmark script is intentionally minimal and currently uses fixed in-file configuration (quick mode defaults).

It generates `reports/benchmark_report.md`.
The report includes:

- Per-profile encode time.
- Estimated FPS.
- Output size.
- Codec and resolution.

## Reference

**Description:**

- FourPeople (16:9 | 600 frames | public domain)
- Download: [720p (831 MB) | Lossy WebM (8.6 MB)]

**Link:**

- [https://media.xiph.org/video/derf](https://media.xiph.org/video/derf)
