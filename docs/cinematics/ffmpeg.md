# ffmpeg (Post-process)

Encode, compress, and trim trailer output. ffmpeg runs **after** MRQ produces an image sequence (PNG/EXR) or ProRes file.

Router: [README.md](README.md). UE side: [render_setup.md](render_setup.md).

## ffmpeg / ffprobe path on this machine

The user's gyan.dev ffmpeg is on PATH only in interactive PowerShell. For scripts and non-interactive shells use the Kdenlive-bundled fallback:

```
C:\Program Files\Kdenlive\bin\ffmpeg.exe
C:\Program Files\Kdenlive\bin\ffprobe.exe
```

Both fallback paths are always resolvable.

## Delivery targets

- **Master:** use ProRes 422 HQ as the source for edits and delivery encodes.
  Follow [raw-shot master retention](raw_capture.md#master-retention).
- **YouTube SDR:** use [H.264 MP4](#youtube-sdr-mp4-from-prores) at the source frame rate.
- **Compact editor handoff and review:** use [HEVC Main 10](#prores-mov-re-encode-nvenc-hevc-hardware-accelerated)
  where the editing app or player supports it. Encode from the master.

## YouTube SDR MP4 from ProRes

For a silent 1440p30 BT.709 master, use H.264 High Profile with a 16 Mbps VBR
target. The source supplies the resolution and frame rate.
[YouTube encoding guidance](https://support.google.com/youtube/answer/1722171?hl=en).

```powershell
ffmpeg -i "MyShot.mov" -map 0:v:0 -map_metadata -1 -an `
  -c:v h264_nvenc -preset p7 -tune hq -rc vbr -multipass fullres `
  -b:v 16M -maxrate 28M -bufsize 32M -rc-lookahead 20 -spatial-aq 1 -temporal-aq 1 `
  -profile:v high -g 15 -bf 2 -pix_fmt yuv420p -color_range tv `
  -color_primaries bt709 -color_trc bt709 -colorspace bt709 `
  -movflags +faststart+negative_cts_offsets -use_editlist 0 -write_tmcd 0 "MyShot_youtube.mp4"
```

## Image sequence -> mp4 (h264, web-friendly)

Use this software encode for a numbered SDR PNG sequence.

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -framerate 60 `
  -i "Saved\MovieRenders\MyShot\MyShot.%04d.png" `
  -c:v libx264 -preset slow -crf 18 `
  -pix_fmt yuv420p `
  -movflags +faststart `
  "Saved\MovieRenders\MyShot\MyShot.mp4"
```

Key flags:
- `-framerate 60` (input rate) **must come before -i**. Output rate matches by default.
- `-crf 18` targets higher quality. `-crf 23` targets a smaller quick-share file.
- `-preset slow` trades encode time for compression efficiency. Use `medium` if iterating.
- `-pix_fmt yuv420p` for max compatibility (browsers, Discord, YouTube).
- `-movflags +faststart` puts the index at the front so the file streams while downloading.

## Compact H.265 MP4 (software encode)

File size and visible quality depend on the source and encoder settings. Confirm
playback on the intended player.

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -framerate 60 `
  -i "Saved\MovieRenders\MyShot\MyShot.%04d.png" `
  -c:v libx265 -preset slow -crf 22 `
  -tag:v hvc1 `
  -pix_fmt yuv420p `
  -movflags +faststart `
  "Saved\MovieRenders\MyShot\MyShot_h265.mp4"
```

`-tag:v hvc1` improves compatibility with QuickTime.

Starting points for comparing software encodes:
- h264 crf 18 -> h265 crf 22
- h264 crf 23 -> h265 crf 26

## ProRes .mov re-encode (NVENC HEVC, hardware-accelerated)

Use this hardware encode for compact 10-bit review copies from a
[ProRes master](render_setup.md#sequence-vs-prores).

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" -hide_banner -y `
  -i "Saved\MovieRenders\MyShot.mov" `
  -c:v hevc_nvenc -preset p7 -tune hq -rc vbr -cq 19 -b:v 0 `
  -spatial_aq 1 -temporal_aq 1 `
  -pix_fmt p010le -tag:v hvc1 -an `
  "Saved\MovieRenders\MyShot_enc.mp4"
```

Flag notes:
- `-preset p7 -tune hq` - slowest NVENC preset, quality-tuned. Still encodes faster than realtime on a modern NVIDIA GPU.
- `-rc vbr -cq 19 -b:v 0` - quality-targeted VBR. Try CQ 22-24 for smaller files and compare fine motion and gradients.
- `-spatial_aq 1 -temporal_aq 1` - adaptive quantization.
- `-pix_fmt p010le` - 10-bit 4:2:0 output. Use the 4:2:2 master for grading.
- `-tag:v hvc1` - improves player compatibility.
- `-an` - produces a silent copy.

Verified results (1920x1080 @ 60 fps ProRes 422 HQ inputs, NVIDIA hardware, 2026-05-17/18):

| Shot | Duration | Source | Encoded | Reduction | Encode time |
|---|---:|---:|---:|---:|---:|
| BalconyStatueLocker | 22.15 s | 1142.8 MB | 33.3 MB | 34.3x | 17 s |
| Helicopter | 6.17 s | 317.3 MB | 12.2 MB | 26.0x | 6 s |
| StreetTrash | 12.40 s | 646.9 MB | 23.4 MB | 27.6x | 10 s |
| Kitchen | 29.53 s | 1437.2 MB | 41.4 MB | 34.7x | 10 s |
| **Totals** | **70.25 s** | **3544.2 MB** | **110.3 MB** | **32.1x** | **43 s** |

These are ProRes-to-HEVC size ratios for the listed clips. Against the 16 Mbps
H.264 upload encode, three 6-second Manhattan samples at 1440p30 gave different
results at CQ 19. HEVC video used 39% fewer bytes in the flyover and 74% fewer
at night, but 21% more over the dawn river. Compare representative motion and
gradients from the master before choosing a compact encode.

### Batch via Makefile

Routine batch encoding goes through `make cinematics-convert` (driver: [scripts/ue/cinematic/convert.ps1](../../scripts/ue/cinematic/convert.ps1)). It scans `Saved/MovieRenders/`, skips any `.mov` whose `_enc.mp4` already exists, runs a 5-second size-stability check on each candidate, and only encodes the stable ones:

```bash
make cinematics-convert
```

Output: per-file `[ENC]`/`[SKIP]`/`[FAIL]` lines and a final summary table (source MB, encoded MB, ratio, seconds). Mid-render files are skipped with `still being written` instead of being corrupted.

Glob-and-encode patterns are forbidden. A half-written `.mov` from a mid-render looks identical on disk to a finished one - touching it corrupts the output and wastes the render. See [troubleshooting.md](troubleshooting.md#movie-renders-folder-safety) for the standing safety rule.

## Two-pass (target a file size)

When uploading to a service with a hard size cap (e.g. 25 MiB Discord limit, 8 MiB free Discord):

```powershell
# Target bitrate = (target_size_in_bits) / duration_seconds
# Example: 25 MiB / 60s = 25*8*1024*1024 / 60 = ~3500 kbps total

& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" -y `
  -framerate 60 -i "MyShot.%04d.png" `
  -c:v libx264 -b:v 3300k -pass 1 -an -f null NUL

& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -framerate 60 -i "MyShot.%04d.png" `
  -c:v libx264 -b:v 3300k -pass 2 `
  -pix_fmt yuv420p -movflags +faststart `
  "MyShot_25MiB.mp4"
```

Two-pass is the right answer for hard size caps. CRF is the right answer when quality matters more than size.

## Quick probe (frame count, duration, codec)

```powershell
& "C:\Program Files\Kdenlive\bin\ffprobe.exe" -v error `
  -select_streams v:0 `
  -show_entries stream=codec_name,r_frame_rate,duration,nb_frames,width,height `
  -of default=noprint_wrappers=1 `
  "Saved\MovieRenders\MyShot\MyShot.mp4"
```

## Trim without re-encoding

Fast, lossless, but cuts to nearest keyframe (~1-2s precision):

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -ss 00:00:05 -to 00:00:15 `
  -i "MyShot.mp4" -c copy "MyShot_trimmed.mp4"
```

For frame-accurate trim, re-encode (slower, exact):

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -i "MyShot.mp4" -ss 00:00:05 -to 00:00:15 `
  -c:v libx264 -crf 18 -preset slow "MyShot_trimmed.mp4"
```

## Concat two clips

Input file `concat.txt`:
```
file 'shot_01.mp4'
file 'shot_02.mp4'
```

Concat (same codec/resolution/fps - no re-encode):
```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -f concat -safe 0 -i concat.txt -c copy "trailer.mp4"
```

If clips differ (resolution, fps, codec), use the concat filter and re-encode:
```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -i shot_01.mp4 -i shot_02.mp4 `
  -filter_complex "[0:v][1:v]concat=n=2:v=1:a=0[v]" `
  -map "[v]" -c:v libx264 -crf 18 "trailer.mp4"
```

## EXR color handling

MRQ EXRs with the SDR tone curve enabled already contain the tone-mapped image
in linear RGB. For ProRes assembly, apply the display transfer and BT.709 matrix.
Use the sequence's actual frame rate and first frame number.

```powershell
ffmpeg -framerate 30 -start_number 0 -apply_trc iec61966_2_4 -i "MyShot.%04d.exr" `
  -vf "format=gbrp16le,scale=out_color_matrix=bt709:in_range=pc:out_range=tv,format=yuv422p10le" `
  -c:v prores_ks -profile:v 3 -color_range tv `
  -color_primaries bt709 -color_trc bt709 -colorspace bt709 "MyShot.mov"
```

For scene-linear EXRs with the tone curve disabled, use a color-managed grade
and the intended delivery transform.

## Encoding tradeoff cheat sheet

| Knob | Faster | Smaller | Better quality |
|---|---|---|---|
| `-preset` | `ultrafast` | `slow`/`veryslow` | `slow` |
| `-crf` | higher (28+) | higher | lower (18-20) |
| codec | `libx264` | `libx265` | `libx265` or ProRes |
| `-pix_fmt` | `yuv420p` | `yuv420p` | `yuv444p` (compat suffers) |

See the [hardware HEVC recipe](#prores-mov-re-encode-nvenc-hevc-hardware-accelerated)
for the tested compact default on NVIDIA GPUs.

## Audio (when needed)

Trailers usually get audio in the NLE, not in ffmpeg. If you must mux a finished wav:

```powershell
& "C:\Program Files\Kdenlive\bin\ffmpeg.exe" `
  -i MyShot.mp4 -i track.wav `
  -c:v copy -c:a aac -b:a 192k -shortest `
  "MyShot_with_audio.mp4"
```

## Common ffmpeg pitfalls

- `-framerate` before `-i` (input rate) vs `-r` after `-i` (output rate). Mixing them silently drops or duplicates frames.
- PNG sequence frame numbering must be zero-padded and contiguous - `%04d` assumes `0001..NNNN`. MRQ produces this by default.
- On Windows PowerShell, backtick (`` ` ``) is the line continuation char. Caret (`^`) is for cmd.exe.
- `-movflags +faststart` is cheap and almost always worth setting for web upload.
