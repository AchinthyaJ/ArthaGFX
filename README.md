# ArthaGFX

A general-purpose, high-performance, Artha-first graphics library designed for 3D games, voxel engines, desktop applications, custom OS components, visualization tools, and future native Artha ecosystem software.

> **Honest Status (December 25, 2026): Phases 1, 2 & 3 — `IMPLEMENTED` & Verified.**  
> Core OpenGL 3.3+ rendering, `artha.gfx.math`, typed 8-byte generation-checked handles, `GlPools`, shadowed `GlState` cache, high-level helpers, instancing, dynamic upload modes (`SubData` / `Orphan` / `Persistent`), GPU timer ring (`GL_TIME_ELAPSED`), CPU geometry batching (`VertexBatchP3N3U2`), matched `BM-01..BM-10` benchmarks vs direct C/OpenGL, ASan/UBSan ABI test, and Phase 1–3 real-OpenGL integration/stress tests all pass on **both Intel UHD (Wayland/EGL, GL 4.6) and NVIDIA Quadro P620 (`prime-run` X11/GLX, GL 3.3)**. See [2026-12-25_phase3.md](benchmarks/results/2026-12-25_phase3.md). Phase 4 (independent voxel engine) and Phase 5 (Vulkan, Jan 2027) are next.

---

## Vision & Priorities

1. High rendering performance on modest hardware as well as dedicated GPUs.
2. Low CPU and GPU memory overhead with zero steady-state render-loop allocations.
3. Predictable, generation-checked resource ownership matching Artha's Mutable Value Semantics.
4. Clean, beginner-friendly high-level APIs paired with a precise low-level graphics core.
5. Extensible backend architecture without premature over-abstraction.
6. Maximum practical implementation in Artha (minimal C glue only where `arthac 0.2.0` requires it).
7. Reliable native interoperability (x86-64 Linux, Wayland & X11).

**Scope boundary:** ArthaGFX is a **graphics library, not a game engine**. Scene graphs, ECS, physics, audio, asset importers, and voxel meshing/chunking/culling belong in applications built on top of ArthaGFX.

---

## Architecture at a Glance

```text
Applications (3D Games, Voxel Engines, Desktop Apps, OS UI, Viz)
  -> High-Level Rendering API  (artha.gfx / artha.gfx.render)
  -> Graphics Core             (artha.gfx.core)
  -> Graphics Backend          (artha.gfx.backend.gl  [Vulkan planned Jan 2027])
  -> Native Graphics API       (OpenGL 3.3+ Core, optional 4.2-4.6 fast paths)
  -> GPU

Shared independent layers:
  - Platform Layer (artha.gfx.platform — GLFW 3.5+, Wayland/X11)
  - Mathematics    (artha.gfx.math — standalone f32 right-handed column-major)
```

---

## Implementation Status

| Component | Status |
|---|---|
| Architecture & specification docs (14 files) | `IMPLEMENTED` |
| Compiler capability audit (`arthac 0.2.0`, `32f42b3`) | `IMPLEMENTED` (verified locally) |
| Minimal C glue (`native/artha_gfx_shim.{h,c}`) | `IMPLEMENTED` (Phase 1 + Phase 2 GL 3.3+ entry points) |
| Platform layer (GLFW 3.5+, Wayland/X11) | `IMPLEMENTED` (Phase 1 subset) |
| Mathematics module (`artha.gfx.math`) | `IMPLEMENTED` (Vec2/3/4, Mat3/4, Quat, Aabb/Sphere/Frustum, GL/VK projections) |
| Graphics core (`artha.gfx.core`) | `IMPLEMENTED` (typed 8B handles, descriptors, `BackendCaps`, `FrameStats`) |
| OpenGL 3.3+ Core backend (`artha.gfx.backend.gl`) | `IMPLEMENTED` (pools, `GlState`, timer ring, persistent/orphan uploads, instancing, SSBOs, FBOs, `native`) |
| High-level rendering helpers (`artha.gfx.render`) | `IMPLEMENTED` (`Camera`, `Mesh`, `Material`, `RenderTarget`, `VertexBatchP3N3U2`) |
| Examples (`01_clear`, `02_triangle`, `03_cube`) & tests | `IMPLEMENTED` (unit + ABI ASan/UBSan + Phase 1–3 real GL on Intel UHD & Quadro P620) |
| Benchmark suite vs direct C/OpenGL (`BM-01..BM-10`) | `IMPLEMENTED` ([2026-12-25_phase3.md](benchmarks/results/2026-12-25_phase3.md)) |
| Null backend (headless core tests) | `DEFERRED` (optional; not required so far) |
| Vulkan backend | `DEFERRED` (target Jan 2027; pre-flight verified — see [docs/VULKAN.md](docs/VULKAN.md)) |
| OpenGL ES / Software / WebGPU backends | `DEFERRED` (future evaluation) |

---

## Verified Toolchain Baseline

- **Artha compiler:** `arthac 0.2.0` (`llvm-23.1.5-c-api`, tag `v0.2.0`, commit `32f42b3`).
- **Host:** Intel Core i7-10850H, NVIDIA Quadro P620 (4 GB VRAM, driver `580.196.07`), Intel UHD Graphics (Mesa `26.2.6-arch3.1`), 32 GB RAM, Linux `7.3.4-1-cachyos` (Wayland / Hyprland).
- **Native deps:** GLFW `3.5.1`, GLVND `libGL.so.1`, `libEGL.so.1`, Wayland `1.26.0`, X11 `1.8.14`, Vulkan loader `1.4.363`, `glslc`, `glslangValidator`, `spirv-val`, `clang 23.1.5`, `gcc 16.2.1`, `mold`.

---

## Documentation Index

| File | Contents |
|---|---|
| [AGENTS.md](AGENTS.md) | Mandatory development rules, Artha-first policy, compiler constraints, testing gates |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Layered architecture, module layout, Mermaid diagrams, verified `arthac 0.2.0` matrix |
| [docs/API.md](docs/API.md) | Public high-level & low-level APIs, target vs real `arthac 0.2.0` syntax, errors |
| [docs/PLATFORM.md](docs/PLATFORM.md) | GLFW 3.5+ integration, Wayland/X11, HiDPI, input, event ring buffer |
| [docs/OPENGL.md](docs/OPENGL.md) | OpenGL 3.3+ Core backend, custom loader, caps, state cache, optimizations |
| [docs/VULKAN.md](docs/VULKAN.md) | Future January 2027 Vulkan backend architecture & seams |
| [docs/RESOURCES.md](docs/RESOURCES.md) | Ownership, 8-byte typed generation-checked handles, pools, lifetimes, thread affinity |
| [docs/MATH.md](docs/MATH.md) | `f32` right-handed column-major math module, GL/VK projections, `libm` bridge |
| [docs/PERFORMANCE.md](docs/PERFORMANCE.md) | Performance principles, provisional budgets, profiling strategy |
| [docs/BENCHMARKS.md](docs/BENCHMARKS.md) | Reproducible `BM-01..BM-10` workloads & C/OpenGL comparison protocol |
| [docs/TESTING.md](docs/TESTING.md) | Unit, ABI, null-backend evaluation, real-GL integration, stress & leak tests |
| [docs/DECISIONS.md](docs/DECISIONS.md) | `ADR-GFX-001..012` + `UR-01..UR-07` unresolved decisions awaiting approval |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Dependency-ordered Phases 1–5 & minimum path to first triangle |
