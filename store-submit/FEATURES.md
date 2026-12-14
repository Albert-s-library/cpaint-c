# PixelStudio feature reference

The canonical store copy is in `apps/pixelstudio.yml` (`description` and `longDescription`).
This file is a short feature checklist kept for review.

- Two 8-bit alpha layers: show, hide, clear, merge, swap; paper-aware erase
- Brush size 1-16, spacing, opacity ceiling, flow; transparent colour and opacity 0 erase
- Optional selective anti-aliasing and two dithering modes (including 8x8 four-level)
- Quadratic-smoothed strokes with a queue that never drops samples
- Line, square, circle, rectangle, ellipse and Bezier pen with draggable handles
- Selection: move, copy, cut, delete, paste
- Zoom 2x / 3x / 4x / 6x / 8x / 16x, pixel grid from 6x
- 8 undo and redo steps; layer operations and whole shapes undo as one step
- Save/load .cpc projects, BMP import (1/4/8/16/24/32 bpp, palettes, any size), 24-bit BMP export
- Status box plus full-screen menu with layer thumbnails and battery gauge

Requirements: CASIO ClassPad II (fx-CP400), HollyHock-3, `pixelstudio.hh3` in the storage root.
