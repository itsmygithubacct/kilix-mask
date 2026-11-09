# Reading the picture

Loading the photograph being painted over with `kilix_mask_image.h`, and the thin terminal side. Moved from the README.

`kilix_mask_image.h` reads the photograph being painted over — a camera
snapshot, a room plate. That is a different job from `kmask_load()`, which
reads a mask *this module wrote* and refuses an ordinary PNG on purpose,
because the geometry it needs lives in metadata a general encoder would never
have written.

```c
sr_canvas plate;
kmask_image_load(&plate, "room.png");   /* or room.ppm — see below */
```

Colour types 0, 2, 3, 4 and 6; bit depths 1 to 16; all five scanline filters;
`tRNS` transparency. Interlaced files are refused **by name**, so the message
can say what to convert rather than just "could not read".

It lives here rather than in soft-raster because soft-raster is pure ISO C11
with libm and nothing else, and says so in its README. A PNG reader needs zlib,
and a game that only wants to draw triangles should not acquire a compression
library to do it. This module already links zlib for the mask format.

**The format is chosen by content, not by extension** — a PNG signature picks
the PNG path, `P6` picks soft-raster's PPM loader. Plates get renamed and
converted; opening one should not depend on whether the extension survived.

Two things the tests do deliberately:

- **The fixtures are real files** written by an independent encoder, checked
  against what an independent decoder reads back from them. Round-tripping this
  module's own output would only prove its two halves agree with each other,
  which is exactly what lets a reader be confidently wrong about every file it
  did not write. The one exception is documented in the fixtures: a 16-bit
  greyscale expectation is computed from the samples, because the reference
  decoder's RGBA conversion *clips* to 0–255 instead of scaling and so is not a
  faithful reading of that file.
- **Every filter is forced in turn.** Encoders choose filters adaptively, so a
  handful of sample files exercise whichever ones their content happened to
  favour and quietly leave the rest untested.

A missing `IEND` is tolerated — it carries no pixels, and a photograph that
opens beats one refused over a missing full stop. Truncation that actually
loses image data is caught by the inflated size not matching the header.

The terminal side is deliberately thin — read the pointer, place it in the
frame, hand back pixels — because it is the one part no test reaches. Two
things it does need to get right:

- **A pixel mouse report is relative to the terminal**, and the frame is
  centred inside it. `kittyts_origin_x()` / `_y()` give the difference. That
  accessor did not exist; it was added for this, since the alternative was
  re-deriving the centering and letting it drift from the real placement.
- **Frames and patches are different presentation calls.** Editor damage plus
  the status strip goes to `kittyts_present_damage()`; a resize or the help
  overlay goes to a full `kittyts_present()`.
