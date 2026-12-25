#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>

#include "artha_gfx_shim.h"

#define GL_COLOR_BUFFER_BIT 0x00004000u
#define GL_DEPTH_BUFFER_BIT 0x00000100u
#define GL_DEPTH_TEST       0x0B71u
#define GL_CULL_FACE        0x0B44u
#define GL_BACK             0x0405u
#define GL_TRIANGLES        0x0004u
#define GL_FLOAT            0x1406u
#define GL_UNSIGNED_SHORT   0x1403u
#define GL_UNSIGNED_INT     0x1405u
#define GL_UNSIGNED_BYTE    0x1401u
#define GL_ARRAY_BUFFER     0x8892u
#define GL_ELEMENT_ARRAY_BUFFER 0x8893u
#define GL_STATIC_DRAW      0x88E4u
#define GL_DYNAMIC_DRAW     0x88E8u
#define GL_STREAM_DRAW      0x88E0u
#define GL_VERTEX_SHADER    0x8B31u
#define GL_FRAGMENT_SHADER  0x8B30u
#define GL_TEXTURE_2D       0x0DE1u
#define GL_TEXTURE0         0x84C0u
#define GL_RGBA             0x1908u
#define GL_RGBA8            0x8058
#define GL_TEXTURE_MIN_FILTER 0x2801u
#define GL_TEXTURE_MAG_FILTER 0x2800u
#define GL_LINEAR           0x2601
#define GL_UNPACK_ALIGNMENT 0x0CF5u
#define GL_RENDERER         0x1F01u
#define GL_VERSION          0x1F02u
#define GL_MAP_WRITE_BIT    0x0002u
#define GL_MAP_PERSISTENT_BIT 0x0040u
#define GL_MAP_COHERENT_BIT 0x0080u
#define GL_TIME_ELAPSED     0x88BFu
#define GL_QUERY_RESULT     0x8866u
#define GL_QUERY_RESULT_AVAILABLE 0x8867u

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int cmp_u64(const void* a, const void* b) {
    uint64_t x = *(const uint64_t*)a;
    uint64_t y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

static void print_stats(const char* name, uint64_t* arr, int n, uint64_t gpu_ns, int draws) {
    qsort(arr, (size_t)n, sizeof(uint64_t), cmp_u64);
    double p50 = (double)arr[n / 2] / 1000.0;
    double p95 = (double)arr[(n * 95) / 100] / 1000.0;
    double p99 = (double)arr[(n * 99) / 100] / 1000.0;
    printf("%-22s | p50=%8.1f us | p95=%8.1f us | p99=%8.1f us | gpu=%6.3f ms | draws=%d\n",
           name, p50, p95, p99, (double)gpu_ns / 1000000.0, draws);
}

static uint32_t make_program(const char* vs_src, const char* fs_src) {
    uint32_t vs = agfx_gl_create_shader(GL_VERTEX_SHADER);
    agfx_gl_shader_source_len(vs, vs_src, (int32_t)strlen(vs_src));
    agfx_gl_compile_shader(vs);
    uint32_t fs = agfx_gl_create_shader(GL_FRAGMENT_SHADER);
    agfx_gl_shader_source_len(fs, fs_src, (int32_t)strlen(fs_src));
    agfx_gl_compile_shader(fs);
    uint32_t p = agfx_gl_create_program();
    agfx_gl_attach_shader(p, vs);
    agfx_gl_attach_shader(p, fs);
    agfx_gl_link_program(p);
    agfx_gl_detach_shader(p, vs);
    agfx_gl_detach_shader(p, fs);
    agfx_gl_delete_shader(vs);
    agfx_gl_delete_shader(fs);
    return p;
}

typedef struct Vert {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
} Vert;

static void fill_cube(Vert* v, uint32_t* idx, uint32_t vbase, float ox, float oy, float oz, float s) {
    static const float P[24][3] = {
        {-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1},
        { 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1},
        { 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1},
        {-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1},
        {-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1},
        {-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}
    };
    static const float N[6][3] = {
        {0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}
    };
    static const float U[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    for (int f = 0; f < 6; ++f) {
        for (int k = 0; k < 4; ++k) {
            int i = f * 4 + k;
            v[i] = (Vert){ P[i][0]*s+ox, P[i][1]*s+oy, P[i][2]*s+oz, N[f][0], N[f][1], N[f][2], U[k][0], U[k][1] };
        }
        uint32_t b = vbase + (uint32_t)(f * 4);
        idx[f*6+0]=b; idx[f*6+1]=b+1; idx[f*6+2]=b+2;
        idx[f*6+3]=b+2; idx[f*6+4]=b+3; idx[f*6+5]=b;
    }
}

static const char* kTriVS =
    "#version 330 core\nlayout(location=0) in vec2 aPos;\nlayout(location=1) in vec3 aCol;\nout vec3 vCol;\n"
    "void main(){ vCol=aCol; gl_Position=vec4(aPos,0.0,1.0); }\n";
static const char* kTriFS =
    "#version 330 core\nin vec3 vCol;\nout vec4 FragColor;\nvoid main(){ FragColor=vec4(vCol,1.0); }\n";

static const char* kCubeVS =
    "#version 330 core\nlayout(location=0) in vec3 aPos;\nlayout(location=1) in vec3 aN;\nlayout(location=2) in vec2 aUV;\n"
    "uniform mat4 uMVP;\nout vec3 vN;\nvoid main(){ vN=aN; gl_Position=uMVP*vec4(aPos,1.0); }\n";
static const char* kCubeFS =
    "#version 330 core\nin vec3 vN;\nout vec4 FragColor;\n"
    "void main(){ float d=max(dot(normalize(vN),normalize(vec3(0.4,0.8,0.6))),0.25); FragColor=vec4(d,d*0.8,d*0.6,1.0); }\n";

static const char* kInstVS =
    "#version 330 core\nlayout(location=0) in vec3 aPos;\nlayout(location=1) in vec3 aN;\n"
    "layout(location=3) in vec4 aOffScale;\nuniform mat4 uVP;\nout vec3 vN;\n"
    "void main(){ vN=aN; gl_Position=uVP*vec4(aPos*aOffScale.w+aOffScale.xyz,1.0); }\n";

static const float kIdent[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };

int main(void) {
    int32_t plat = getenv("AGFX_FORCE_X11") ? AGFX_PLATFORM_X11 : AGFX_PLATFORM_ANY;
    uint64_t t_start = now_ns();
    AgfxWindowInfo wi = agfx_win_open(1280, 720, "Bench C/OpenGL", 1, 0, 0, 3, 3, 0, plat);
    if (!wi.ok) { fprintf(stderr, "win open failed\n"); return 1; }
    AgfxGlInfo gi;
    if (!agfx_gl_load(wi.window_id, wi.ctx_gen, &gi)) { fprintf(stderr, "gl load failed\n"); return 2; }
    AgfxGlCaps caps;
    agfx_gl_query_caps(&caps);
    agfx_gl_clear_color(0.06f, 0.08f, 0.12f, 1.0f);
    agfx_gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
    uint64_t t_bm01 = now_ns() - t_start;

    printf("=== C/OpenGL Reference Benchmark ===\n");
    printf("Renderer: %s | Version: %s | Platform: %s | VSync: OFF\n",
           agfx_gl_get_string_ascii(GL_RENDERER), agfx_gl_get_string_ascii(GL_VERSION),
           agfx_win_active_platform() == AGFX_PLATFORM_X11 ? "X11" : "Wayland");
    printf("BM-01_startup          | wall=%.2f ms\n", (double)t_bm01 / 1000000.0);

    int32_t fbw = 1280, fbh = 720;
    agfx_win_poll_events();
    agfx_win_get_framebuffer_size(wi.window_id, wi.ctx_gen, &fbw, &fbh);
    if (fbw <= 0) fbw = 1280;
    if (fbh <= 0) fbh = 720;
    agfx_gl_viewport(0, 0, fbw, fbh);

    uint32_t q[4] = {0};
    agfx_gl_gen_queries(4, q);
    uint64_t* samples = (uint64_t*)calloc(300, sizeof(uint64_t));

    /* BM-02: Clear + triangle (warmup=60, N=300) */
    uint32_t tprog = make_program(kTriVS, kTriFS);
    float tri[15] = { 0,0.6f,1,0,0, -0.6f,-0.5f,0,1,0, 0.6f,-0.5f,0,0,1 };
    uint32_t tvao = 0, tvbo = 0;
    agfx_gl_gen_vertex_arrays(1, &tvao);
    agfx_gl_bind_vertex_array(tvao);
    agfx_gl_gen_buffers(1, &tvbo);
    agfx_gl_bind_buffer(GL_ARRAY_BUFFER, tvbo);
    agfx_gl_buffer_data(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
    agfx_gl_enable_vertex_attrib_array(0);
    agfx_gl_vertex_attrib_pointer(0, 2, GL_FLOAT, 0, 20, 0);
    agfx_gl_enable_vertex_attrib_array(1);
    agfx_gl_vertex_attrib_pointer(1, 3, GL_FLOAT, 0, 20, 8);
    uint64_t last_gpu = 0;
    for (int f = 0; f < 360; ++f) {
        uint64_t t0 = now_ns();
        agfx_gl_begin_query(GL_TIME_ELAPSED, q[f % 4]);
        agfx_gl_clear(GL_COLOR_BUFFER_BIT);
        agfx_gl_use_program(tprog);
        agfx_gl_bind_vertex_array(tvao);
        agfx_gl_draw_arrays(GL_TRIANGLES, 0, 3);
        agfx_gl_end_query(GL_TIME_ELAPSED);
        agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
        uint64_t t1 = now_ns();
        if (f >= 4) {
            uint32_t avail = 0;
            agfx_gl_get_query_objectuiv(q[(f + 1) % 4], GL_QUERY_RESULT_AVAILABLE, &avail);
            if (avail) agfx_gl_get_query_objectui64v(q[(f + 1) % 4], GL_QUERY_RESULT, &last_gpu);
        }
        if (f >= 60) samples[f - 60] = t1 - t0;
    }
    print_stats("BM-02_triangle", samples, 300, last_gpu, 1);

    /* Cube shared setup */
    uint32_t cprog = make_program(kCubeVS, kCubeFS);
    int32_t loc_mvp = agfx_gl_get_uniform_location(cprog, "uMVP");
    Vert cube_v[24]; uint32_t cube_i[36];
    fill_cube(cube_v, cube_i, 0, 0, 0, 0, 0.2f);
    uint32_t cvao = 0, cvbo = 0, cebo = 0;
    agfx_gl_gen_vertex_arrays(1, &cvao);
    agfx_gl_bind_vertex_array(cvao);
    agfx_gl_gen_buffers(1, &cvbo);
    agfx_gl_bind_buffer(GL_ARRAY_BUFFER, cvbo);
    agfx_gl_buffer_data(GL_ARRAY_BUFFER, sizeof(cube_v), cube_v, GL_STATIC_DRAW);
    agfx_gl_gen_buffers(1, &cebo);
    agfx_gl_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, cebo);
    agfx_gl_buffer_data(GL_ELEMENT_ARRAY_BUFFER, sizeof(cube_i), cube_i, GL_STATIC_DRAW);
    agfx_gl_enable_vertex_attrib_array(0);
    agfx_gl_vertex_attrib_pointer(0, 3, GL_FLOAT, 0, 32, 0);
    agfx_gl_enable_vertex_attrib_array(1);
    agfx_gl_vertex_attrib_pointer(1, 3, GL_FLOAT, 0, 32, 12);
    agfx_gl_enable_vertex_attrib_array(2);
    agfx_gl_vertex_attrib_pointer(2, 2, GL_FLOAT, 0, 32, 24);
    agfx_gl_enable(GL_DEPTH_TEST);
    agfx_gl_enable(GL_CULL_FACE);

    /* BM-03: 500 indexed cube draws/frame */
    for (int f = 0; f < 360; ++f) {
        uint64_t t0 = now_ns();
        agfx_gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        agfx_gl_use_program(cprog);
        agfx_gl_bind_vertex_array(cvao);
        for (int d = 0; d < 500; ++d) {
            float m[16]; memcpy(m, kIdent, sizeof(m));
            m[12] = ((float)(d % 25) - 12.0f) * 0.07f;
            m[13] = ((float)(d / 25) - 10.0f) * 0.07f;
            agfx_gl_uniform_matrix4fv(loc_mvp, 1, 0, m);
            agfx_gl_draw_elements_base_vertex(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, 0);
        }
        agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
        if (f >= 60) samples[f - 60] = now_ns() - t0;
    }
    print_stats("BM-03_cube_500draws", samples, 300, 0, 500);

    /* BM-04: Large static batch (512 cubes = 6,144 tris per draw x 10 draws) */
    Vert* bv = (Vert*)calloc(512 * 24, sizeof(Vert));
    uint32_t* bi = (uint32_t*)calloc(512 * 36, sizeof(uint32_t));
    for (int c = 0; c < 512; ++c) {
        fill_cube(bv + c * 24, bi + c * 36, (uint32_t)(c * 24),
                  ((float)(c % 16) - 8.0f) * 0.1f, ((float)((c / 16) % 16) - 8.0f) * 0.1f, -0.5f, 0.02f);
    }
    uint32_t bvao=0, bvbo=0, bebo=0;
    agfx_gl_gen_vertex_arrays(1, &bvao); agfx_gl_bind_vertex_array(bvao);
    agfx_gl_gen_buffers(1, &bvbo); agfx_gl_bind_buffer(GL_ARRAY_BUFFER, bvbo);
    agfx_gl_buffer_data(GL_ARRAY_BUFFER, (ptrdiff_t)(512*24*sizeof(Vert)), bv, GL_STATIC_DRAW);
    agfx_gl_gen_buffers(1, &bebo); agfx_gl_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, bebo);
    agfx_gl_buffer_data(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(512*36*sizeof(uint32_t)), bi, GL_STATIC_DRAW);
    agfx_gl_enable_vertex_attrib_array(0); agfx_gl_vertex_attrib_pointer(0, 3, GL_FLOAT, 0, 32, 0);
    agfx_gl_enable_vertex_attrib_array(1); agfx_gl_vertex_attrib_pointer(1, 3, GL_FLOAT, 0, 32, 12);
    agfx_gl_enable_vertex_attrib_array(2); agfx_gl_vertex_attrib_pointer(2, 2, GL_FLOAT, 0, 32, 24);
    for (int f = 0; f < 360; ++f) {
        uint64_t t0 = now_ns();
        agfx_gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        agfx_gl_use_program(cprog); agfx_gl_bind_vertex_array(bvao);
        agfx_gl_uniform_matrix4fv(loc_mvp, 1, 0, kIdent);
        for (int d = 0; d < 10; ++d) agfx_gl_draw_elements_base_vertex(GL_TRIANGLES, 512*36, GL_UNSIGNED_INT, 0, 0);
        agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
        if (f >= 60) samples[f - 60] = now_ns() - t0;
    }
    print_stats("BM-04_large_batch", samples, 300, 0, 10);
    free(bv); free(bi);

    /* BM-05: 10,000 instanced cubes */
    uint32_t iprog = make_program(kInstVS, kCubeFS);
    int32_t loc_vp = agfx_gl_get_uniform_location(iprog, "uVP");
    float* inst = (float*)calloc(10000 * 4, sizeof(float));
    for (int i = 0; i < 10000; ++i) {
        inst[i*4+0] = ((float)(i % 100) - 50.0f) * 0.019f;
        inst[i*4+1] = ((float)(i / 100) - 50.0f) * 0.019f;
        inst[i*4+2] = 0.0f;
        inst[i*4+3] = 0.03f;
    }
    uint32_t ivao=0, ivbo=0;
    agfx_gl_gen_vertex_arrays(1, &ivao); agfx_gl_bind_vertex_array(ivao);
    agfx_gl_bind_buffer(GL_ARRAY_BUFFER, cvbo);
    agfx_gl_enable_vertex_attrib_array(0); agfx_gl_vertex_attrib_pointer(0, 3, GL_FLOAT, 0, 32, 0);
    agfx_gl_enable_vertex_attrib_array(1); agfx_gl_vertex_attrib_pointer(1, 3, GL_FLOAT, 0, 32, 12);
    agfx_gl_gen_buffers(1, &ivbo); agfx_gl_bind_buffer(GL_ARRAY_BUFFER, ivbo);
    agfx_gl_buffer_data(GL_ARRAY_BUFFER, 10000*16, inst, GL_STATIC_DRAW);
    agfx_gl_enable_vertex_attrib_array(3); agfx_gl_vertex_attrib_pointer(3, 4, GL_FLOAT, 0, 16, 0);
    agfx_gl_vertex_attrib_divisor(3, 1);
    agfx_gl_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, cebo);
    for (int f = 0; f < 360; ++f) {
        uint64_t t0 = now_ns();
        agfx_gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        agfx_gl_use_program(iprog); agfx_gl_bind_vertex_array(ivao);
        agfx_gl_uniform_matrix4fv(loc_vp, 1, 0, kIdent);
        agfx_gl_draw_elements_instanced_base_vertex(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, 10000, 0);
        agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
        if (f >= 60) samples[f - 60] = now_ns() - t0;
    }
    print_stats("BM-05_instanced_10k", samples, 300, 0, 1);
    free(inst);

    /* BM-06: 4 MiB dynamic buffer uploads (SubData vs Orphan vs Persistent) */
    const size_t kUpSize = 4u * 1024u * 1024u;
    uint8_t* src4m = (uint8_t*)calloc(kUpSize, 1);
    uint32_t dubo = 0;
    agfx_gl_gen_buffers(1, &dubo); agfx_gl_bind_buffer(GL_ARRAY_BUFFER, dubo);
    agfx_gl_buffer_data(GL_ARRAY_BUFFER, (ptrdiff_t)kUpSize, NULL, GL_DYNAMIC_DRAW);
    for (int i = 0; i < 100; ++i) {
        src4m[0] = (uint8_t)i;
        uint64_t t0 = now_ns();
        agfx_gl_bind_buffer(GL_ARRAY_BUFFER, dubo);
        agfx_gl_buffer_sub_data(GL_ARRAY_BUFFER, 0, (ptrdiff_t)kUpSize, src4m);
        samples[i] = now_ns() - t0;
    }
    print_stats("BM-06_up4M_subdata", samples, 100, 0, 0);
    for (int i = 0; i < 100; ++i) {
        src4m[0] = (uint8_t)i;
        uint64_t t0 = now_ns();
        agfx_gl_bind_buffer(GL_ARRAY_BUFFER, dubo);
        agfx_gl_buffer_data(GL_ARRAY_BUFFER, (ptrdiff_t)kUpSize, NULL, GL_STREAM_DRAW);
        agfx_gl_buffer_sub_data(GL_ARRAY_BUFFER, 0, (ptrdiff_t)kUpSize, src4m);
        samples[i] = now_ns() - t0;
    }
    print_stats("BM-06_up4M_orphan", samples, 100, 0, 0);
    if (caps.has_buffer_storage) {
        uint32_t pbuf = 0;
        uint32_t flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        agfx_gl_gen_buffers(1, &pbuf); agfx_gl_bind_buffer(GL_ARRAY_BUFFER, pbuf);
        agfx_gl_buffer_storage(GL_ARRAY_BUFFER, (ptrdiff_t)kUpSize, NULL, flags);
        void* mp = agfx_gl_map_buffer_range(GL_ARRAY_BUFFER, 0, (ptrdiff_t)kUpSize, flags);
        for (int i = 0; i < 100; ++i) {
            src4m[0] = (uint8_t)i;
            uint64_t t0 = now_ns();
            memcpy(mp, src4m, kUpSize);
            samples[i] = now_ns() - t0;
        }
        print_stats("BM-06_up4M_persist", samples, 100, 0, 0);
        agfx_gl_unmap_buffer(GL_ARRAY_BUFFER);
        agfx_gl_delete_buffers(1, &pbuf);
    }
    free(src4m);

    /* BM-07: 1024x1024 RGBA8 texture upload (20 iters) */
    uint8_t* tx1m = (uint8_t*)calloc(1024u * 1024u * 4u, 1);
    uint32_t tx = 0;
    agfx_gl_gen_textures(1, &tx);
    agfx_gl_active_texture(GL_TEXTURE0);
    agfx_gl_bind_texture(GL_TEXTURE_2D, tx);
    agfx_gl_pixel_storei(GL_UNPACK_ALIGNMENT, 1);
    agfx_gl_tex_image_2d(GL_TEXTURE_2D, 0, GL_RGBA8, 1024, 1024, 0, GL_RGBA, GL_UNSIGNED_BYTE, tx1m);
    uint64_t tx_total = 0;
    for (int i = 0; i < 20; ++i) {
        uint64_t t0 = now_ns();
        agfx_gl_tex_sub_image_2d(GL_TEXTURE_2D, 0, 0, 0, 1024, 1024, GL_RGBA, GL_UNSIGNED_BYTE, tx1m);
        tx_total += now_ns() - t0;
    }
    printf("BM-07_tex1024_x20      | total=%.2f ms (avg=%.2f ms)\n",
           (double)tx_total / 1000000.0, (double)tx_total / 20000000.0);
    agfx_gl_delete_textures(1, &tx);
    free(tx1m);

    /* BM-08: Shader compilation (20 compiles) */
    uint64_t sh_total = 0;
    for (int i = 0; i < 20; ++i) {
        uint64_t t0 = now_ns();
        uint32_t p = make_program(kCubeVS, kCubeFS);
        sh_total += now_ns() - t0;
        agfx_gl_delete_program(p);
    }
    printf("BM-08_shader_x20       | total=%.2f ms (avg=%.2f ms)\n",
           (double)sh_total / 1000000.0, (double)sh_total / 20000000.0);

    /* BM-09: Resource create/destroy churn (2000 buffers) */
    uint8_t tiny[64] = {0};
    uint64_t ch_t0 = now_ns();
    for (int i = 0; i < 2000; ++i) {
        uint32_t b = 0;
        agfx_gl_gen_buffers(1, &b);
        agfx_gl_bind_buffer(GL_ARRAY_BUFFER, b);
        agfx_gl_buffer_data(GL_ARRAY_BUFFER, 64, tiny, GL_DYNAMIC_DRAW);
        agfx_gl_delete_buffers(1, &b);
    }
    printf("BM-09_buf_churn_2k     | total=%.2f ms\n", (double)(now_ns() - ch_t0) / 1000000.0);

    /* BM-10: Synthetic 64-chunk scene (64 cubes/chunk, offline pre-built VBO/EBO) */
    Vert* cv64 = (Vert*)calloc(64 * 24, sizeof(Vert));
    uint32_t* ci64 = (uint32_t*)calloc(64 * 36, sizeof(uint32_t));
    for (int c = 0; c < 64; ++c) {
        fill_cube(cv64 + c * 24, ci64 + c * 36, (uint32_t)(c * 24),
                  ((float)(c % 8) - 4.0f) * 0.05f, ((float)(c / 8) - 4.0f) * 0.05f, -0.2f, 0.015f);
    }
    uint32_t ch_vao[64], ch_vbo[64], ch_ebo[64];
    for (int k = 0; k < 64; ++k) {
        agfx_gl_gen_vertex_arrays(1, &ch_vao[k]); agfx_gl_bind_vertex_array(ch_vao[k]);
        agfx_gl_gen_buffers(1, &ch_vbo[k]); agfx_gl_bind_buffer(GL_ARRAY_BUFFER, ch_vbo[k]);
        agfx_gl_buffer_data(GL_ARRAY_BUFFER, (ptrdiff_t)(64*24*sizeof(Vert)), cv64, GL_STATIC_DRAW);
        agfx_gl_gen_buffers(1, &ch_ebo[k]); agfx_gl_bind_buffer(GL_ELEMENT_ARRAY_BUFFER, ch_ebo[k]);
        agfx_gl_buffer_data(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(64*36*sizeof(uint32_t)), ci64, GL_STATIC_DRAW);
        agfx_gl_enable_vertex_attrib_array(0); agfx_gl_vertex_attrib_pointer(0, 3, GL_FLOAT, 0, 32, 0);
        agfx_gl_enable_vertex_attrib_array(1); agfx_gl_vertex_attrib_pointer(1, 3, GL_FLOAT, 0, 32, 12);
        agfx_gl_enable_vertex_attrib_array(2); agfx_gl_vertex_attrib_pointer(2, 2, GL_FLOAT, 0, 32, 24);
    }
    free(cv64); free(ci64);
    for (int f = 0; f < 360; ++f) {
        uint64_t t0 = now_ns();
        agfx_gl_clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        agfx_gl_use_program(cprog);
        for (int k = 0; k < 64; ++k) {
            float m[16]; memcpy(m, kIdent, sizeof(m));
            m[12] = ((float)(k % 8) - 3.5f) * 0.24f;
            m[13] = ((float)(k / 8) - 3.5f) * 0.24f;
            agfx_gl_uniform_matrix4fv(loc_mvp, 1, 0, m);
            agfx_gl_bind_vertex_array(ch_vao[k]);
            agfx_gl_draw_elements_base_vertex(GL_TRIANGLES, 64*36, GL_UNSIGNED_INT, 0, 0);
        }
        agfx_win_swap_buffers(wi.window_id, wi.ctx_gen);
        if (f >= 60) samples[f - 60] = now_ns() - t0;
    }
    print_stats("BM-10_synth_64chunks", samples, 300, 0, 64);

    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    printf("Peak RSS: %.2f MiB | CPU user: %.3fs | CPU sys: %.3fs\n",
           (double)ru.ru_maxrss / 1024.0,
           (double)ru.ru_utime.tv_sec + (double)ru.ru_utime.tv_usec / 1e6,
           (double)ru.ru_stime.tv_sec + (double)ru.ru_stime.tv_usec / 1e6);

    for (int k = 0; k < 64; ++k) {
        agfx_gl_delete_vertex_arrays(1, &ch_vao[k]);
        agfx_gl_delete_buffers(1, &ch_vbo[k]);
        agfx_gl_delete_buffers(1, &ch_ebo[k]);
    }
    agfx_gl_delete_buffers(1, &dubo);
    agfx_gl_delete_vertex_arrays(1, &ivao); agfx_gl_delete_buffers(1, &ivbo);
    agfx_gl_delete_vertex_arrays(1, &bvao); agfx_gl_delete_buffers(1, &bvbo); agfx_gl_delete_buffers(1, &bebo);
    agfx_gl_delete_vertex_arrays(1, &cvao); agfx_gl_delete_buffers(1, &cvbo); agfx_gl_delete_buffers(1, &cebo);
    agfx_gl_delete_vertex_arrays(1, &tvao); agfx_gl_delete_buffers(1, &tvbo);
    agfx_gl_delete_program(iprog); agfx_gl_delete_program(cprog); agfx_gl_delete_program(tprog);
    agfx_gl_delete_queries(4, q);
    free(samples);
    agfx_win_close(wi.window_id, wi.ctx_gen);
    return 0;
}
