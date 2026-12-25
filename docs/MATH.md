# MATH.md — Mathematics Module (`artha.gfx.math`)

> **Status:** `PROPOSED` native Artha mathematics module (Phase 2). No code implemented yet.  
> **Zero GPU/Platform dependencies:** Usable standalone by applications, headless tests, and future OS components.

---

## 1. Coordinate System & Layout Conventions (Normative)

All ArthaGFX modules and shaders share one explicit, documented convention:

| Property | Convention | Rationale |
|---|---|---|
| **Handedness** | **Right-handed** (`+X` right, `+Y` up, `-Z` forward in view/camera space) | Standard in OpenGL, glTF, Blender, most 3D math libraries |
| **Front-face winding** | **Counter-clockwise (CCW)** | Default in OpenGL and standard exported meshes |
| **Matrix layout** | **Column-major** (`f32[16]`, index `col * 4 + row`) | Matches GLSL `mat4` memory layout directly — upload with `transpose = GL_FALSE` (zero CPU/GPU transpose!) |
| **Vector convention** | **Column vectors** (`clip = P * V * M * vec4(pos, 1.0)`) | Matches GLSL multiplication order naturally |
| **Translation storage** | Column 3: indices `12, 13, 14` (`tx, ty, tz`) | Direct consequence of column-major layout |
| **Angles** | **Radians** everywhere (`deg_to_rad` / `rad_to_deg` helpers provided) | Unambiguous, matches `libm` and shaders |
| **Scalar precision** | **`f32`** for all graphics types (`Vec*`, `Mat*`, `Quat`, bounds) | Matches GPU vertex/uniform layout, half the bandwidth/cache footprint of `f64` |
| **NDC depth range** | **OpenGL: `[-1, +1]`** (`perspective_gl_rh`, `ortho_gl_rh`) | Matches OpenGL 3.3 Core baseline without requiring `GL_ARB_clip_control` |
| **Future Vulkan NDC** | **Vulkan: `[0, +1]`** (`perspective_vk_rh`, `ortho_vk_rh`) + Y-flip handling | Avoids silent depth clipping bugs when Vulkan lands in Jan 2027 (see `UR-04`) |

> **Verified `arthac 0.2.0` detail:** Bare floating-point literals default to `f64`. Every constant and literal inside `artha.gfx.math` **must** carry the `f32` suffix (e.g., `0.0f32`, `1.0f32`, `3.14159265f32`).

---

## 2. Core Types (All `Copy`, `#[repr(C)]`)

| Type | Fields / Layout | Size / Align | Notes |
|---|---|---|---|
| `Vec2` | `f32 x, y` | 8 B / 4 B | UVs, screen coords, 2D physics/UI |
| `Vec3` | `f32 x, y, z` | 12 B / 4 B | Positions, normals, directions (note std140 UBO padding = 16 B!) |
| `Vec4` | `f32 x, y, z, w` | 16 B / 4 B | Homogeneous coords, colors, planes, std140-safe |
| `Mat3` | `f32[9] m` (3 columns × 3 rows) | 36 B / 4 B | Normal matrices, 3×3 rotations (note std140 stores each column as 16 B!) |
| `Mat4` | `f32[16] m` (4 columns × 4 rows) | 64 B / 4 B | Model/View/Projection; matches GLSL `mat4` directly |
| `Quat` | `f32 x, y, z, w` (identity = `0, 0, 0, 1`) | 16 B / 4 B | Gimbal-lock-free rotations, slerp, Mat3/Mat4 conversion |
| `Aabb` | `Vec3 min, Vec3 max` | 24 B / 4 B | Axis-aligned bounding box |
| `Sphere` | `Vec3 center, f32 radius` | 16 B / 4 B | Bounding sphere |
| `Plane` | `Vec3 normal, f32 d` (unit normal, `dot(n, p) + d = 0`) | 16 B / 4 B | Frustum planes & clipping |
| `Frustum` | `Plane[6] planes` (left, right, bottom, top, near, far) | 96 B / 4 B | Extracted from VP matrix (Gribb–Hartmann) |

> **UBO `std140` / `std430` alignment trap:** In GLSL `std140` uniform blocks, `vec3` is aligned to **16 bytes** (same as `vec4`), and each column of `mat3` is padded to **16 bytes**. Always prefer `Vec4` (or explicit `_pad: f32` fields) inside `#[repr(C)]` structs uploaded directly to `std140` UBOs! Documented in `TESTING.md` ABI checks.

---

## 3. Operations Specification

### Vectors (`Vec2`, `Vec3`, `Vec4`)
- Arithmetic: `add`, `sub`, `mul` (component-wise), `scale(f32)`, `neg`, `lerp(a, b, t)`.
- Geometry: `dot`, `cross` (`Vec3`), `length_sq`, `length`, `normalize` (safe `normalize_or_zero` returning `Vec3.zero()` when `length_sq < EPS` to prevent `NaN`!), `distance`, `distance_sq`, `reflect`, `project`.
- Helpers: `zero`, `one`, `unit_x/y/z`, `min`, `max`, `clamp`, `approx_eq(eps)`.

