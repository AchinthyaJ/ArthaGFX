# Math Guide (`artha.gfx.math`)

`artha.gfx.math` is standalone—it has no window or GPU dependencies and works anywhere in Artha.

## Conventions

| Property | Convention |
|---|---|
| Handedness | Right-handed (`+X` right, `+Y` up, `-Z` forward) |
| Winding | Counter-clockwise (CCW) front faces |
| Matrix layout | Column-major (`f32[16]`, matches GLSL `mat4` directly) |
| Vector multiplication | Column vectors (`P * V * M * vec4(pos, 1.0)`) |
| Angles | Radians (`deg_to_rad` / `rad_to_deg` provided) |
| Precision | `f32` (use the `f32` suffix on literals) |
| Clip depth range | OpenGL `[-1, +1]` (`perspective_gl_rh`); Vulkan `[0, +1]` (`perspective_vk_rh`) |

## Types

- **Vectors:** `Vec2`, `Vec3`, `Vec4` — `add`, `sub`, `mul`, `scale`, `dot`, `cross` (`Vec3`), `length`, `length_sq`, `normalize_or_zero`, `distance`, `lerp`, `min`, `max`, `clamp`.
- **Matrices:** `Mat3` (36 B), `Mat4` (64 B) — `identity`, `translation`, `scale`, `rotation_x/y/z`, `from_quat`, `mat4_from_trs`, `mul`, `mul_vec4`, `transform_point`, `transform_dir`, `transpose`, `inverse`.
- **Quaternions:** `Quat` — `identity`, `from_axis_angle`, `from_euler_yxz`, `mul`, `rotate_vec3`, `normalize`, `slerp`, `to_mat3`, `to_mat4`.
- **Camera helpers:** `look_at_rh`, `perspective_gl_rh`, `ortho_gl_rh`, `perspective_vk_rh`, `ortho_vk_rh`.
- **Bounding volumes:** `Aabb`, `Sphere`, `Plane`, `Frustum` (`from_view_proj_gl`, `intersects_aabb`, `intersects_sphere`).

## Example

```python
import artha.gfx.math

Vec3 pos = Vec3.new(0.0f32, 1.0f32, 5.0f32)
Quat rot = Quat.from_euler_yxz(yaw_rad, pitch_rad, 0.0f32)
Mat4 model = mat4_from_trs(Vec3.zero(), rot, Vec3.one())
Mat4 view = look_at_rh(pos, Vec3.zero(), Vec3.unit_y())
Mat4 proj = perspective_gl_rh(deg_to_rad(60.0f32), aspect, 0.1f32, 100.0f32)
Mat4 mvp = proj.mul(view).mul(model)
```

> **GLSL `std140` tip:** In uniform blocks, `vec3` is aligned to 16 bytes. Prefer `Vec4` (or explicit padding) for structs uploaded directly to uniform buffers.
