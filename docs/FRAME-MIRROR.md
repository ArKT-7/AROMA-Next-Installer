# Frame mirror export (opt-in)

Optional hook that lets a host recovery capture the installer's screen. It is
inert unless the host opts in, so behaviour on every other recovery is
unchanged (one `getenv()` per rendered frame).

## Why a file instead of a pipe

A frame is megabytes (720x1560x4 = 4.4 MB); a pipe holds 64 KB, so a naive
writer either blocks the UI or truncates frames. The installer publishes each
frame into a small file and signals with an 8-byte token instead.

## Environment (set by the host)

| variable | meaning |
|---|---|
| `AROMA_MIRROR` | frame file path (required to enable); created/truncated by the installer |
| `AROMA_MIRROR_EVENT` | optional FIFO; one 8-byte token `{ magic, seq }` per published frame |
| `AROMA_MIRROR_SIZE` | optional `WxH` downscale target, default the panel size |
| `AROMA_MIRROR_KEEP_PARENT` | `1` = do not SIGSTOP the host (it is recording us) |
| `AROMA_MIRROR_LOG` | optional diagnostics file |

Legacy aliases accepted: `AERA_RECORDER_MIRROR_FIFO`, `AERA_RECORDER_WIDTH`,
`AERA_RECORDER_HEIGHT`.

## Frame file layout, version 1

```
struct aroma_mirror_header {     // 24 bytes, little endian
  uint32 magic;      // 0x52494D41 "AMIR"
  uint32 version;    // 1
  uint32 width;
  uint32 height;
  uint32 stride;     // bytes per row (width * 4)
  uint32 seq;        // odd while a frame write is in flight,
};                   // even when the frame is complete
uint8 pixels[height * stride];   // RGBA8888
```

The installer zeroes the header when it closes the mirror (normal exit or
error). A zeroed header means "no live frame": readers must stop using the
file and fall back to their own screen. The last published frames are the
installer's exit fade, so treating them as live leaves a reader stuck on a
black frame.

Readers must:

1. read the header, bail out if `magic`/`version` are wrong or `seq` is odd
2. copy `height * stride` bytes
3. re-read `seq`; if it changed the frame was overwritten mid-read - retry

That is a seqlock: two small writes for the writer, and a tear-free frame for
the reader without blocking, locking or a shared mutex.

## Notes for the host

* The hook runs from the render flush, so a static screen publishes nothing
  new; the last complete frame stays readable.
* `AROMA_MIRROR_KEEP_PARENT=1` matters: the installer normally pauses its
  ancestors to take the display, which would freeze a host reading the mirror.
