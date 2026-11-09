# The command

The `kilix-mask` program: keys, annotations, the rectangle count and the headless modes. Moved from the README.

```sh
kilix-mask --image plate.ppm --cell 6 room.mask.png
```

Drag to paint, right-drag to erase, wheel to zoom at the pointer, `?` for keys.
`B` sets the active region's walk-behind baseline from the cursor and `x` clears
it — set from the pointer rather than typed, because the number only means
anything relative to the picture underneath it. Regions carrying one get a
dashed marker across the view, the active one bright and labelled.

Those markers are drawn by the command, not by `kmaskedit_compose()`. Region
attributes are free-form strings precisely so the editor need not know what any
of them mean; teaching it that `baseline` is a horizontal line in a walk-behind
mask would put one consumer's vocabulary into the header every other consumer
includes.

An existing mask is loaded and **its** geometry used — `--cell` and `--size`
describe a new mask only, because re-gridding a loaded one would move every
cell that was ever painted.

## Annotations

A mask is painted in relation to things that are not in the picture — where a
doorway is, where a character spawns, where a detection zone sits. `--marks`
takes a file of them:

```
rect  1205 480 21 192 3399FF  door to living
point 640  627 00FFFF         bedroom-postcard
```

Source coordinates, `m` cycles outlines / +labels / off. They are **never part
of the mask**: nothing here is saved, editable, or able to change a cell, and
what any of them mean belongs entirely to the caller. Painting walkable space
without being able to see where the door is means painting blind and hearing
about it from a validator afterwards.

A malformed line is refused by line number rather than skipped — a door that
quietly fails to draw is worse than no annotations, because the map gets
painted around a door that was never there. Past the limit the overflow is
counted, not dropped in silence.

## The rectangle count

The strip reports how many rectangles the active region would decompose into,
because a consumer with a fixed budget needs that *before* saving rather than
as a rejection afterwards — kilix-land-desktop caps a room at 64 obstacles and
refuses to write one past it. Pass `--cap 64` and the count is flagged once it
goes over; without a cap it is reported without a verdict.

It is recomputed automatically, but only while that is free. Measured, by
`make benchmark` — `benchmarks/bench_rects.c`, which `make test` also runs so
that a decomposition slowing down by orders of magnitude fails a build instead
of quietly going stale on screen:

| mask | grid | decompose |
| --- | --- | --- |
| land-desktop walkable, cell 6 | 214×120 | **under 1 ms** |
| walk-behind, one cell per pixel | 1280×720 | **5–8 ms** |
| camera mask 1080p, per pixel | 1920×1080 | **10–14 ms** |

So the case the budget exists for is free, and even per-pixel masks sit within
a stroke's pause now that the cover resumes its seek instead of restarting at
the origin for every rectangle. Machines and masks still vary, so rather than
hard-code a grid-size cutoff calibrated on one machine, the first count that
overruns an 8 ms budget switches the refresh off for the session; the number
then carries a `?` meaning it describes an older shape, and `n` asks for a fresh
one. A stale number shown as stale beats a stale number shown as current.

`kmaskedit_revision()` is what makes that possible: a counter that moves
whenever any cell does. `kmaskedit_modified()` cannot serve, because it tracks
distance from the last save — edit and undo back and it reads false at both
ends while the cells took two different shapes on the way.

Two ways to run it without a terminal:

```sh
kilix-mask --image plate.ppm --render frame.ppm room.mask.png
kilix-mask --selftest
```

`--render` composes exactly what the editor would show, chrome included, so a
picture of the tool cannot drift from the tool. `--selftest` exercises the
assembled binary — create, paint, encode, decode, decompose, apply, compose —
and is the only check available on a machine that has the program installed but
not this source tree. `make test` runs it alongside the suites.
