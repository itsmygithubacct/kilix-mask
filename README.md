# kilix-mask

Region maps: which parts of an image mean something, and what.

**Status:** in use. Kilix runs it as `kilix mask` (alias `kilix regions`),
which clones the commit Kilix pins (`476bc1d6`, an ancestor of `main`) into
`~/.local/gpu_terminal/sources/kilix-modules/kilix-mask`, builds it and starts
it. The Kilix Content catalog lists it as the system app **Region Painter**,
which runs the same command. kilix-nvr carries it as a submodule for camera
zones, and kilix-land-desktop for walkable-space maps. It has no models.

## What it does

The same problem turns up in places that look unrelated. A camera needs to know
which parts of its view to ignore — the tree that moves in every wind, the road,
the burnt-in timestamp. A top-down game needs to know which parts of a room can
be walked on, and which stand in front of the character. Both are a person
painting regions over a picture and something later reading them back.

Two libraries. `libkilix-mask` is the model and its file format, and needs
only C11 and zlib. `libkilix-mask-edit` is the painting on top, and adds
soft-raster. A consumer that only reads masks links the first and never pays
for the second.

- `libkilix-mask`: the region map, its PNG file format, expansion to a
  per-pixel mask, and conversion to and from rectangles.
- `libkilix-mask-edit`: viewport, brush, rectangle, flood-fill and pick tools,
  undo, a compositor and an image reader, with no terminal code.
- `kilix-mask`: the terminal painting program built on both, drawing through
  the Kitty graphics protocol.

## Quick start

### Build

```sh
git submodule update --init --recursive
make
make test
make sanitize
```

### Paint

Paint over a picture, or check the built program:

```sh
build/kilix-mask --image plate.png room.mask.png
build/kilix-mask --selftest
```

Inside Kilix the same program is `kilix mask --image plate.png room.mask.png`.

## Usage

| Command or option | What it does |
|---|---|
| `kilix-mask --image FILE [MASK.png]` | Paint over a PNG or binary PPM; an existing mask is loaded with its own geometry. |
| `--cell N` / `--size WxH` | Grid size and source size for a new mask. |
| `--marks FILE` | Draw door, spawn or zone annotations that are never saved into the mask. |
| `--cap N` | Flag the active region once it would decompose into more than N rectangles. |
| `--render FILE` / `--selftest` | Compose one frame to a PPM, or check the assembled binary, without a terminal. |
| `make test` / `make sanitize` | Suites, the command's self-test and the benchmark floor, plain or under ASan and UBSan. |
| `make benchmark` / `make install` | Decompose timings; install headers, libraries and the command under `PREFIX`. |

Keys: drag paints, right-drag erases, the wheel zooms at the pointer, `?`
lists the rest. Details are in [docs/command.md](docs/command.md).

## Use

```c
kmask *mask;
kmask_create(&mask, 1280, 720, /* cell */ 6);

kmask_fill_rect(mask, 100, 80, 600, 400, 1);
kmask_region_set_name(mask, 1, "walkable");
kmask_region_set_attr(mask, 2, "baseline", "640");

kmask_save(mask, "room.mask.png");
```

A region is an id from 1 to 255; 0 means unset. Masking uses ids 0 and 1 and
never notices the rest. A game gets walkable, water and blocked as separate ids.

## How it works

```
picture (PNG / PPM) --kilix_mask_image.h--> soft-raster canvas
                                              |
pointer + keys (kitty-terminal-session) --> libkilix-mask-edit
                                              |  one view<->cell mapping,
                                              |  damage rectangles, undo
                                              v
                               libkilix-mask  region ids 0..255 + attributes
                                              |
               region.mask.png  (palette PNG, metadata in a tEXt chunk)
                                              |
         kilix-nvr zones / kilix-land-desktop rooms / any PNG viewer
```

A map is a grid of region ids, one byte per cell, with a name and free-form
attributes per region. It is saved as an ordinary palette PNG whose pixels are
the ids and whose `tEXt` chunk carries the geometry and attributes, so the
metadata cannot drift from the bitmap. The editor library holds all the
painting logic and draws through the same lookup tables it hit-tests with, so
the cell under the pointer is the cell that changes; the command only reads
input and presents damaged rectangles. Region-to-rectangle conversion
round-trips exactly, which keeps repeated edit-save-load cycles from eroding a
shape.

## Documentation

- [docs/model-and-format.md](docs/model-and-format.md): cells, attributes,
  the exclude-mask polarity and the PNG file.
- [docs/rectangles.md](docs/rectangles.md): cover and decompose, and why the
  round trip is a fixpoint.
- [docs/editor.md](docs/editor.md): the painting library, pointer agreement
  and damage reporting.
- [docs/command.md](docs/command.md): the program, annotations, the rectangle
  count and its measured cost.
- [docs/reading-images.md](docs/reading-images.md): the PNG and PPM reader and
  the terminal side.

## Related repositories

- [kilix-nvr](https://github.com/itsmygithubacct/kilix-nvr#readme): uses
  masks for camera detection zones.
- [kilix-motion-detect](https://github.com/itsmygithubacct/kilix-motion-detect#readme):
  the detector that reads an exclude mask, where 0 means ignore.
- [kilix-land-desktop](https://github.com/itsmygithubacct/kilix-land-desktop#readme):
  uses masks for walkable space and walk-behind regions.
- [soft-raster](https://github.com/itsmygithubacct/soft-raster#readme) and
  [kitty-terminal-session](https://github.com/itsmygithubacct/kitty-terminal-session#readme):
  the drawing and terminal libraries, as submodules.
- [kilix](https://github.com/itsmygithubacct/kilix#readme): `kilix mask` and
  its pinned installer.

## Part of Plebian-OS

kilix-mask is one of the repositories behind
[Plebian-OS](https://github.com/itsmygithubacct/plebian-os#readme), a Debian
install whose desktop is [Kilix](https://github.com/itsmygithubacct/kilix#readme)
running the [Kilix 95](https://github.com/itsmygithubacct/kilix-95#readme)
desktop through [Pleb](https://github.com/itsmygithubacct/pleb#readme).
Kilix fetches and builds a pinned commit the first time a user runs
`kilix mask` or opens Region Painter. The map of every repository and how it
ships is on the
[components page](https://github.com/itsmygithubacct/plebian-os/blob/main/docs/components.md).

## License

MIT. See `LICENSE`.
