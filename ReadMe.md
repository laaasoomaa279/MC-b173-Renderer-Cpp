# MC-b173-Renderer-Cpp

We create an independent modern graphics and chunk meshing engine, with no external library dependencies. Designed for **OpenGL 3.3 Core** + **Lock-Free CPU Meshing** + **Smooth Lighting (AO)** + **Sky / Weather** + **2D HUD**. By **C++20**. This layer is exposed via a pure C **ABI** (defined in the file `renderer.h`)

This repository serves as the foundational visual and hardware-accelerated presentation boundary for a modular reconstruction of **Minecraft Beta 1.7.3**

Its purpose is to consume raw chunk arrays, flat block visual styles, and texture pixels behind an immutable, zero-dependency C interface, executing frustum culling, ambient occlusion interpolation, animated texture patching, and batched 2D/3D passes without leaking any OpenGL headers, window handles, or C++ STL containers into the rest of the engine

## 1. To understand

This Module is an isolated and closed module, it doesn't contain **window creation**, **disk I/O**, **image decoding**, **physics**, **world simulation**, or **third-party libraries**, that means no GLAD, GLEW, GLFW, SDL, GLM, or `<GL/gl.h>`

### What is Inside (`src/`)
* **Minimal 3D Math & Frustum Culling (`math.cpp`):** From-scratch column-major `Mat4` transformations (perspective, orthographic, view), camera Euler trigonometry, and 6-plane Gribb-Hartmann frustum extraction with conservative AABB intersection tests.
* **OpenGL 3.3 Core Loader & Shaders (`gl_loader.cpp`):** Local function table loader driven by an injected symbol resolver (`rn_gl_proc_fn`), self-contained compilation of GLSL 330 core shader pipelines (world, sky/weather, boxes, and UI), cached uniform lookups, and raw texture management with sub-tile patching (`rn_tex_patch`).
* **Non-Cube Models & Ambient Occlusion (`mesher_blocks.cpp`):** Directional face shading, 4-corner smooth lighting interpolation with quad diagonal flipping to eliminate AO distortion, and specialized geometry emitters for all 18 non-cube b173 shapes (crosses, crops, torches, stairs, slabs, fences, ladders, levers, cactus, beds, repeaters, doors, and pistons).
* **Lock-Free CPU Chunk Mesher (`mesher_chunk.cpp`):** 100% thread-safe 16x128x16 block traversal across a 3x3 neighbor window, performing hidden face culling and splitting output geometry into tightly packed 24-byte vertex streams (solid/cutout vs. translucent water/ice).
* **GPU Chunk Cache & World Pass (`gpu_world.cpp`):** Dynamic VAO/VBO allocation and replacement per chunk coordinate, distance-sorted chunk rendering (front-to-back for opaque early-Z, back-to-front for translucent blending), and VRAM telemetry tracking.
* **Atmosphere, Celestial & Selection Pass (`sky_fx.cpp`):** Dynamic day/night sky dome gradients, sunrise/sunset glow, sun/moon billboards, celestial stars, scrolling cloud geometry, heightmap-clipped rain and snow curtains, and black wireframe selection AABB with progressive block-breaking crack overlays (`0..9`).
* **Entities & First-Person Hand (`boxes_hand.cpp`):** Batched oriented textured cube and camera-facing billboard emitters for mobs, items, TNT, and particles, plus first-person arm/tool/block rendering with walk bobbing and swing animations.
* **Batched 2D HUD & Font Engine (`ui_hud.cpp`):** Dynamic orthographic batching for GUI panels, crosshairs, hearts, armor, and hotbar slots, isometric 3D block icon projection, and classic bitmap text rendering with `§0..§f` formatting codes and drop shadows.
* **C11 ABI Entry Points (`api.cpp`):** Safe lifecycle management (`rn_create` / `rn_destroy`), thread-local error capture (`rn_last_error`), live options toggling, and top-down framebuffer capture for screenshots.

### What is Excluded
* ANYTHING RELATED TO PLATFORM/STORAGE/PHYSICS/WORLDSIM/.. AND DOESN'T HELP IN RENDERER-ONLY FEATURES

## 2. Verification & Screenshots

| High-Res Daytime Horizon & Biome Tints (`test_inspect.exe`) | Smooth Lighting & Ambient Occlusion Night Pass (`test_inspect.exe`) |
| :---: | :---: |
| ![Daytime Render](Screenshots/pic1.png) | ![Night AO Render](Screenshots/pic2.png) |

| Weather Curtains & Heightmap Clipping (`test_inspect.exe`) | Batched 2D HUD, 3D Block Icons & Text (`test_inspect.exe`) |
| :---: | :---: |
| ![Weather Render](Screenshots/pic3.png) | ![HUD and Text Render](Screenshots/pic4.png) |

> **NOTE:** This project is an independent "clean-room" reconstruction and does not include any copyrighted assets belonging to Mojang Studios or Microsoft

## 3. Module Structure

The codebase contains **11 focused, single-responsibility files** (1 public C header and 10 internal C++20 implementation files):

```text
MC-b173-Renderer-Cpp/
├── include/
│   └── renderer.h
├── Screenshots/
├── src/
│   ├── internal.hpp
│   ├── math.cpp
│   ├── gl_loader.cpp
│   ├── mesher_blocks.cpp
│   ├── mesher_chunk.cpp
│   ├── gpu_world.cpp
│   ├── sky_fx.cpp
│   ├── boxes_hand.cpp
│   ├── ui_hud.cpp
│   └── api.cpp
├── tests/
│   ├── test_c_abi.c
│   ├── test_mesher.cpp
│   └── test_inspect.cpp
├── CMakeLists.txt
└── README.md
```
# 4. Build & Run
Requires CMake 3.21+, Ninja (or MinGW Makefiles), and MinGW-w64 (g++ C++20 / gcc C11).
```Powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure -V
.\build\test_inspect.exe --auto
```