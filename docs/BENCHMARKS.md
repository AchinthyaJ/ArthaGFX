# BENCHMARKS.md — Reproducible Benchmarking Framework

> **Status:** `PROPOSED` benchmarking specification (December 25, 2026). **No benchmarks have been run yet** (library not implemented).

---

## 1. Purpose

Measure ArthaGFX's real performance and **explicitly quantify the overhead introduced by ArthaGFX** compared to matched, direct C/OpenGL implementations on identical workloads, shaders, geometry, resolution, and driver settings.

Never claim zero overhead or cherry-pick runs without measurements.

---

## 2. Benchmark Workloads

Each workload lives in **both** `benchmarks/artha/<name>/` and `benchmarks/ref_c_gl/<name>/` (identical GLSL shaders, identical vertex/index bytes, identical resolution `1280×720`, identical GL 3.3 Core settings):

| ID | Workload | What It Stresses | Key Metric |
|---|---|---|---|
| `BM-01` | Window creation & startup | GLFW init, GL context creation, GL loader, cap probe, time-to-first-frame | Startup wall ms, peak RSS |
| `BM-02` | Clear + empty triangle | Fixed per-frame ArthaGFX + shim + swap overhead | CPU frame time (µs), GPU time |
| `BM-03` | Indexed cube (single & 1,000 draws) | `glDrawElementsBaseVertex`, shader/UBO updates, state-cache diffing | CPU frame time, draw calls/ms |
| `BM-04` | Large geometry batch | Static VBO/EBO throughput (e.g., 1M triangles) | GPU frame time, memory bytes |
| `BM-05` | Instanced rendering | 10k / 100k instanced cubes with per-instance transform/color buffer | CPU vs GPU time, FPS |
| `BM-06` | Dynamic buffer uploads | Streaming 1 MB / 8 MB / 32 MB vertex data per frame (`SubData` vs orphan vs persistent map) | Upload ms, effective GB/s |
| `BM-07` | Texture uploads | 256², 1024², 2048² RGBA8 create + sub-image update + mipmap gen | Upload ms, estimated VRAM |
| `BM-08` | Shader compilation | Compiling/linking N `#version 330 core` shader pairs | Total/per-shader ms |
| `BM-09` | Resource create/destroy churn | 10,000 buffer/texture/shader create+destroy cycles (pool & handle overhead) | Total ms, leak count == 0 |
| `BM-10` | Large synthetic voxel scene | Pre-built synthetic chunk meshes (vertex/index buffers generated offline — **no** voxel meshing inside ArthaGFX!) to stress realistic draw/batch/memory patterns | p50/p95/p99 frame time, VRAM, draw calls |

---

## 3. Metrics Collected

| Metric | How Measured | Caveats / Honesty Notes |
|---|---|---|
| **CPU frame time** | `CLOCK_MONOTONIC` (`monotonic_ns`) around CPU work (excluding swap blocking when VSync on; full loop when VSync off) | Report both submit time and total frame wall time |
| **GPU frame time** | Ring of 3–4 `GL_TIME_ELAPSED` timer queries (`has_timer_query`) | Report `N/A` if unsupported; never stall pipeline to read |
| **Average FPS** | `frame_count / total_wall_seconds` | Secondary metric; prefer frame times (linear!) |
| **Median (p50), p95, p99 frame times** | Sorted array of N ≥ 1,000 steady-state frames after warmup | Exposes stutter, spikes, and driver jitter |
| **CPU utilization** | `getrusage(RUSAGE_SELF)` (`utime + stime`) / wall time | Disclose single-core vs multi-core % |
| **Peak process memory (RSS)** | `getrusage` `ru_maxrss` / `/proc/self/status` `VmHWM` | Measured in MiB |
| **GPU memory usage** | CPU-tracked requested bytes (`estimated_gpu_*_bytes`) + optional driver query (`GL_NVX_gpu_memory_info` on NVIDIA) | Always label CPU-tracked vs driver-reported VRAM explicitly! |
| **Draw-call count** | `Device` counter (and matching C counter) | Must match reference C workload exactly |
| **Resource allocation count** | `Device` create/destroy counters + steady-state CPU heap alloc counter | Target 0 heap allocs during steady-state loop |
| **Startup time** | Process start → first completed swap | Cold & warm (driver shader cache) noted separately |

---

## 4. Controlled Measurement Protocol

1. **Warmup:** Discard first **120 frames** (or 1 second) before recording metrics to settle driver pipelines, GPU clocks, and shader caches.
2. **Sample count:** Record at least **1,000 steady-state frames** (or 10 seconds) per run; repeat **3 runs** and report median-of-runs + raw range.
3. **VSync control:** Benchmark CPU/GPU throughput with **VSync OFF** (`glfwSwapInterval(0)`). Separately verify frame pacing with VSync ON if testing desktop smoothness.
4. **Hardware & environment disclosure (mandatory in every report):**
   - Exact GPU selected (`GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`) — **never mix Intel UHD and Quadro P620 results!**
   - Display backend (`Wayland` vs `X11`, `EGL` vs `GLX`) and compositor (Hyprland).
   - Driver versions (Mesa `26.2.6-arch3.1` / NVIDIA `580.196.07`), kernel (`7.3.4-1-cachyos`).
   - Compiler & flags (`arthac 0.2.0 --opt=o2` vs `--opt=o3`; `clang 23.1.5 -O2` vs `-O3`; `--target-cpu`).
   - CPU governor / power profile / thermal state (note laptop throttling on i7-10850H if observed!).
   - Resolution (`1280×720` physical pixels — confirm HiDPI scale did not silently make framebuffer `2560×1440`!).
   - Resolution of timer & VSync state.
5. **Fairness rules:**
   - Use identical C/GL state caching or disclose explicitly if the C baseline omits state diffing.
   - Checksum / screenshot-verify that ArthaGFX and the C reference render identical pixels before recording timings.

---

## 5. Planned Output Format (`benchmarks/results/<date>_<gpu>.md`)

Every benchmark report records:
- Machine & driver header block (auto-dumped by capture script).
- Per-workload side-by-side table: `C/GL Reference | ArthaGFX | Overhead (ms / %)` with `p50`, `p95`, `p99`, `GPU ms`, `RSS MiB`, `Draws`, `Allocs`.
- Raw CSV/JSONL files retained for reproducibility and regression diffing across commits.
