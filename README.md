# Classic 90s Windows 95 / 98 3D Maze Screensaver (16:9 Widescreen)

A faithful Windows port of Microsoft's classic **3D Maze** screensaver (`ssmaze.scr`) from the Windows NT 4.0 SDK, patched so it looks and plays correctly on modern PCs.

This project is based on the [Windows NT 4.0 screensaver SDK sources](https://github.com/ecumber/winnt4sdk-screensavers) (originally from the 1996 Microsoft SDK). The original maze, textures, sprites, settings dialog, rat, smiley, OpenGL logo, floating shapes, and overlay map are all kept. The changes below fix problems that show up on Windows 10/11 and modern GPUs (tested against a 1440p 16:9, 240 Hz setup).

The original 3D Maze screensaver and its assets are © Microsoft Corporation. This repository is an independent patch of the publicly released SDK sample source and is not affiliated with or endorsed by Microsoft.

## What was wrong with the original `.scr`

- The 3D view used `gluPerspective(..., 1, ...)` — a **square** aspect ratio — so a 16:9 monitor looked like stretched or letterboxed 4:3.
- "Full Screen" (`TurboMode`) drew into a **320×200** buffer and stretched it. That stretch path is unreliable on modern Windows and NVIDIA drivers, and often leaves a small 4:3 picture with black bars.
- Wall, floor, ceiling, and sprite textures used **8-bit paletted OpenGL** (`GL_EXT_paletted_texture`). Current GPUs do not implement this reliably, which is why walls can turn into the grey ceiling tile, or the rat / smiley / OpenGL logo can go white or blocky.
- Movement is one maze step per draw. On a 240 Hz display, an uncapped or 60 Hz step loop races through the maze (~2.5–3× the classic speed).

## Fixes in this build

1. **True 16:9 (Hor+)** — the projection uses the real window aspect `(width / height)`, so 2560×1440 (and any other aspect) is a wider native view, not stretched 4:3 and not letterboxed.
2. **Native-resolution Full Screen** — with Full Screen checked, the maze renders at the actual desktop resolution instead of stretching 320×200. Windowed / size-slider (floater) mode still works.
3. **RGBA textures for modern GPUs** — paletted `TEX_A8` / `GL_COLOR_INDEX` uploads are expanded to `GL_BGRA` / `GL_RGBA`. Transparency on the start button, smiley, and OpenGL logo is preserved. Psychedelic / animated textures still cycle by rotating the palette in software and re-uploading. Each surface uses its own texture object so walls no longer swap with the ceiling.
4. **Classic speed, high frame rate** — maze logic (walking, turning, flipping, rats, spinning objects, palette animation) runs at a fixed **22 steps per second**, matching the classic Windows 95 / NT 4 feel (~0.82 s to cross a cell or complete a 90° turn). Each displayed frame **interpolates** between the previous and current logic states, and the render loop is vsync-locked so the picture stays silky at the monitor refresh (up to 240 Hz). Drawing is never throttled down to 22 FPS.

5. **No pop-in at the screen edges (v1.0.2)** — the 1996 renderer only raycast a 90° cone, which covers a 4:3 picture; on 16:9 (≈121° wide) or ultrawide the walls, corners, and sprites at the left/right edges popped in late. The maze is now drawn whole every frame with a 24-bit depth buffer (it is only 12×12 cells), using the interpolated camera, so nothing can pop in at any aspect ratio. A 360° fine-ray fallback is kept for drivers without a depth buffer.
6. **Crisp motion at 240 Hz (v1.0.2)** — the frame is fully cleared every refresh (stale back-buffer pixels at the uncovered edges were smearing as ghost trails), textures use trilinear mipmaps with 16× anisotropic filtering so distant bricks no longer crawl and shimmer (close-up texels stay sharp, nearest-neighbor magnification as in the original), and the 1996 GL-version check that disabled texture objects on modern drivers ("4.6.0" is not "1.1") is fixed.
7. **Steady, faithful gray rocks (v1.0.2)** — the spinning maze-flipping polyhedra no longer flicker or shake against nearby walls (depth-tested instead of painter-sorted), stay interpolated with the camera, and are drawn with explicitly pinned state so they keep the original NT 4 look: untextured, flat-shaded gray with the default GL material lit by the maze light.

The original **Maze Setup** dialog (`ssmaze.scr /c`, or Settings in Screen Saver Settings) is unchanged: wall / floor / ceiling textures (including custom 128×128 BMPs), Full Screen, Size, overlay map, rat, and image quality.

## Install (Windows 10 / 11)

1. Download `ssmaze.scr` from the [latest Release](https://github.com/rac08241988/Windows-95-3D-Maze-Screensaver/releases).
2. Copy it to `C:\Windows\System32\ssmaze.scr` (replaces the old 32-bit Windows 2000 file if you already had one there). You will need administrator permission.
3. Open **Screen Saver Settings** (Settings → Personalization → Lock screen → Screen saver, or run `control desk.cpl,,@screensaver`).
4. Choose **3D Maze**, click **Settings** if you want to tweak it, then **Preview**.

Your previous settings in `control.ini` (including the VirtualStore copy under your user profile) are still used. For Full Screen at 16:9, leave **Full Screen** checked — that now means "fill the monitor at native resolution."

To uninstall, restore your backup copy of `ssmaze.scr`.

## Build from source (Visual Studio 2022)

A 32-bit static (`/MT`) build is the drop-in replacement for the classic `C:\Windows\System32\ssmaze.scr` and can still read the old `control.ini` settings.

On a machine with Visual Studio 2022 Build Tools (v143) or later:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-ssmaze.ps1
```

The compiled screensaver is written to `release-bin\ssmaze.scr`.

You can also open `winnt4sdk-screensavers.sln` and build the **MAZE** project, configuration **Release|Win32**.

## Changelog

- **v1.0.2** — Draw the whole maze with depth testing (no wall/corner/sprite pop-in at 16:9 or ultrawide edges); full clear every frame; trilinear mipmaps + anisotropic filtering; texture objects re-enabled on modern GL; GPU (non-GDI) pixel format with 24-bit depth preferred; gray polyhedra steady and faithful to the original look.
- **v1.0.1** — Maze logic at the classic 22 steps/sec with display-rate interpolation (smooth at 240 Hz).
- **v1.0.0** — 16:9 Hor+ projection, native-resolution Full Screen, RGBA textures for modern GPUs.

## Tested On

- CPU: AMD Ryzen 7 5800X3D
- GPU: NVIDIA GeForce RTX 3070 Ti (8 GB)
- RAM: 32 GB dual-channel
- Storage: NVMe SSD
- OS: Windows and AtlasOS
- Graphics APIs: Vulkan and OpenGL
- Display: 2560×1440 (16:9) at 240 Hz

## License and credits

- Original screensaver source and textures: Microsoft, Windows NT 4.0 SDK (1996).
- SDK sources made buildable with modern Visual Studio: [ecumber/winnt4sdk-screensavers](https://github.com/ecumber/winnt4sdk-screensavers).
- Widescreen, RGBA texture, native-resolution, and 240 Hz pacing patches: this repository.
