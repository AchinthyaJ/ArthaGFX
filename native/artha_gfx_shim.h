#ifndef ARTHA_GFX_SHIM_H
#define ARTHA_GFX_SHIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Minimal C glue for ArthaGFX (arthac 0.2.0 baseline).
 *
 * Strictly scoped ONLY to features unavailable in arthac 0.2.0:
 *   1. Refcounted GLFW init/terminate + error callback buffer.
 *   2. Fixed window-alive/thread-affinity table for context safety guards.
 *   3. GLFW C callbacks -> fixed 1024-entry ring buffer polled from Artha.
 *   4. OpenGL 3.3+ Core function loading via glfwGetProcAddress + direct C wrappers.
 *   5. Optional GL_KHR_debug callback -> fixed message ring buffer.
 *
 * Forbidden here: resource pools, handle tables, rendering state machines,
 * math, camera logic, mesh building, shader caching, or batching.
 */

#define AGFX_MAX_WINDOWS        16u
#define AGFX_EVENT_QUEUE_CAP    1024u
#define AGFX_DEBUG_QUEUE_CAP    64u
#define AGFX_ERROR_BUF_CAP      512u
#define AGFX_DEBUG_MSG_CAP      256u

enum {
    AGFX_EV_NONE               = 0u,
    AGFX_EV_WINDOW_RESIZED     = 1u,
    AGFX_EV_FB_RESIZED         = 2u,
    AGFX_EV_CLOSE_REQUESTED    = 3u,
    AGFX_EV_KEY                = 4u,
    AGFX_EV_CHAR               = 5u,
    AGFX_EV_MOUSE_BUTTON       = 6u,
    AGFX_EV_CURSOR_POS         = 7u,
    AGFX_EV_SCROLL             = 8u,
    AGFX_EV_FOCUS              = 9u,
    AGFX_EV_CURSOR_ENTER       = 10u
};

enum {
    AGFX_PLATFORM_ANY     = 0,
    AGFX_PLATFORM_WAYLAND = 1,
    AGFX_PLATFORM_X11     = 2
};

/* 40 bytes, #[repr(C)] layout mirrored verbatim in artha.gfx.platform.glfw_ffi */
typedef struct AgfxRawEvent {
    uint32_t window_id;
    uint32_t kind;
    int32_t  i0;
    int32_t  i1;
    int32_t  i2;
    int32_t  i3;
    double   d0;
    double   d1;
} AgfxRawEvent;

/* 12 bytes */
typedef struct AgfxWindowInfo {
    uint32_t window_id;
    uint32_t ctx_gen;
    int32_t  ok;
} AgfxWindowInfo;

/* 16 bytes (Phase 1 compat) */
typedef struct AgfxGlInfo {
    int32_t major;
    int32_t minor;
    int32_t has_khr_debug;
    int32_t has_timer_query;
} AgfxGlInfo;

/* 88 bytes, #[repr(C)] capability & limit snapshot queried at Device creation */
typedef struct AgfxGlCaps {
    int32_t major;
    int32_t minor;
    int32_t has_dsa;
    int32_t has_buffer_storage;
    int32_t has_tex_storage;
    int32_t has_attrib_binding;
    int32_t has_base_instance;
    int32_t has_ssbo;
    int32_t has_mdi;
    int32_t has_khr_debug;
    int32_t has_timer_query;
    int32_t has_anisotropy;
    int32_t has_clip_control;
    int32_t max_texture_size;
    int32_t max_texture_units;
    int32_t max_ubo_size;
    int32_t max_ubo_bindings;
    int32_t ubo_offset_align;
    int32_t max_vertex_attribs;
    int32_t max_color_attachments;
    int32_t max_samples;
    float   max_anisotropy;
} AgfxGlCaps;

/* 272 bytes */
typedef struct AgfxDebugMsg {
    uint32_t source;
    uint32_t type;
    uint32_t id;
    uint32_t severity;
    char     message[AGFX_DEBUG_MSG_CAP];
} AgfxDebugMsg;

/* 28 bytes, extended capability flags (kept separate so AgfxGlCaps stays 88 bytes) */
typedef struct AgfxGlCapsExt {
    int32_t has_compute;
    int32_t has_program_binary;
    int32_t has_sync;
    int32_t has_draw_indirect;
    int32_t max_array_texture_layers;
    int32_t max_3d_texture_size;
    int32_t max_cube_map_texture_size;
} AgfxGlCapsExt;

