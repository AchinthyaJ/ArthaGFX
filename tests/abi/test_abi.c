#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "artha_gfx_shim.h"

extern size_t artha_sizeof_raw_event(void);
extern size_t artha_alignof_raw_event(void);
extern size_t artha_sizeof_window_info(void);
extern size_t artha_sizeof_gl_info(void);
extern size_t artha_sizeof_gl_caps(void);
extern size_t artha_sizeof_debug_msg(void);
extern size_t artha_sizeof_buffer_handle(void);
extern size_t artha_sizeof_vec2(void);
extern size_t artha_sizeof_vec3(void);
extern size_t artha_sizeof_vec4(void);
extern size_t artha_sizeof_mat3(void);
extern size_t artha_sizeof_mat4(void);
extern size_t artha_sizeof_quat(void);
extern size_t artha_sizeof_vertex_p3n3u2(void);
extern AgfxRawEvent artha_roundtrip_event(AgfxRawEvent ev);
extern AgfxWindowInfo artha_roundtrip_win_info(AgfxWindowInfo info);
extern AgfxGlInfo artha_roundtrip_gl_info(AgfxGlInfo info);
extern int32_t artha_check_shim_defaults(void);

int main(void) {
    _Static_assert(sizeof(AgfxRawEvent) == 40, "AgfxRawEvent must be 40 bytes");
    _Static_assert(offsetof(AgfxRawEvent, d0) == 24, "AgfxRawEvent.d0 offset must be 24");
    _Static_assert(sizeof(AgfxWindowInfo) == 12, "AgfxWindowInfo must be 12 bytes");
    _Static_assert(sizeof(AgfxGlInfo) == 16, "AgfxGlInfo must be 16 bytes");
    _Static_assert(sizeof(AgfxGlCaps) == 88, "AgfxGlCaps must be 88 bytes");
    _Static_assert(sizeof(AgfxGlCapsExt) == 28, "AgfxGlCapsExt must be 28 bytes");
    _Static_assert(sizeof(AgfxVideoMode) == 16, "AgfxVideoMode must be 16 bytes");
    _Static_assert(sizeof(AgfxDebugMsg) == 272, "AgfxDebugMsg must be 272 bytes");

    if (artha_sizeof_raw_event() != sizeof(AgfxRawEvent)) return 1;
    if (artha_alignof_raw_event() != _Alignof(AgfxRawEvent)) return 2;
    if (artha_sizeof_window_info() != sizeof(AgfxWindowInfo)) return 3;
    if (artha_sizeof_gl_info() != sizeof(AgfxGlInfo)) return 4;
    if (artha_sizeof_gl_caps() != sizeof(AgfxGlCaps)) {
        fprintf(stderr, "FAIL sizeof(GlCapsRaw): artha=%zu c=%zu\n", artha_sizeof_gl_caps(), sizeof(AgfxGlCaps));
        return 5;
    }
    if (artha_sizeof_debug_msg() != sizeof(AgfxDebugMsg)) return 6;
    if (artha_sizeof_buffer_handle() != 8) return 7;
    if (artha_sizeof_vec2() != 8) return 8;
    if (artha_sizeof_vec3() != 12) return 9;
    if (artha_sizeof_vec4() != 16) return 10;
    if (artha_sizeof_mat3() != 36) return 11;
    if (artha_sizeof_mat4() != 64) return 12;
    if (artha_sizeof_quat() != 16) return 13;
    if (artha_sizeof_vertex_p3n3u2() != 32) return 14;

    AgfxRawEvent ev_in = { 7u, 4u, 11, -22, 33, 44, 12.25, -8.5 };
    AgfxRawEvent ev_out = artha_roundtrip_event(ev_in);
    if (ev_out.window_id != 8u || ev_out.kind != 6u ||
        ev_out.i0 != 21 || ev_out.i1 != -2 || ev_out.i2 != 63 || ev_out.i3 != 84 ||
        ev_out.d0 != 13.75 || ev_out.d1 != -6.0) return 15;

    AgfxWindowInfo wi_in = { 10u, 20u, 1 };
    AgfxWindowInfo wi_out = artha_roundtrip_win_info(wi_in);
    if (wi_out.window_id != 13u || wi_out.ctx_gen != 25u || wi_out.ok != 1) return 16;

    AgfxGlInfo gi_in = { 3, 3, 1, 1 };
    AgfxGlInfo gi_out = artha_roundtrip_gl_info(gi_in);
    if (gi_out.major != 3 || gi_out.minor != 4 || gi_out.has_khr_debug != 1 || gi_out.has_timer_query != 1) return 17;

    int32_t rc = artha_check_shim_defaults();
    if (rc != 0) return 20 + rc;

    printf("abi test ok (RawEvent=%zu WindowInfo=%zu GlInfo=%zu GlCaps=%zu DebugMsg=%zu Handle=8 Vertex=32 Mat4=64)\n",
           sizeof(AgfxRawEvent), sizeof(AgfxWindowInfo), sizeof(AgfxGlInfo), sizeof(AgfxGlCaps), sizeof(AgfxDebugMsg));
    return 0;
}