### Matrices (`Mat3`, `Mat4`)
- Constructors: `identity`, `zero`, `from_cols`, `translation(Vec3)`, `scale(Vec3)`, `rotation_x/y/z(f32 rad)`, `rotation_axis_angle(Vec3 axis, f32 rad)`, `from_quat(Quat)`, `from_trs(t, r, s)`.
- Ops: `mul(Mat4)`, `mul_vec4(Vec4)`, `transform_point(Vec3)` (w=1), `transform_dir(Vec3)` (w=0), `transpose`, `determinant`, `inverse` (returns `Option[Mat4]` or `approx_eq` guard when singular — never silently emits `Inf`/`NaN`!).
- `normal_matrix(Mat4) -> Mat3`: inverse-transpose of upper-left 3×3 (safe fallback to upper-left 3×3 for uniform scale fast path).

### Quaternions (`Quat`)
- `identity`, `from_axis_angle`, `from_euler_yxz` (explicit rotation order named!), `normalize`, `conjugate`, `inverse`, `mul` (Hamilton product), `rotate_vec3`, `dot`, `slerp`, `nlerp`, `to_mat3`, `to_mat4`.

### Camera & Projection (`camera.artha`)
- `look_at_rh(Vec3 eye, Vec3 target, Vec3 up) -> Mat4`
- `perspective_gl_rh(f32 fovy_rad, f32 aspect, f32 near, f32 far) -> Mat4` (NDC Z `[-1, +1]`; `near > 0`, `far > near`, `aspect > 0`).
- `ortho_gl_rh(f32 left, f32 right, f32 bottom, f32 top, f32 near, f32 far) -> Mat4`
- `perspective_vk_rh(...) -> Mat4` (NDC Z `[0, +1]`, reserved & unit-tested for Phase 5).
- `ortho_vk_rh(...) -> Mat4`
- `reverse_z` projection variant: evaluate for Phase 4/5 if large-world depth precision is needed in the voxel engine.

### Bounding Volumes (`bounds.artha`)
- `Aabb`: `empty`, `expand_point`, `expand_aabb`, `center`, `extents`, `contains_point`, `intersects_aabb`, `intersects_sphere`, `transform(Mat4)` (fast abs-matrix method).
- `Sphere`: `contains_point`, `intersects_sphere`, `intersects_aabb`.
- `Frustum`: `from_view_proj_gl(Mat4)` (validates `[-1, +1]` Z planes), `intersects_aabb`, `intersects_sphere`.

> **Note:** ArthaGFX provides these general geometric primitives only — spatial data structures, chunk culling loops, and scene frustum managers belong in the application / voxel engine.

---

## 4. Transcendental Math Functions (`libm` Bridge)

`arthac 0.2.0` does **not** currently expose `core.math` intrinsics (`CR-04`). Phase 2 binds standard C `libm` (`-lm`) `f32` functions via `extern "C"`:

- `sqrtf`, `sinf`, `cosf`, `tanf`, `asinf`, `acosf`, `atan2f`, `fabsf`, `floorf`, `ceilf`, `fmodf`, `powf`.

When `CR-04` adds LLVM intrinsics (`llvm.sqrt.f32`, `llvm.fma.f32`, `llvm.fabs.f32`, etc.) to `arthac`, swap those implementations cleanly behind `artha.gfx.math.libm` with zero public API change.

---

## 5. Numerical Precision & Edge-Case Rules

- **Epsilon constants:** `EPS_F32 = 1e-6f32` for approximate equality; `EPS_LEN_SQ = 1e-12f32` for safe normalization.
- **No silent `NaN` propagation in helpers:** `normalize` documents precondition (`length > 0`); `normalize_or_zero` is provided for arbitrary inputs. `inverse` guards near-zero determinant (`|det| < 1e-8f32`).
- **Large-world note:** For vast worlds (e.g., voxel engines far from the origin), applications should keep camera-relative rendering or `f64` world coordinates outside ArthaGFX and pass camera-relative `f32` `Mat4`s into the renderer. Do not bloat `Mat4`/`Vec3` to `f64` globally.
- **In-place / value semantics:** Under `arthac 0.2.0`, `Vec*`/`Mat*` are `Copy` structs. Verify LLVM 23 inlines small `math` functions and eliminates temporary copies in `--opt=o2`/`o3` before introducing `inout` out-param clutter.

---

## 6. Future SIMD Evaluation (Deferred)

Host CPU supports **SSE4.2, AVX, AVX2, FMA**. Do **not** add SIMD intrinsics or inline assembly prematurely:
1. `arthac 0.2.0` does not implement `core.simd` (`STATUS.md`).
2. Benchmark scalar `f32` Artha math under `--opt=o2`/`o3 --target-cpu=native` (LLVM 23 auto-vectorizes well!) against C `-O2` first.
3. Only revisit explicit SIMD when a benchmark proves math is a real CPU hotspot (typically skinning/culling thousands of transforms, not single-camera MVP).