/* 16 bytes, primary monitor video mode snapshot */
typedef struct AgfxVideoMode {
    int32_t width;
    int32_t height;
    int32_t refresh_rate;
    int32_t color_bits;
} AgfxVideoMode;

/* --- Platform / GLFW / Lifecycle --- */
AgfxWindowInfo agfx_win_open(
    int32_t     width,
    int32_t     height,
    const char* title_utf8,
    int32_t     resizable,
    int32_t     vsync,
    int32_t     fullscreen,
    int32_t     gl_major,
    int32_t     gl_minor,
    int32_t     debug_ctx,
    int32_t     platform_hint
);

void    agfx_win_close(uint32_t window_id, uint32_t ctx_gen);
int32_t agfx_win_is_alive(uint32_t window_id, uint32_t ctx_gen);
int32_t agfx_win_is_owner_thread(uint32_t window_id, uint32_t ctx_gen);
int32_t agfx_win_is_open(uint32_t window_id, uint32_t ctx_gen);
void    agfx_win_request_close(uint32_t window_id, uint32_t ctx_gen);
void    agfx_win_poll_events(void);
int32_t agfx_win_pop_event(AgfxRawEvent* out_ev);
uint32_t agfx_win_dropped_events(void);
int32_t agfx_win_get_framebuffer_size(uint32_t window_id, uint32_t ctx_gen, int32_t* out_w, int32_t* out_h);
int32_t agfx_win_get_window_size(uint32_t window_id, uint32_t ctx_gen, int32_t* out_w, int32_t* out_h);
int32_t agfx_win_get_content_scale(uint32_t window_id, uint32_t ctx_gen, float* out_x, float* out_y);
int32_t agfx_win_make_current(uint32_t window_id, uint32_t ctx_gen);
void    agfx_win_swap_buffers(uint32_t window_id, uint32_t ctx_gen);
void    agfx_win_set_vsync(uint32_t window_id, uint32_t ctx_gen, int32_t enabled);
void    agfx_win_set_title(uint32_t window_id, uint32_t ctx_gen, const char* title_utf8);
void    agfx_win_set_cursor_mode(uint32_t window_id, uint32_t ctx_gen, int32_t mode);
void    agfx_win_set_cursor_shape(uint32_t window_id, uint32_t ctx_gen, int32_t shape);
int32_t agfx_win_is_focused(uint32_t window_id, uint32_t ctx_gen);
int32_t agfx_win_is_iconified(uint32_t window_id, uint32_t ctx_gen);
void    agfx_win_set_present_mode(uint32_t window_id, uint32_t ctx_gen, int32_t mode);
void    agfx_clipboard_set(const char* text_utf8);
const char* agfx_clipboard_get(void);
int32_t agfx_get_primary_video_mode(AgfxVideoMode* out_mode);
int32_t agfx_get_monitor_count(void);
int32_t agfx_win_get_key(uint32_t window_id, uint32_t ctx_gen, int32_t key);
int32_t agfx_win_get_mouse_button(uint32_t window_id, uint32_t ctx_gen, int32_t button);
int32_t agfx_win_get_cursor_pos(uint32_t window_id, uint32_t ctx_gen, double* out_x, double* out_y);
int32_t agfx_win_live_count(void);
int32_t agfx_glfw_is_initialized(void);
int32_t agfx_win_active_platform(void);

uint32_t agfx_last_error(char* dst, uint32_t cap);
void     agfx_clear_last_error(void);
uint8_t  agfx_next_device_id(void);

/* --- OpenGL 3.3+ Core Loader & Capabilities --- */
int32_t     agfx_gl_load(uint32_t window_id, uint32_t ctx_gen, AgfxGlInfo* out_info);
int32_t     agfx_gl_query_caps(AgfxGlCaps* out_caps);
int32_t     agfx_gl_query_caps_ext(AgfxGlCapsExt* out_ext);
int32_t     agfx_gl_enable_debug(int32_t synchronous);
int32_t     agfx_gl_pop_debug_msg(AgfxDebugMsg* out_msg);
void        agfx_gl_clear_debug_msgs(void);
const char* agfx_gl_get_string_ascii(uint32_t name);

