# RESOURCES.md — Resource Management & Lifetime Safety

> **Status:** `PROPOSED` design baseline (December 25, 2026).  
> **Aligned with:** `arthac 0.2.0` Mutable Value Semantics (`ADR-006`) and actual compiler `Drop` behavior verified in `torsu/crates/artha-ir/src/lib.rs:520-536`.

---

## 1. Safety Goals

ArthaGFX MUST prevent all six classic native graphics bugs:

1. **Double destruction** (e.g., calling `destroy_buffer` twice or `close()` followed by implicit `drop()`).
2. **Use-after-destruction** (drawing with or updating a destroyed buffer/texture/shader/pipeline).
3. **Stale handles** (ABA problem where a newly created resource reuses a freed slot/GL ID).
4. **Invalid context access** (issuing GL calls after `window.close()` or from the wrong thread).
5. **Resource leaks** (forgetting to free GPU objects, shaders, FBOs, GLFW windows, or C buffers).
6. **Wrong destruction order** (destroying GPU resources *after* their required OpenGL context or Vulkan device has already been destroyed).

---

## 2. Why Typed Generation-Checked Handles (and NOT Raw `Drop` Wrappers)

Verified constraints in `arthac 0.2.0`:
- `T[]` growable arrays reject `Drop` element types (`E0412`).
- Fixed arrays `T[N]` lack general array `Drop` support (`STATUS.md`).
- Safe stored references (`&T` / `&mut T`) do not exist (`ADR-006`).
- Therefore, putting a `Drop` struct `Buffer` holding a raw pointer to `Device` is **unsound and unsupported** in `arthac 0.2.0`!

**Solution:**
- `Device` (single-owner, non-`Copy`, implements `Drop`) owns flat slot/generation pools for **every** GPU resource type.
- Public resource references are **tiny 8-byte `Copy` typed handles** containing **no pointers**.
- Destroying `Device` sweeps every pool and deletes all remaining live GL objects deterministically **while the context is still alive**.

```mermaid
flowchart LR
    subgraph Handle["Typed Handle (8 bytes, Copy, #[repr(C)])"]
        S["slot: u32 (pool index)"]
        G["meta: u32 (bits 31..24 = device_id, bits 23..0 = generation)"]
    end

    subgraph Pool["Device Resource Pool"]
        E0["Slot 0: alive=true, gen=3, gl_id=42"]
        E1["Slot 1: alive=false, gen=7, next_free=2"]
        E2["Slot 2: alive=true, gen=1, gl_id=43"]
    end

    Handle -- "O(1) lookup + check: device_id, slot<len, alive, gen" --> Pool
```

### Distinct Handle Types (Prevent Mixing Resource Kinds at Compile Time)

```python
#[repr(C)]
pub struct BufferHandle:
    u32 slot
    u32 meta   // (device_id << 24) | (generation & 0x00FFFFFF)

#[repr(C)]
pub struct TextureHandle:
    u32 slot
    u32 meta

#[repr(C)]
pub struct SamplerHandle:
    u32 slot
    u32 meta

#[repr(C)]
pub struct ShaderHandle:
    u32 slot
    u32 meta

#[repr(C)]
pub struct PipelineHandle:
    u32 slot
    u32 meta

#[repr(C)]
pub struct FramebufferHandle:
    u32 slot
    u32 meta
```

- **Invalid sentinel:** `meta == 0u32` (both `device_id == 0` and `generation == 0`). Zero-initialized handles are **always invalid**.
- **Default framebuffer sentinel:** `FramebufferHandle(slot: 0xFFFFFFFFu32, meta: 0xFFFFFFFFu32)` — clearly distinguished from pool indices (`FramebufferHandle.default()`).
- **Cross-device protection:** `device_id` (`1..255`, assigned monotonically by the shim) prevents accidentally using a handle created on `Device A` against `Device B`.
- **ABA protection:** Every slot starts at `generation = 1`. On destruction, `alive = false` and `generation += 1`. If a slot reaches `generation == 0x00FFFFFF` (~16.7 million create/destroy cycles on a single slot), the slot is **retired permanently** rather than wrapped back to `1`, making stale-handle collisions mathematically impossible!
- **Performance:** Validation is one array bounds check + one integer equality comparison + one `bool` check (single digit nanoseconds, zero heap allocation, no hashing).
- **Memory overhead:** 8 bytes per handle (passes in a single x86-64 GPR under SysV AMD64 ABI).

---

## 3. Ownership & Lifetime Hierarchy

```mermaid
flowchart TD
    GLFW["GLFW Process Init (refcounted in C shim)"]
    WIN["Window (single owner, Drop + idempotent close)"]
    CTX["GL Context (alive table entry window_id + ctx_gen)"]
    DEV["Device / Renderer (single owner, Drop + idempotent close)"]
    POOLS["Resource Pools (Buffers, Textures, Samplers, Shaders, Pipelines, FBOs)"]
    HANDLES["Typed Handles (Copy, zero-cost references)"]

    GLFW --> WIN
    WIN --> CTX
    CTX -. "validated by window_id + ctx_gen" .-> DEV
    DEV --> POOLS
    POOLS -. "issued to app" .-> HANDLES
```

### Verified `arthac 0.2.0` `Drop` Behavior (Critical Subtlety!)

