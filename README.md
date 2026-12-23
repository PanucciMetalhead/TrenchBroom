# TrenchBroom

[![TrenchBroom Icon](app/TrenchBroom/resources/graphics/images/AppIcon.png)](https://www.youtube.com/watch?v=shcAvnYp9ow)

TrenchBroom is a modern cross-platform level editor for Quake-engine based games.

- Trailer:   https://www.youtube.com/watch?v=shcAvnYp9ow
- Website:   https://github.com/TrenchBroom/TrenchBroom
- Discord:   https://discord.gg/WGf9uve
- Mastodon:  https://mastodon.gamedev.place/@trenchbroom
- Bluesky:   https://bsky.app/profile/trenchbroom.bsky.social
- Video Tutorial Series:  https://www.youtube.com/playlist?list=PLgDKRPte5Y0AZ_K_PZbWbgBAEt5xf74aE
- Manual:    https://trenchbroom.github.io/manual/latest

## Additions in this fork

This fork of [TrenchBroom/TrenchBroom](https://github.com/TrenchBroom/TrenchBroom) adds terrain generation, KVX voxel entity models and live FTEQW Delta sector lighting previews.

- **Terrain shape tool:** Generate editable brush terrain with Diamond-Square, Fault Formation, Hill Algorithm, or Particle Deposition.
- **Sloped and voxel terrain:** Choose triangular slopes or blocky columns, with equal-height rectangular neighbors merged in voxel mode.
- **Terrain controls:** Reproducible seeds, detail, height smoothing, cell size, separate top/side/bottom materials, brush-count previews, and shape-tool grouping.
- **KVX voxel models:** Load full-resolution voxel geometry and embedded palettes for entity previews in the map view and entity browser, including pivot placement and visible-face flags.
- **Voxel model selection:** Correct quad triangulation for model picking.
- **Terrain demo:** A [terrain survey map](demos/terrain_survey/terrain_survey.map), with compiled BSP, lighting, and WAD files in the same directory.

See the [terrain instructions](app/TrenchBroom/resources/documentation/manual/index.md#generating-terrain) for usage. KVX previews require a game configuration and entity definitions referencing your own model assets; the screenshot's Voxel Doom assets are not bundled here.

![Voxel Doom entities displayed in the map view and entity browser](docs/images/voxel-doom-editor.png)

*Voxel Doom editing with KVX entity previews, shown in the user-provided screenshot.*

### Sector lighting for FTEQW Delta

Draw solid brushes to fill the space you want to light. With Quake and `Quake.fgd` selected, right-click the brushes and choose **Create Brush Entity → light_sector**. Set brightness, RGB tint, priority and lightstyle in the Entity inspector. Open **View Options → Renderer** and choose **1 · Sectors only** for an immediate 3D preview. Enable **Animate sector lights** to play the stock Quake patterns.

| Corridor lit | Corridor dark |
| --- | --- |
| ![Lit corridor next to the red armor alcove](app/TrenchBroom/resources/documentation/manual/images/SectorLit.png) | ![The same corridor during a dark frame of lightstyle 10](app/TrenchBroom/resources/documentation/manual/images/SectorDark.png) |

Both screenshots show Delta’s `sectors.map` in mode 2. The corridor flickers while the higher-priority red alcove stays lit. The map and game assets shown here are external to this repository.

See the [sector lighting guide](app/TrenchBroom/resources/documentation/manual/index.md#sector-lighting-for-fteqw-delta) for the three preview modes, a flicker example and instructions for testing in Delta.

## Features
* **General**
  - Full support for editing in 3D and in up to three 2D views
  - High performance renderer with support for huge maps
  - Unlimited Undo and Redo
  - Macro-like command repetition
  - Issue browser with automatic quick fixes
  - Point file support
  - Automatic backups
  - .obj file export
  - Free and cross platform
* **Brush Editing**
  - Robust vertex editing with edge and face splitting and manipulating multiple vertices together
  - Clipping tool with two and three points
  - Scaling and shearing tools
  - CSG operations: merge, subtract, intersect
  - UV view for easy texture manipulations
  - Precise texture lock for all brush editing operations
  - Multiple material collections
* **Entity Editing**
  - Entity browser with drag and drop support
  - Support for FGD and DEF files for entity definitions
  - Mod support
  - Entity link visualization
  - Displays 3D models in the editor
  - Smart entity property editors
* **Supported Games**
  - Quake (Standard and Valve 220 file formats)
  - Quake 2
  - Quake 3 (partial, no patches or brush primitives yet)
  - Hexen 2
  - Daikatana
  - Generic (for custom engines)
  - More games can be supported with custom game configurations


## Releases

Binary builds are available from [releases](https://github.com/kduske/TrenchBroom/releases).

## Compiling

Read [BUILD.md](BUILD.md) for instructions.

# Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for more information.

# Credits
- [Qt](https://www.qt.io/)
- [FreeType](https://www.freetype.org/)
- [FreeImage](https://freeimage.sourceforge.io/)
- [TinyXML](http://www.grinninglizard.com/tinyxml/)
- miniz
- [Assimp](https://www.assimp.org/)
- [Catch2](https://github.com/catchorg/Catch2)
- [CMake](https://cmake.org/)
- [Pandoc](https://www.pandoc.org/)
- Quake icons by [Th3 ProphetMan](https://www.deviantart.com/th3-prophetman)
- Hexen 2 icon by [thedoctor45](https://www.deviantart.com/thedoctor45)
- [Source Sans Pro](https://fonts.google.com/specimen/Source+Sans+Pro) font

## Changes

See [releases](https://github.com/TrenchBroom/TrenchBroom/releases) for latest changes.