/* --- State & Clear --- */
uint32_t agfx_gl_get_error(void);
void     agfx_gl_get_integerv(uint32_t pname, int32_t* out_data);
void     agfx_gl_viewport(int32_t x, int32_t y, int32_t w, int32_t h);
void     agfx_gl_scissor(int32_t x, int32_t y, int32_t w, int32_t h);
void     agfx_gl_enable(uint32_t cap);
void     agfx_gl_disable(uint32_t cap);
void     agfx_gl_clear_color(float r, float g, float b, float a);
void     agfx_gl_clear_depth(double d);
void     agfx_gl_clear(uint32_t mask);
void     agfx_gl_depth_func(uint32_t func);
void     agfx_gl_depth_mask(uint8_t flag);
void     agfx_gl_cull_face(uint32_t mode);
void     agfx_gl_front_face(uint32_t mode);
void     agfx_gl_blend_func(uint32_t sfactor, uint32_t dfactor);
void     agfx_gl_blend_func_separate(uint32_t src_rgb, uint32_t dst_rgb, uint32_t src_a, uint32_t dst_a);
void     agfx_gl_blend_equation(uint32_t mode);
void     agfx_gl_blend_equation_separate(uint32_t mode_rgb, uint32_t mode_a);
void     agfx_gl_color_mask(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void     agfx_gl_stencil_func(uint32_t func, int32_t ref, uint32_t mask);
void     agfx_gl_stencil_op(uint32_t sfail, uint32_t dpfail, uint32_t dppass);
void     agfx_gl_stencil_mask(uint32_t mask);
void     agfx_gl_clear_stencil(int32_t s);
void     agfx_gl_polygon_mode(uint32_t face, uint32_t mode);
void     agfx_gl_polygon_offset(float factor, float units);
void     agfx_gl_line_width(float width);
void     agfx_gl_finish(void);

/* --- Buffers --- */
void agfx_gl_gen_buffers(int32_t n, uint32_t* out_ids);
void agfx_gl_delete_buffers(int32_t n, const uint32_t* ids);
void agfx_gl_bind_buffer(uint32_t target, uint32_t id);
void agfx_gl_bind_buffer_base(uint32_t target, uint32_t index, uint32_t id);
void agfx_gl_bind_buffer_range(uint32_t target, uint32_t index, uint32_t id, ptrdiff_t offset, ptrdiff_t size);
void agfx_gl_buffer_data(uint32_t target, ptrdiff_t size, const void* data, uint32_t usage);
void agfx_gl_buffer_sub_data(uint32_t target, ptrdiff_t offset, ptrdiff_t size, const void* data);

/* --- Vertex Arrays --- */
void agfx_gl_gen_vertex_arrays(int32_t n, uint32_t* out_ids);
void agfx_gl_delete_vertex_arrays(int32_t n, const uint32_t* ids);
void agfx_gl_bind_vertex_array(uint32_t id);
void agfx_gl_enable_vertex_attrib_array(uint32_t index);
void agfx_gl_disable_vertex_attrib_array(uint32_t index);
void agfx_gl_vertex_attrib_divisor(uint32_t index, uint32_t divisor);
void agfx_gl_vertex_attrib_pointer(
    uint32_t  index,
    int32_t   size,
    uint32_t  type,
    uint8_t   normalized,
    int32_t   stride,
    uintptr_t byte_offset
);
void agfx_gl_vertex_attrib_i_pointer(
    uint32_t  index,
    int32_t   size,
    uint32_t  type,
    int32_t   stride,
    uintptr_t byte_offset
);

/* --- Textures & Samplers --- */
void agfx_gl_gen_textures(int32_t n, uint32_t* out_ids);
void agfx_gl_delete_textures(int32_t n, const uint32_t* ids);
void agfx_gl_active_texture(uint32_t unit);
void agfx_gl_bind_texture(uint32_t target, uint32_t id);
void agfx_gl_tex_image_2d(
    uint32_t    target,
    int32_t     level,
    int32_t     internal_format,
    int32_t     width,
    int32_t     height,
    int32_t     border,
    uint32_t    format,
    uint32_t    type,
    const void* pixels
);
void agfx_gl_tex_sub_image_2d(
    uint32_t    target,
    int32_t     level,
    int32_t     xoffset,
    int32_t     yoffset,
    int32_t     width,
    int32_t     height,
    uint32_t    format,
    uint32_t    type,
    const void* pixels
);
void agfx_gl_tex_parameteri(uint32_t target, uint32_t pname, int32_t param);
void agfx_gl_tex_parameterfv(uint32_t target, uint32_t pname, const float* params);
void agfx_gl_tex_image_3d(
    uint32_t    target,
    int32_t     level,
    int32_t     internal_format,
    int32_t     width,
    int32_t     height,
    int32_t     depth,
    int32_t     border,
    uint32_t    format,
    uint32_t    type,
    const void* pixels
);
void agfx_gl_tex_sub_image_3d(
    uint32_t    target,
    int32_t     level,
    int32_t     xoffset,
    int32_t     yoffset,
    int32_t     zoffset,
    int32_t     width,
    int32_t     height,
    int32_t     depth,
    uint32_t    format,
    uint32_t    type,
    const void* pixels
);
void agfx_gl_generate_mipmap(uint32_t target);

void agfx_gl_gen_samplers(int32_t n, uint32_t* out_ids);
void agfx_gl_delete_samplers(int32_t n, const uint32_t* ids);
void agfx_gl_bind_sampler(uint32_t unit, uint32_t id);
void agfx_gl_sampler_parameteri(uint32_t sampler, uint32_t pname, int32_t param);
void agfx_gl_sampler_parameterf(uint32_t sampler, uint32_t pname, float param);
void agfx_gl_sampler_parameterfv(uint32_t sampler, uint32_t pname, const float* params);

/* --- Shaders, Programs & Uniforms --- */
uint32_t agfx_gl_create_shader(uint32_t type);
void     agfx_gl_delete_shader(uint32_t shader);
void     agfx_gl_shader_source_len(uint32_t shader, const char* src, int32_t len);
void     agfx_gl_compile_shader(uint32_t shader);
void     agfx_gl_get_shaderiv(uint32_t shader, uint32_t pname, int32_t* out_val);
void     agfx_gl_get_shader_info_log(uint32_t shader, int32_t cap, int32_t* out_len, char* out_log);

uint32_t agfx_gl_create_program(void);
void     agfx_gl_delete_program(uint32_t program);
void     agfx_gl_attach_shader(uint32_t program, uint32_t shader);
void     agfx_gl_detach_shader(uint32_t program, uint32_t shader);
void     agfx_gl_link_program(uint32_t program);
void     agfx_gl_get_programiv(uint32_t program, uint32_t pname, int32_t* out_val);
void     agfx_gl_get_program_info_log(uint32_t program, int32_t cap, int32_t* out_len, char* out_log);
void     agfx_gl_use_program(uint32_t program);

int32_t  agfx_gl_get_uniform_location(uint32_t program, const char* name);
void     agfx_gl_uniform1i(int32_t loc, int32_t v0);
void     agfx_gl_uniform1ui(int32_t loc, uint32_t v0);
void     agfx_gl_uniform1f(int32_t loc, float v0);
void     agfx_gl_uniform2f(int32_t loc, float v0, float v1);
void     agfx_gl_uniform3f(int32_t loc, float v0, float v1, float v2);
void     agfx_gl_uniform4f(int32_t loc, float v0, float v1, float v2, float v3);
void     agfx_gl_uniform1iv(int32_t loc, int32_t count, const int32_t* val);
void     agfx_gl_uniform1fv(int32_t loc, int32_t count, const float* val);
void     agfx_gl_uniform2fv(int32_t loc, int32_t count, const float* val);
void     agfx_gl_uniform3fv(int32_t loc, int32_t count, const float* val);
void     agfx_gl_uniform4fv(int32_t loc, int32_t count, const float* val);
void     agfx_gl_uniform_matrix3fv(int32_t loc, int32_t count, uint8_t transpose, const float* val);
void     agfx_gl_uniform_matrix4fv(int32_t loc, int32_t count, uint8_t transpose, const float* val);
uint32_t agfx_gl_get_uniform_block_index(uint32_t program, const char* name);
void     agfx_gl_uniform_block_binding(uint32_t program, uint32_t block_index, uint32_t binding);

/* --- Program Binary Cache (GL 4.1 / ARB_get_program_binary) --- */
void     agfx_gl_program_parameteri(uint32_t program, uint32_t pname, int32_t value);
void     agfx_gl_get_program_binary(uint32_t program, int32_t buf_size, int32_t* out_len, uint32_t* out_fmt, void* out_bin);
void     agfx_gl_program_binary(uint32_t program, uint32_t fmt, const void* bin, int32_t len);

/* --- Framebuffers, MRT, Renderbuffers & Blit --- */
void     agfx_gl_gen_framebuffers(int32_t n, uint32_t* out_ids);
void     agfx_gl_delete_framebuffers(int32_t n, const uint32_t* ids);
void     agfx_gl_bind_framebuffer(uint32_t target, uint32_t id);
void     agfx_gl_framebuffer_texture_2d(uint32_t target, uint32_t attachment, uint32_t textarget, uint32_t texture, int32_t level);
void     agfx_gl_framebuffer_texture_layer(uint32_t target, uint32_t attachment, uint32_t texture, int32_t level, int32_t layer);
void     agfx_gl_draw_buffers(int32_t n, const uint32_t* bufs);
void     agfx_gl_read_buffer(uint32_t mode);
void     agfx_gl_blit_framebuffer(int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, int32_t dx0, int32_t dy0, int32_t dx1, int32_t dy1, uint32_t mask, uint32_t filter);
uint32_t agfx_gl_check_framebuffer_status(uint32_t target);

void     agfx_gl_gen_renderbuffers(int32_t n, uint32_t* out_ids);
void     agfx_gl_delete_renderbuffers(int32_t n, const uint32_t* ids);
void     agfx_gl_bind_renderbuffer(uint32_t target, uint32_t id);
void     agfx_gl_renderbuffer_storage(uint32_t target, uint32_t internal_format, int32_t w, int32_t h);
void     agfx_gl_renderbuffer_storage_multisample(uint32_t target, int32_t samples, uint32_t internal_format, int32_t w, int32_t h);
void     agfx_gl_framebuffer_renderbuffer(uint32_t target, uint32_t attachment, uint32_t rbo_target, uint32_t rbo);

/* --- Fence Sync Objects (GL 3.3 Core) --- */
uint64_t agfx_gl_fence_sync(uint32_t condition, uint32_t flags);
uint32_t agfx_gl_client_wait_sync(uint64_t sync, uint32_t flags, uint64_t timeout_ns);
void     agfx_gl_wait_sync(uint64_t sync, uint32_t flags, uint64_t timeout);
void     agfx_gl_delete_sync(uint64_t sync);

/* --- Compute Shaders & Memory Barriers (GL 4.3 optional) --- */
void     agfx_gl_dispatch_compute(uint32_t num_groups_x, uint32_t num_groups_y, uint32_t num_groups_z);
void     agfx_gl_dispatch_compute_indirect(uintptr_t indirect_offset);
void     agfx_gl_memory_barrier(uint32_t barriers);

/* --- Dynamic Mapping / Buffer Storage (GL 4.4 / ARB_buffer_storage) --- */
void  agfx_gl_buffer_storage(uint32_t target, ptrdiff_t size, const void* data, uint32_t flags);
void* agfx_gl_map_buffer_range(uint32_t target, ptrdiff_t offset, ptrdiff_t length, uint32_t access);
int32_t agfx_gl_unmap_buffer(uint32_t target);

/* --- GPU Timer Queries (GL 3.3 Core GL_TIME_ELAPSED) --- */
void agfx_gl_gen_queries(int32_t n, uint32_t* out_ids);
void agfx_gl_delete_queries(int32_t n, const uint32_t* ids);
void agfx_gl_begin_query(uint32_t target, uint32_t id);
void agfx_gl_end_query(uint32_t target);
void agfx_gl_get_query_objectuiv(uint32_t id, uint32_t pname, uint32_t* out_val);
void agfx_gl_get_query_objectui64v(uint32_t id, uint32_t pname, uint64_t* out_val);

/* --- Draw & Pixel Readback --- */
void agfx_gl_draw_arrays(uint32_t mode, int32_t first, int32_t count);
void agfx_gl_draw_elements(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset);
void agfx_gl_draw_elements_base_vertex(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset, int32_t base_vertex);
void agfx_gl_draw_arrays_instanced(uint32_t mode, int32_t first, int32_t count, int32_t instance_count);
void agfx_gl_draw_elements_instanced_base_vertex(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset, int32_t instance_count, int32_t base_vertex);
void agfx_gl_draw_arrays_indirect(uint32_t mode, uintptr_t indirect_offset);
void agfx_gl_draw_elements_indirect(uint32_t mode, uint32_t type, uintptr_t indirect_offset);
void agfx_gl_multi_draw_elements_indirect(uint32_t mode, uint32_t type, uintptr_t indirect_offset, int32_t draw_count, int32_t stride);
void agfx_gl_read_pixels(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t format, uint32_t type, void* out_data);
void agfx_gl_pixel_storei(uint32_t pname, int32_t param);

#ifdef __cplusplus
}
#endif

#endif /* ARTHA_GFX_SHIM_H */