Directly verified in `torsu/crates/artha-ir/src/lib.rs:520-536`:
1. **Block locals** drop in **reverse declaration order**.
   - Declaring `Window window` **before** `Renderer renderer` automatically drops `renderer` first (deleting all GL resources while the context is still valid) and `window` second (destroying the GL context)!
2. **Struct fields** drop in **forward declaration order**, and **`struct.drop()` runs BEFORE field drops**.
   - Therefore, any composite struct owning both a `Device` and a `Window` (if `UR-01` selects `sink Window`) **must** explicitly close/destroy `Device` resources inside the outer `drop(inout self)` before `Window`'s `drop()` executes!
3. **Explicit `close()` + implicit `drop()`:**
   - Every owning resource (`Window`, `Device`, `Renderer`) holds an `alive: bool` flag (or `window_id == 0`).
   - Calling `close()` destroys native handles and clears the flag.
   - A second `close()` or the subsequent scope-exit `drop()` sees `alive == false` and returns immediately (guaranteed idempotent).

### What Happens If a User Closes `Window` BEFORE `Renderer`?

- Under the default separate-`Window` design (`API.md`, pending `UR-01` approval):
  1. `window.close()` marks `window_id` dead in `artha_gfx_shim.c`'s alive table and destroys the GLFW window + GL context.
  2. Any subsequent GPU call on `renderer` checks `shim_context_alive(renderer.window_id, renderer.ctx_gen)` **first**.
  3. It sees `false`, refuses to call any `gl*` function, and returns `Err(GfxError.ContextDestroyed)` (or skips safely in `close()`/`drop()` with a Dev warning).
  4. **Result:** Zero crash, zero UB, zero invalid GL context call.

> **Honest limitation:** In the separate-`Window` model, destroying `window` early prevents `renderer` from calling `glDelete*` — so driver-side GL resources attached to that dead context are reclaimed by the OS/driver when the context terminates rather than explicitly deleted. Proper ordering (`renderer.close()` then `window.close()`, or declaring `window` before `renderer`) always deletes every object explicitly and cleanly. See `UR-01` in [DECISIONS.md](DECISIONS.md) for the compile-time-safe `sink Window` alternative.

---

## 4. Dependency & Attachment Rules

| Scenario | Policy |
|---|---|
| Destroying a `Shader` still referenced by a live `Pipeline` | In OpenGL, deleting a linked program only flags it for deletion until unbound (`glDeleteProgram` is refcounted by driver). In ArthaGFX pools, track `ref_count: u32` per `Shader` (increment on `create_pipeline`, decrement on `destroy_pipeline`) or reject with `InvalidArgument` / defer GL deletion until `ref_count == 0` so behavior is deterministic and consistent with Vulkan! **Default policy:** refcount inside `Device` pool; handle becomes invalid immediately, underlying GL program deletes when `ref_count == 0`. |
| Destroying a `Texture` attached to a live `Framebuffer` | In Phase 2, track attachment links or require destroying the FBO before/with its owned attachment textures (Dev check warns/errors if still attached). `RenderTarget` manages both together cleanly. |
| Destroying a `Buffer` still bound in `GlState` | `destroy_buffer` immediately clears matching entries in `GlState` (`bound_array_buf`, `bound_element_buf`, `bound_ubo`, VAO cache) **before** calling `glDeleteBuffers` — prevents OpenGL ID-reuse cache confusion! |
| Destroying `Device` with live resources remaining | Sweep pools in safe order: **Framebuffers → Pipelines → Shaders → Samplers → Textures → Buffers**. Clear `GlState`. Mark `Device` closed. |

---

## 5. Thread-Affinity Rules

- `arthac 0.2.0` has **no** `Send`/`Sync`, **no** `std.thread`, **no** `core.atomic`, and **non-atomic** `str` reference counting.
- Every `Window`, `Device`, `Renderer`, and pool mutation MUST execute on the thread that created the context.
- Debug builds record `owner_thread_id` (via `pthread_self()` / `gettid()` in shim) on `Window` and `Device`, checking it on entry to fail loudly with `GfxError.WrongThread` if ever called from a foreign thread (e.g., from C or future Artha threading).

---

## 6. CPU & GPU Memory Accounting

Track deterministic lightweight counters inside `Device` (zero allocation, `u64` fields):
- `live_buffers`, `live_textures`, `live_samplers`, `live_shaders`, `live_pipelines`, `live_framebuffers`.
- `total_created_*`, `total_destroyed_*` (enables leak assertions: at `close()`, `live_* == 0`!).
- `estimated_gpu_buffer_bytes`, `estimated_gpu_texture_bytes` (note: **CPU-tracked requested bytes**, not driver-reported physical VRAM — drivers align/pad/compress internally; disclosed honestly in [BENCHMARKS.md](BENCHMARKS.md)).

---

## 7. Future Vulkan Compatibility

In Phase 5 (Vulkan):
- The **exact same** 8-byte typed handles and slot/generation pools remain valid.
- Calling `destroy_buffer(h)` invalidates the handle generation **immediately**, removes the pool slot from active lookups, and pushes the underlying `(VkBuffer, MemAlloc)` onto the backend's deferred-deletion queue tagged with the current frame fence value.
- Artha application code and high-level `Mesh`/`Material`/`RenderTarget` designs do not change.
