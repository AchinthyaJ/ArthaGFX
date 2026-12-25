#define GLFW_INCLUDE_NONE
#include "artha_gfx_shim.h"

#include <GLFW/glfw3.h>
#include <GL/glcorearb.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FFu
#endif

/* --------------------------------------------------------------------------
 * Static shim state (only what arthac 0.2.0 cannot hold directly)
 * -------------------------------------------------------------------------- */

typedef struct AgfxWinSlot {
    GLFWwindow* handle;
    uint32_t    window_id;
    uint32_t    ctx_gen;
    pthread_t   owner_thread;
    int32_t     alive;
    int32_t     sticky_close;
    int32_t     sticky_fb_w;
    int32_t     sticky_fb_h;
    int32_t     has_sticky_fb;
} AgfxWinSlot;

static AgfxWinSlot  g_windows[AGFX_MAX_WINDOWS];
static uint32_t     g_next_win_id   = 1u;
static uint32_t     g_next_ctx_gen  = 1u;
static uint32_t     g_next_dev_id   = 1u;
static int32_t      g_glfw_refcount = 0;
static int32_t      g_glfw_inited   = 0;
static int32_t      g_active_plat   = AGFX_PLATFORM_ANY;
static uint32_t     g_current_win   = 0u;
static uint32_t     g_current_gen   = 0u;

static AgfxRawEvent g_events[AGFX_EVENT_QUEUE_CAP];
static uint32_t     g_ev_head       = 0u;
static uint32_t     g_ev_tail       = 0u;
static uint32_t     g_ev_count      = 0u;
static uint32_t     g_ev_dropped    = 0u;

static AgfxDebugMsg g_dbg_msgs[AGFX_DEBUG_QUEUE_CAP];
static uint32_t     g_dbg_head      = 0u;
static uint32_t     g_dbg_tail      = 0u;
static uint32_t     g_dbg_count     = 0u;

static char         g_last_err[AGFX_ERROR_BUF_CAP];
static int32_t      g_gl_loaded     = 0;
static AgfxGlCaps   g_caps;

/* --------------------------------------------------------------------------
 * Loaded OpenGL 3.3+ Core function pointers
 * -------------------------------------------------------------------------- */

typedef struct AgfxGlProcs {
    PFNGLGETERRORPROC                          GetError;
    PFNGLGETINTEGERVPROC                       GetIntegerv;
    PFNGLGETFLOATVPROC                         GetFloatv;
    PFNGLGETSTRINGPROC                         GetString;
    PFNGLGETSTRINGIPROC                        GetStringi;
    PFNGLVIEWPORTPROC                          Viewport;
    PFNGLSCISSORPROC                           Scissor;
    PFNGLENABLEPROC                            Enable;
    PFNGLDISABLEPROC                           Disable;
    PFNGLCLEARCOLORPROC                        ClearColor;
    PFNGLCLEARDEPTHPROC                        ClearDepth;
    PFNGLCLEARPROC                             Clear;
    PFNGLDEPTHFUNCPROC                         DepthFunc;
    PFNGLDEPTHMASKPROC                         DepthMask;
    PFNGLCULLFACEPROC                          CullFace;
    PFNGLFRONTFACEPROC                         FrontFace;
    PFNGLBLENDFUNCPROC                         BlendFunc;
    PFNGLBLENDFUNCSEPARATEPROC                 BlendFuncSeparate;
    PFNGLFINISHPROC                            Finish;

    PFNGLGENBUFFERSPROC                        GenBuffers;
    PFNGLDELETEBUFFERSPROC                     DeleteBuffers;
    PFNGLBINDBUFFERPROC                        BindBuffer;
    PFNGLBINDBUFFERBASEPROC                    BindBufferBase;
    PFNGLBINDBUFFERRANGEPROC                   BindBufferRange;
    PFNGLBUFFERDATAPROC                        BufferData;
    PFNGLBUFFERSUBDATAPROC                     BufferSubData;

    PFNGLGENVERTEXARRAYSPROC                   GenVertexArrays;
    PFNGLDELETEVERTEXARRAYSPROC                DeleteVertexArrays;
    PFNGLBINDVERTEXARRAYPROC                   BindVertexArray;
    PFNGLENABLEVERTEXATTRIBARRAYPROC           EnableVertexAttribArray;
    PFNGLDISABLEVERTEXATTRIBARRAYPROC          DisableVertexAttribArray;
    PFNGLVERTEXATTRIBDIVISORPROC               VertexAttribDivisor;
    PFNGLVERTEXATTRIBPOINTERPROC               VertexAttribPointer;

    PFNGLGENTEXTURESPROC                       GenTextures;
    PFNGLDELETETEXTURESPROC                    DeleteTextures;
    PFNGLACTIVETEXTUREPROC                     ActiveTexture;
    PFNGLBINDTEXTUREPROC                       BindTexture;
    PFNGLTEXIMAGE2DPROC                        TexImage2D;
    PFNGLTEXSUBIMAGE2DPROC                     TexSubImage2D;
    PFNGLTEXPARAMETERIPROC                     TexParameteri;
    PFNGLGENERATEMIPMAPPROC                    GenerateMipmap;

    PFNGLGENSAMPLERSPROC                       GenSamplers;
    PFNGLDELETESAMPLERSPROC                    DeleteSamplers;
    PFNGLBINDSAMPLERPROC                       BindSampler;
    PFNGLSAMPLERPARAMETERIPROC                 SamplerParameteri;
    PFNGLSAMPLERPARAMETERFPROC                 SamplerParameterf;

    PFNGLCREATESHADERPROC                      CreateShader;
    PFNGLDELETESHADERPROC                      DeleteShader;
    PFNGLSHADERSOURCEPROC                      ShaderSource;
    PFNGLCOMPILESHADERPROC                     CompileShader;
    PFNGLGETSHADERIVPROC                       GetShaderiv;
    PFNGLGETSHADERINFOLOGPROC                  GetShaderInfoLog;

    PFNGLCREATEPROGRAMPROC                     CreateProgram;
    PFNGLDELETEPROGRAMPROC                     DeleteProgram;
    PFNGLATTACHSHADERPROC                      AttachShader;
    PFNGLDETACHSHADERPROC                      DetachShader;
    PFNGLLINKPROGRAMPROC                       LinkProgram;
    PFNGLGETPROGRAMIVPROC                      GetProgramiv;
    PFNGLGETPROGRAMINFOLOGPROC                 GetProgramInfoLog;
    PFNGLUSEPROGRAMPROC                        UseProgram;

    PFNGLGETUNIFORMLOCATIONPROC                GetUniformLocation;
    PFNGLUNIFORM1IPROC                         Uniform1i;
    PFNGLUNIFORM1FPROC                         Uniform1f;
    PFNGLUNIFORM2FPROC                         Uniform2f;
    PFNGLUNIFORM3FPROC                         Uniform3f;
    PFNGLUNIFORM4FPROC                         Uniform4f;
    PFNGLUNIFORMMATRIX3FVPROC                  UniformMatrix3fv;
    PFNGLUNIFORMMATRIX4FVPROC                  UniformMatrix4fv;
    PFNGLGETUNIFORMBLOCKINDEXPROC              GetUniformBlockIndex;
    PFNGLUNIFORMBLOCKBINDINGPROC               UniformBlockBinding;

    PFNGLGENFRAMEBUFFERSPROC                   GenFramebuffers;
    PFNGLDELETEFRAMEBUFFERSPROC                DeleteFramebuffers;
    PFNGLBINDFRAMEBUFFERPROC                   BindFramebuffer;
    PFNGLFRAMEBUFFERTEXTURE2DPROC              FramebufferTexture2D;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC            CheckFramebufferStatus;

    PFNGLDRAWARRAYSPROC                        DrawArrays;
    PFNGLDRAWELEMENTSPROC                      DrawElements;
    PFNGLDRAWELEMENTSBASEVERTEXPROC            DrawElementsBaseVertex;
    PFNGLDRAWARRAYSINSTANCEDPROC               DrawArraysInstanced;
    PFNGLDRAWELEMENTSINSTANCEDBASEVERTEXPROC   DrawElementsInstancedBaseVertex;
    PFNGLREADPIXELSPROC                        ReadPixels;
    PFNGLPIXELSTOREIPROC                       PixelStorei;

    /* Dynamic mapping & timer queries */
    PFNGLMAPBUFFERRANGEPROC                    MapBufferRange;
    PFNGLUNMAPBUFFERPROC                       UnmapBuffer;
    PFNGLGENQUERIESPROC                        GenQueries;
    PFNGLDELETEQUERIESPROC                     DeleteQueries;
    PFNGLBEGINQUERYPROC                        BeginQuery;
    PFNGLENDQUERYPROC                          EndQuery;
    PFNGLGETQUERYOBJECTUIVPROC                 GetQueryObjectuiv;
    PFNGLGETQUERYOBJECTUI64VPROC               GetQueryObjectui64v;

    /* Optional GL_ARB_buffer_storage / GL 4.4 */
    PFNGLBUFFERSTORAGEPROC                     BufferStorage;

    /* Optional GL_KHR_debug / GL 4.3 */
    PFNGLDEBUGMESSAGECALLBACKPROC              DebugMessageCallback;
    PFNGLDEBUGMESSAGECONTROLPROC               DebugMessageControl;
} AgfxGlProcs;

static AgfxGlProcs g_gl;

/* --------------------------------------------------------------------------
 * Helpers
 * -------------------------------------------------------------------------- */

static void set_error(const char* msg) {
    if (!msg) {
        g_last_err[0] = '\0';
        return;
    }
    size_t n = strlen(msg);
    if (n >= AGFX_ERROR_BUF_CAP) {
        n = AGFX_ERROR_BUF_CAP - 1u;
    }
    memcpy(g_last_err, msg, n);
    g_last_err[n] = '\0';
}

static void on_glfw_error(int code, const char* description) {
    char buf[AGFX_ERROR_BUF_CAP];
    snprintf(buf, sizeof(buf), "GLFW error %d: %s", code, description ? description : "(null)");
    set_error(buf);
}

static AgfxWinSlot* find_slot(uint32_t window_id, uint32_t ctx_gen) {
    if (window_id == 0u || ctx_gen == 0u) return NULL;
    for (uint32_t i = 0u; i < AGFX_MAX_WINDOWS; ++i) {
        if (g_windows[i].alive &&
            g_windows[i].window_id == window_id &&
            g_windows[i].ctx_gen == ctx_gen) {
            return &g_windows[i];
        }
    }
    return NULL;
}

static AgfxWinSlot* find_slot_by_handle(GLFWwindow* win) {
    if (!win) return NULL;
    for (uint32_t i = 0u; i < AGFX_MAX_WINDOWS; ++i) {
        if (g_windows[i].alive && g_windows[i].handle == win) {
            return &g_windows[i];
        }
    }
    return NULL;
}

static void push_event(const AgfxRawEvent* ev) {
    if (g_ev_count >= AGFX_EVENT_QUEUE_CAP) {
        g_ev_dropped++;
        return;
    }
    g_events[g_ev_tail] = *ev;
    g_ev_tail = (g_ev_tail + 1u) % AGFX_EVENT_QUEUE_CAP;
    g_ev_count++;
}

static void push_debug_msg(uint32_t source, uint32_t type, uint32_t id, uint32_t severity, const char* msg) {
    AgfxDebugMsg entry;
    entry.source = source;
    entry.type = type;
    entry.id = id;
    entry.severity = severity;
    if (msg) {
        size_t n = strlen(msg);
        if (n >= AGFX_DEBUG_MSG_CAP) n = AGFX_DEBUG_MSG_CAP - 1u;
        memcpy(entry.message, msg, n);
        entry.message[n] = '\0';
    } else {
        entry.message[0] = '\0';
    }
    if (g_dbg_count >= AGFX_DEBUG_QUEUE_CAP) {
        g_dbg_head = (g_dbg_head + 1u) % AGFX_DEBUG_QUEUE_CAP;
        g_dbg_count--;
    }
    g_dbg_msgs[g_dbg_tail] = entry;
    g_dbg_tail = (g_dbg_tail + 1u) % AGFX_DEBUG_QUEUE_CAP;
    g_dbg_count++;
}

/* --------------------------------------------------------------------------
 * GLFW callbacks
 * -------------------------------------------------------------------------- */

static void cb_window_size(GLFWwindow* win, int w, int h) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_WINDOW_RESIZED, w, h, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_fb_size(GLFWwindow* win, int w, int h) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    if (g_ev_count >= AGFX_EVENT_QUEUE_CAP) {
        s->has_sticky_fb = 1;
        s->sticky_fb_w = w;
        s->sticky_fb_h = h;
        g_ev_dropped++;
        return;
    }
    AgfxRawEvent ev = { s->window_id, AGFX_EV_FB_RESIZED, w, h, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_window_close(GLFWwindow* win) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    if (g_ev_count >= AGFX_EVENT_QUEUE_CAP) {
        s->sticky_close = 1;
        g_ev_dropped++;
        return;
    }
    AgfxRawEvent ev = { s->window_id, AGFX_EV_CLOSE_REQUESTED, 0, 0, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_key(GLFWwindow* win, int key, int scancode, int action, int mods) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_KEY, key, action, scancode, mods, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_char(GLFWwindow* win, unsigned int codepoint) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_CHAR, (int32_t)codepoint, 0, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_mouse_button(GLFWwindow* win, int button, int action, int mods) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_MOUSE_BUTTON, button, action, mods, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_cursor_pos(GLFWwindow* win, double x, double y) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_CURSOR_POS, 0, 0, 0, 0, x, y };
    push_event(&ev);
}

static void cb_scroll(GLFWwindow* win, double dx, double dy) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_SCROLL, 0, 0, 0, 0, dx, dy };
    push_event(&ev);
}

static void cb_focus(GLFWwindow* win, int focused) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_FOCUS, focused, 0, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void cb_cursor_enter(GLFWwindow* win, int entered) {
    AgfxWinSlot* s = find_slot_by_handle(win);
    if (!s) return;
    AgfxRawEvent ev = { s->window_id, AGFX_EV_CURSOR_ENTER, entered, 0, 0, 0, 0.0, 0.0 };
    push_event(&ev);
}

static void APIENTRY cb_gl_debug(
    GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei length,
    const GLchar* message,
    const void* userParam
) {
    (void)length;
    (void)userParam;
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    push_debug_msg((uint32_t)source, (uint32_t)type, (uint32_t)id, (uint32_t)severity, message);
}

/* --------------------------------------------------------------------------
 * Platform / Window lifecycle API
 * -------------------------------------------------------------------------- */

static int32_t find_free_slot(void) {
    for (int32_t i = 0; i < (int32_t)AGFX_MAX_WINDOWS; ++i) {
        if (!g_windows[i].alive) return i;
    }
    return -1;
}

static int32_t init_glfw_if_needed(int32_t platform_hint) {
    if (g_glfw_inited) return 1;
    glfwSetErrorCallback(on_glfw_error);
#ifdef GLFW_PLATFORM
    if (platform_hint == AGFX_PLATFORM_WAYLAND) {
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
    } else if (platform_hint == AGFX_PLATFORM_X11) {
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    } else {
        glfwInitHint(GLFW_PLATFORM, GLFW_ANY_PLATFORM);
    }
#else
    (void)platform_hint;
#endif
    if (!glfwInit()) {
        if (g_last_err[0] == '\0') set_error("glfwInit() failed");
        return 0;
    }
    g_glfw_inited = 1;
#ifdef GLFW_PLATFORM
    int p = glfwGetPlatform();
    if (p == GLFW_PLATFORM_WAYLAND) g_active_plat = AGFX_PLATFORM_WAYLAND;
    else if (p == GLFW_PLATFORM_X11) g_active_plat = AGFX_PLATFORM_X11;
    else g_active_plat = AGFX_PLATFORM_ANY;
#endif
    return 1;
}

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
) {
    AgfxWindowInfo fail = { 0u, 0u, 0 };
    agfx_clear_last_error();

    if (width <= 0 || height <= 0) {
        set_error("window dimensions must be > 0");
        return fail;
    }
    int32_t slot_idx = find_free_slot();
    if (slot_idx < 0) {
        set_error("maximum concurrent windows reached");
        return fail;
    }
    if (!init_glfw_if_needed(platform_hint)) {
        return fail;
    }

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, gl_major > 0 ? gl_major : 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, gl_major > 0 ? gl_minor : 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    if (debug_ctx) {
        glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    }

    GLFWmonitor* mon = fullscreen ? glfwGetPrimaryMonitor() : NULL;
    GLFWwindow* win = glfwCreateWindow(width, height, title_utf8 ? title_utf8 : "ArthaGFX", mon, NULL);
    if (!win) {
        if (g_last_err[0] == '\0') set_error("glfwCreateWindow() failed");
        if (g_glfw_refcount == 0) {
            glfwTerminate();
            g_glfw_inited = 0;
            g_active_plat = AGFX_PLATFORM_ANY;
        }
        return fail;
    }

    uint32_t wid = g_next_win_id++;
    if (g_next_win_id == 0u) g_next_win_id = 1u;
    uint32_t gen = g_next_ctx_gen++;
    if (g_next_ctx_gen == 0u) g_next_ctx_gen = 1u;

    AgfxWinSlot* slot = &g_windows[slot_idx];
    memset(slot, 0, sizeof(*slot));
    slot->handle = win;
    slot->window_id = wid;
    slot->ctx_gen = gen;
    slot->owner_thread = pthread_self();
    slot->alive = 1;
    g_glfw_refcount++;

    glfwSetWindowSizeCallback(win, cb_window_size);
    glfwSetFramebufferSizeCallback(win, cb_fb_size);
    glfwSetWindowCloseCallback(win, cb_window_close);
    glfwSetKeyCallback(win, cb_key);
    glfwSetCharCallback(win, cb_char);
    glfwSetMouseButtonCallback(win, cb_mouse_button);
    glfwSetCursorPosCallback(win, cb_cursor_pos);
    glfwSetScrollCallback(win, cb_scroll);
    glfwSetWindowFocusCallback(win, cb_focus);
    glfwSetCursorEnterCallback(win, cb_cursor_enter);

    glfwMakeContextCurrent(win);
    g_current_win = wid;
    g_current_gen = gen;
    glfwSwapInterval(vsync ? 1 : 0);

    AgfxWindowInfo ok = { wid, gen, 1 };
    return ok;
}

void agfx_win_close(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return;
    GLFWwindow* win = s->handle;
    s->alive = 0;
    s->handle = NULL;
    s->window_id = 0u;
    s->ctx_gen = 0u;

    if (g_current_win == window_id && g_current_gen == ctx_gen) {
        glfwMakeContextCurrent(NULL);
        g_current_win = 0u;
        g_current_gen = 0u;
        g_gl_loaded = 0;
        memset(&g_gl, 0, sizeof(g_gl));
        memset(&g_caps, 0, sizeof(g_caps));
    }

    glfwSetWindowSizeCallback(win, NULL);
    glfwSetFramebufferSizeCallback(win, NULL);
    glfwSetWindowCloseCallback(win, NULL);
    glfwSetKeyCallback(win, NULL);
    glfwSetCharCallback(win, NULL);
    glfwSetMouseButtonCallback(win, NULL);
    glfwSetCursorPosCallback(win, NULL);
    glfwSetScrollCallback(win, NULL);
    glfwSetWindowFocusCallback(win, NULL);
    glfwSetCursorEnterCallback(win, NULL);
    glfwDestroyWindow(win);

    if (g_glfw_refcount > 0) g_glfw_refcount--;
    if (g_glfw_refcount == 0 && g_glfw_inited) {
        glfwTerminate();
        g_glfw_inited = 0;
        g_active_plat = AGFX_PLATFORM_ANY;
        g_ev_head = 0u;
        g_ev_tail = 0u;
        g_ev_count = 0u;
        g_ev_dropped = 0u;
        g_dbg_head = 0u;
        g_dbg_tail = 0u;
        g_dbg_count = 0u;
    }
}

int32_t agfx_win_is_alive(uint32_t window_id, uint32_t ctx_gen) {
    return find_slot(window_id, ctx_gen) != NULL ? 1 : 0;
}

int32_t agfx_win_is_owner_thread(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return 0;
    return pthread_equal(s->owner_thread, pthread_self()) ? 1 : 0;
}

int32_t agfx_win_is_open(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return 0;
    return glfwWindowShouldClose(s->handle) ? 0 : 1;
}

void agfx_win_request_close(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return;
    glfwSetWindowShouldClose(s->handle, GLFW_TRUE);
}

void agfx_win_poll_events(void) {
    if (!g_glfw_inited) return;
    glfwPollEvents();
}

int32_t agfx_win_pop_event(AgfxRawEvent* out_ev) {
    if (!out_ev) return 0;
    if (g_ev_count > 0u) {
        *out_ev = g_events[g_ev_head];
        g_ev_head = (g_ev_head + 1u) % AGFX_EVENT_QUEUE_CAP;
        g_ev_count--;
        return 1;
    }
    for (uint32_t i = 0u; i < AGFX_MAX_WINDOWS; ++i) {
        if (!g_windows[i].alive) continue;
        if (g_windows[i].sticky_close) {
            g_windows[i].sticky_close = 0;
            AgfxRawEvent ev = { g_windows[i].window_id, AGFX_EV_CLOSE_REQUESTED, 0, 0, 0, 0, 0.0, 0.0 };
            *out_ev = ev;
            return 1;
        }
        if (g_windows[i].has_sticky_fb) {
            g_windows[i].has_sticky_fb = 0;
            AgfxRawEvent ev = {
                g_windows[i].window_id, AGFX_EV_FB_RESIZED,
                g_windows[i].sticky_fb_w, g_windows[i].sticky_fb_h, 0, 0, 0.0, 0.0
            };
            *out_ev = ev;
            return 1;
        }
    }
    return 0;
}

uint32_t agfx_win_dropped_events(void) { return g_ev_dropped; }

int32_t agfx_win_get_framebuffer_size(uint32_t window_id, uint32_t ctx_gen, int32_t* out_w, int32_t* out_h) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s || !out_w || !out_h) return 0;
    glfwGetFramebufferSize(s->handle, out_w, out_h);
    return 1;
}

int32_t agfx_win_get_window_size(uint32_t window_id, uint32_t ctx_gen, int32_t* out_w, int32_t* out_h) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s || !out_w || !out_h) return 0;
    glfwGetWindowSize(s->handle, out_w, out_h);
    return 1;
}

int32_t agfx_win_get_content_scale(uint32_t window_id, uint32_t ctx_gen, float* out_x, float* out_y) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s || !out_x || !out_y) return 0;
    glfwGetWindowContentScale(s->handle, out_x, out_y);
    return 1;
}

int32_t agfx_win_make_current(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return 0;
    if (g_current_win == window_id && g_current_gen == ctx_gen) return 1;
    glfwMakeContextCurrent(s->handle);
    g_current_win = window_id;
    g_current_gen = ctx_gen;
    return 1;
}

void agfx_win_swap_buffers(uint32_t window_id, uint32_t ctx_gen) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return;
    glfwSwapBuffers(s->handle);
}

void agfx_win_set_vsync(uint32_t window_id, uint32_t ctx_gen, int32_t enabled) {
    if (!agfx_win_make_current(window_id, ctx_gen)) return;
    glfwSwapInterval(enabled ? 1 : 0);
}

void agfx_win_set_title(uint32_t window_id, uint32_t ctx_gen, const char* title_utf8) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s || !title_utf8) return;
    glfwSetWindowTitle(s->handle, title_utf8);
}

void agfx_win_set_cursor_mode(uint32_t window_id, uint32_t ctx_gen, int32_t mode) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return;
    int glfw_mode = GLFW_CURSOR_NORMAL;
    if (mode == 1) glfw_mode = GLFW_CURSOR_HIDDEN;
    else if (mode == 2) glfw_mode = GLFW_CURSOR_DISABLED;
    glfwSetInputMode(s->handle, GLFW_CURSOR, glfw_mode);
}

int32_t agfx_win_get_key(uint32_t window_id, uint32_t ctx_gen, int32_t key) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return 0;
    return glfwGetKey(s->handle, key) == GLFW_PRESS ? 1 : 0;
}

int32_t agfx_win_get_mouse_button(uint32_t window_id, uint32_t ctx_gen, int32_t button) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s) return 0;
    return glfwGetMouseButton(s->handle, button) == GLFW_PRESS ? 1 : 0;
}

int32_t agfx_win_get_cursor_pos(uint32_t window_id, uint32_t ctx_gen, double* out_x, double* out_y) {
    AgfxWinSlot* s = find_slot(window_id, ctx_gen);
    if (!s || !out_x || !out_y) return 0;
    glfwGetCursorPos(s->handle, out_x, out_y);
    return 1;
}

int32_t agfx_win_live_count(void) { return g_glfw_refcount; }
int32_t agfx_glfw_is_initialized(void) { return g_glfw_inited; }
int32_t agfx_win_active_platform(void) { return g_active_plat; }

uint32_t agfx_last_error(char* dst, uint32_t cap) {
    size_t n = strlen(g_last_err);
    if (!dst || cap == 0u) return (uint32_t)n;
    size_t copy = n < (size_t)(cap - 1u) ? n : (size_t)(cap - 1u);
    memcpy(dst, g_last_err, copy);
    dst[copy] = '\0';
    return (uint32_t)copy;
}

void agfx_clear_last_error(void) { g_last_err[0] = '\0'; }

uint8_t agfx_next_device_id(void) {
    uint32_t id = g_next_dev_id++;
    if (id == 0u || id > 255u) return 0u;
    return (uint8_t)id;
}

/* --------------------------------------------------------------------------
 * OpenGL 3.3+ Core loader & capability probe
 * -------------------------------------------------------------------------- */

static void* load_sym(const char* name, int32_t* ok_flag) {
    GLFWglproc p = glfwGetProcAddress(name);
    if (!p) {
        char buf[AGFX_ERROR_BUF_CAP];
        snprintf(buf, sizeof(buf), "missing required OpenGL symbol: %s", name);
        set_error(buf);
        *ok_flag = 0;
        return NULL;
    }
    return (void*)p;
}

#define LOAD_REQ(field, sym)                     \
    do {                                         \
        void* _p = load_sym(sym, &ok);           \
        if (!ok) return 0;                       \
        memcpy(&g_gl.field, &_p, sizeof(_p));    \
    } while (0)

#define LOAD_OPT(field, sym)                     \
    do {                                         \
        GLFWglproc _p = glfwGetProcAddress(sym); \
        void* _vp = (void*)_p;                   \
        memcpy(&g_gl.field, &_vp, sizeof(_vp));  \
    } while (0)

static int32_t has_extension(const char* ext_name) {
    if (!g_gl.GetIntegerv || !g_gl.GetStringi || !ext_name) return 0;
    GLint num = 0;
    g_gl.GetIntegerv(GL_NUM_EXTENSIONS, &num);
    for (GLint i = 0; i < num; ++i) {
        const GLubyte* e = g_gl.GetStringi(GL_EXTENSIONS, (GLuint)i);
        if (e && strcmp((const char*)e, ext_name) == 0) return 1;
    }
    return 0;
}

int32_t agfx_gl_load(uint32_t window_id, uint32_t ctx_gen, AgfxGlInfo* out_info) {
    agfx_clear_last_error();
    if (!agfx_win_make_current(window_id, ctx_gen)) {
        set_error("cannot load OpenGL: context is not alive");
        return 0;
    }
    memset(&g_gl, 0, sizeof(g_gl));
    memset(&g_caps, 0, sizeof(g_caps));
    g_gl_loaded = 0;

    int32_t ok = 1;
    LOAD_REQ(GetError,                        "glGetError");
    LOAD_REQ(GetIntegerv,                     "glGetIntegerv");
    LOAD_REQ(GetFloatv,                       "glGetFloatv");
    LOAD_REQ(GetString,                       "glGetString");
    LOAD_REQ(GetStringi,                      "glGetStringi");
    LOAD_REQ(Viewport,                        "glViewport");
    LOAD_REQ(Scissor,                         "glScissor");
    LOAD_REQ(Enable,                          "glEnable");
    LOAD_REQ(Disable,                         "glDisable");
    LOAD_REQ(ClearColor,                      "glClearColor");
    LOAD_REQ(ClearDepth,                      "glClearDepth");
    LOAD_REQ(Clear,                           "glClear");
    LOAD_REQ(DepthFunc,                       "glDepthFunc");
    LOAD_REQ(DepthMask,                       "glDepthMask");
    LOAD_REQ(CullFace,                        "glCullFace");
    LOAD_REQ(FrontFace,                       "glFrontFace");
    LOAD_REQ(BlendFunc,                       "glBlendFunc");
    LOAD_REQ(BlendFuncSeparate,               "glBlendFuncSeparate");
    LOAD_REQ(Finish,                          "glFinish");

    LOAD_REQ(GenBuffers,                      "glGenBuffers");
    LOAD_REQ(DeleteBuffers,                   "glDeleteBuffers");
    LOAD_REQ(BindBuffer,                      "glBindBuffer");
    LOAD_REQ(BindBufferBase,                  "glBindBufferBase");
    LOAD_REQ(BindBufferRange,                 "glBindBufferRange");
    LOAD_REQ(BufferData,                      "glBufferData");
    LOAD_REQ(BufferSubData,                   "glBufferSubData");

    LOAD_REQ(GenVertexArrays,                 "glGenVertexArrays");
    LOAD_REQ(DeleteVertexArrays,              "glDeleteVertexArrays");
    LOAD_REQ(BindVertexArray,                 "glBindVertexArray");
    LOAD_REQ(EnableVertexAttribArray,         "glEnableVertexAttribArray");
    LOAD_REQ(DisableVertexAttribArray,        "glDisableVertexAttribArray");
    LOAD_REQ(VertexAttribDivisor,             "glVertexAttribDivisor");
    LOAD_REQ(VertexAttribPointer,             "glVertexAttribPointer");

    LOAD_REQ(GenTextures,                     "glGenTextures");
    LOAD_REQ(DeleteTextures,                  "glDeleteTextures");
    LOAD_REQ(ActiveTexture,                   "glActiveTexture");
    LOAD_REQ(BindTexture,                     "glBindTexture");
    LOAD_REQ(TexImage2D,                      "glTexImage2D");
    LOAD_REQ(TexSubImage2D,                   "glTexSubImage2D");
    LOAD_REQ(TexParameteri,                   "glTexParameteri");
    LOAD_REQ(GenerateMipmap,                  "glGenerateMipmap");

    LOAD_REQ(GenSamplers,                     "glGenSamplers");
    LOAD_REQ(DeleteSamplers,                  "glDeleteSamplers");
    LOAD_REQ(BindSampler,                     "glBindSampler");
    LOAD_REQ(SamplerParameteri,               "glSamplerParameteri");
    LOAD_REQ(SamplerParameterf,               "glSamplerParameterf");

    LOAD_REQ(CreateShader,                    "glCreateShader");
    LOAD_REQ(DeleteShader,                    "glDeleteShader");
    LOAD_REQ(ShaderSource,                    "glShaderSource");
    LOAD_REQ(CompileShader,                   "glCompileShader");
    LOAD_REQ(GetShaderiv,                     "glGetShaderiv");
    LOAD_REQ(GetShaderInfoLog,                "glGetShaderInfoLog");

    LOAD_REQ(CreateProgram,                   "glCreateProgram");
    LOAD_REQ(DeleteProgram,                   "glDeleteProgram");
    LOAD_REQ(AttachShader,                    "glAttachShader");
    LOAD_REQ(DetachShader,                    "glDetachShader");
    LOAD_REQ(LinkProgram,                     "glLinkProgram");
    LOAD_REQ(GetProgramiv,                    "glGetProgramiv");
    LOAD_REQ(GetProgramInfoLog,               "glGetProgramInfoLog");
    LOAD_REQ(UseProgram,                      "glUseProgram");

    LOAD_REQ(GetUniformLocation,              "glGetUniformLocation");
    LOAD_REQ(Uniform1i,                       "glUniform1i");
    LOAD_REQ(Uniform1f,                       "glUniform1f");
    LOAD_REQ(Uniform2f,                       "glUniform2f");
    LOAD_REQ(Uniform3f,                       "glUniform3f");
    LOAD_REQ(Uniform4f,                       "glUniform4f");
    LOAD_REQ(UniformMatrix3fv,                "glUniformMatrix3fv");
    LOAD_REQ(UniformMatrix4fv,                "glUniformMatrix4fv");
    LOAD_REQ(GetUniformBlockIndex,            "glGetUniformBlockIndex");
    LOAD_REQ(UniformBlockBinding,             "glUniformBlockBinding");

    LOAD_REQ(GenFramebuffers,                 "glGenFramebuffers");
    LOAD_REQ(DeleteFramebuffers,              "glDeleteFramebuffers");
    LOAD_REQ(BindFramebuffer,                 "glBindFramebuffer");
    LOAD_REQ(FramebufferTexture2D,            "glFramebufferTexture2D");
    LOAD_REQ(CheckFramebufferStatus,          "glCheckFramebufferStatus");

    LOAD_REQ(DrawArrays,                      "glDrawArrays");
    LOAD_REQ(DrawElements,                    "glDrawElements");
    LOAD_REQ(DrawElementsBaseVertex,          "glDrawElementsBaseVertex");
    LOAD_REQ(DrawArraysInstanced,             "glDrawArraysInstanced");
    LOAD_REQ(DrawElementsInstancedBaseVertex, "glDrawElementsInstancedBaseVertex");
    LOAD_REQ(ReadPixels,                      "glReadPixels");
    LOAD_REQ(PixelStorei,                     "glPixelStorei");
    LOAD_REQ(MapBufferRange,                  "glMapBufferRange");
    LOAD_REQ(UnmapBuffer,                     "glUnmapBuffer");
    LOAD_REQ(GenQueries,                      "glGenQueries");
    LOAD_REQ(DeleteQueries,                   "glDeleteQueries");
    LOAD_REQ(BeginQuery,                      "glBeginQuery");
    LOAD_REQ(EndQuery,                        "glEndQuery");
    LOAD_REQ(GetQueryObjectuiv,               "glGetQueryObjectuiv");
    LOAD_REQ(GetQueryObjectui64v,             "glGetQueryObjectui64v");

    GLint maj = 0, min = 0;
    g_gl.GetIntegerv(GL_MAJOR_VERSION, &maj);
    g_gl.GetIntegerv(GL_MINOR_VERSION, &min);
    if (maj < 3 || (maj == 3 && min < 3)) {
        char buf[AGFX_ERROR_BUF_CAP];
        snprintf(buf, sizeof(buf), "OpenGL 3.3+ Core required, got %d.%d", maj, min);
        set_error(buf);
        return 0;
    }

    int32_t ver_ge_42 = (maj > 4 || (maj == 4 && min >= 2));
    int32_t ver_ge_43 = (maj > 4 || (maj == 4 && min >= 3));
    int32_t ver_ge_44 = (maj > 4 || (maj == 4 && min >= 4));
    int32_t ver_ge_45 = (maj > 4 || (maj == 4 && min >= 5));
    int32_t ver_ge_46 = (maj > 4 || (maj == 4 && min >= 6));

    g_caps.major = maj;
    g_caps.minor = min;
    g_caps.has_dsa = (ver_ge_45 || has_extension("GL_ARB_direct_state_access"));
    g_caps.has_buffer_storage = (ver_ge_44 || has_extension("GL_ARB_buffer_storage"));
    g_caps.has_tex_storage = (ver_ge_42 || has_extension("GL_ARB_texture_storage"));
    g_caps.has_attrib_binding = (ver_ge_43 || has_extension("GL_ARB_vertex_attrib_binding"));
    g_caps.has_base_instance = (ver_ge_42 || has_extension("GL_ARB_base_instance"));
    g_caps.has_ssbo = (ver_ge_43 || has_extension("GL_ARB_shader_storage_buffer_object"));
    g_caps.has_mdi = (ver_ge_43 || has_extension("GL_ARB_multi_draw_indirect"));
    g_caps.has_timer_query = (maj > 3 || (maj == 3 && min >= 3) || has_extension("GL_ARB_timer_query"));
    g_caps.has_anisotropy = (ver_ge_46 || has_extension("GL_EXT_texture_filter_anisotropic"));
    g_caps.has_clip_control = (ver_ge_45 || has_extension("GL_ARB_clip_control"));

    if (g_caps.has_buffer_storage) {
        LOAD_OPT(BufferStorage, "glBufferStorage");
        if (!g_gl.BufferStorage) g_caps.has_buffer_storage = 0;
    }

    if (ver_ge_43 || has_extension("GL_KHR_debug")) {
        LOAD_OPT(DebugMessageCallback, "glDebugMessageCallback");
        LOAD_OPT(DebugMessageControl,  "glDebugMessageControl");
        if (g_gl.DebugMessageCallback) g_caps.has_khr_debug = 1;
    }

    g_gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &g_caps.max_texture_size);
    g_gl.GetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &g_caps.max_texture_units);
    g_gl.GetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &g_caps.max_ubo_size);
    g_gl.GetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &g_caps.max_ubo_bindings);
    g_gl.GetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &g_caps.ubo_offset_align);
    g_gl.GetIntegerv(GL_MAX_VERTEX_ATTRIBS, &g_caps.max_vertex_attribs);
    g_gl.GetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &g_caps.max_color_attachments);
    g_gl.GetIntegerv(GL_MAX_SAMPLES, &g_caps.max_samples);
    if (g_caps.has_anisotropy) {
        g_gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &g_caps.max_anisotropy);
    } else {
        g_caps.max_anisotropy = 1.0f;
    }

    g_gl_loaded = 1;
    if (out_info) {
        out_info->major = g_caps.major;
        out_info->minor = g_caps.minor;
        out_info->has_khr_debug = g_caps.has_khr_debug;
        out_info->has_timer_query = g_caps.has_timer_query;
    }
    return 1;
}

int32_t agfx_gl_query_caps(AgfxGlCaps* out_caps) {
    if (!g_gl_loaded || !out_caps) return 0;
    *out_caps = g_caps;
    return 1;
}

int32_t agfx_gl_enable_debug(int32_t synchronous) {
    if (!g_gl_loaded || !g_caps.has_khr_debug || !g_gl.DebugMessageCallback) return 0;
    g_gl.Enable(GL_DEBUG_OUTPUT);
    if (synchronous) g_gl.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    g_gl.DebugMessageCallback(cb_gl_debug, NULL);
    if (g_gl.DebugMessageControl) {
        g_gl.DebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, NULL, GL_FALSE);
    }
    return 1;
}

int32_t agfx_gl_pop_debug_msg(AgfxDebugMsg* out_msg) {
    if (!out_msg || g_dbg_count == 0u) return 0;
    *out_msg = g_dbg_msgs[g_dbg_head];
    g_dbg_head = (g_dbg_head + 1u) % AGFX_DEBUG_QUEUE_CAP;
    g_dbg_count--;
    return 1;
}

void agfx_gl_clear_debug_msgs(void) {
    g_dbg_head = 0u;
    g_dbg_tail = 0u;
    g_dbg_count = 0u;
}

const char* agfx_gl_get_string_ascii(uint32_t name) {
    if (!g_gl_loaded || !g_gl.GetString) return "";
    const GLubyte* s = g_gl.GetString((GLenum)name);
    return s ? (const char*)s : "";
}

/* --------------------------------------------------------------------------
 * Thin GL 3.3+ Core entry point wrappers
 * -------------------------------------------------------------------------- */

uint32_t agfx_gl_get_error(void) { return g_gl_loaded ? (uint32_t)g_gl.GetError() : 0u; }
void agfx_gl_get_integerv(uint32_t pname, int32_t* out_data) { if (g_gl_loaded) g_gl.GetIntegerv((GLenum)pname, out_data); }
void agfx_gl_viewport(int32_t x, int32_t y, int32_t w, int32_t h) { if (g_gl_loaded) g_gl.Viewport(x, y, w, h); }
void agfx_gl_scissor(int32_t x, int32_t y, int32_t w, int32_t h) { if (g_gl_loaded) g_gl.Scissor(x, y, w, h); }
void agfx_gl_enable(uint32_t cap) { if (g_gl_loaded) g_gl.Enable((GLenum)cap); }
void agfx_gl_disable(uint32_t cap) { if (g_gl_loaded) g_gl.Disable((GLenum)cap); }
void agfx_gl_clear_color(float r, float g, float b, float a) { if (g_gl_loaded) g_gl.ClearColor(r, g, b, a); }
void agfx_gl_clear_depth(double d) { if (g_gl_loaded) g_gl.ClearDepth(d); }
void agfx_gl_clear(uint32_t mask) { if (g_gl_loaded) g_gl.Clear((GLbitfield)mask); }
void agfx_gl_depth_func(uint32_t func) { if (g_gl_loaded) g_gl.DepthFunc((GLenum)func); }
void agfx_gl_depth_mask(uint8_t flag) { if (g_gl_loaded) g_gl.DepthMask((GLboolean)flag); }
void agfx_gl_cull_face(uint32_t mode) { if (g_gl_loaded) g_gl.CullFace((GLenum)mode); }
void agfx_gl_front_face(uint32_t mode) { if (g_gl_loaded) g_gl.FrontFace((GLenum)mode); }
void agfx_gl_blend_func(uint32_t sf, uint32_t df) { if (g_gl_loaded) g_gl.BlendFunc((GLenum)sf, (GLenum)df); }
void agfx_gl_blend_func_separate(uint32_t sr, uint32_t dr, uint32_t sa, uint32_t da) {
    if (g_gl_loaded) g_gl.BlendFuncSeparate((GLenum)sr, (GLenum)dr, (GLenum)sa, (GLenum)da);
}
void agfx_gl_finish(void) { if (g_gl_loaded) g_gl.Finish(); }

void agfx_gl_gen_buffers(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenBuffers(n, out_ids); }
void agfx_gl_delete_buffers(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteBuffers(n, ids); }
void agfx_gl_bind_buffer(uint32_t target, uint32_t id) { if (g_gl_loaded) g_gl.BindBuffer((GLenum)target, id); }
void agfx_gl_bind_buffer_base(uint32_t target, uint32_t index, uint32_t id) {
    if (g_gl_loaded) g_gl.BindBufferBase((GLenum)target, index, id);
}
void agfx_gl_bind_buffer_range(uint32_t target, uint32_t index, uint32_t id, ptrdiff_t offset, ptrdiff_t size) {
    if (g_gl_loaded) g_gl.BindBufferRange((GLenum)target, index, id, (GLintptr)offset, (GLsizeiptr)size);
}
void agfx_gl_buffer_data(uint32_t target, ptrdiff_t size, const void* data, uint32_t usage) {
    if (g_gl_loaded) g_gl.BufferData((GLenum)target, (GLsizeiptr)size, data, (GLenum)usage);
}
void agfx_gl_buffer_sub_data(uint32_t target, ptrdiff_t offset, ptrdiff_t size, const void* data) {
    if (g_gl_loaded) g_gl.BufferSubData((GLenum)target, (GLintptr)offset, (GLsizeiptr)size, data);
}

void agfx_gl_gen_vertex_arrays(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenVertexArrays(n, out_ids); }
void agfx_gl_delete_vertex_arrays(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteVertexArrays(n, ids); }
void agfx_gl_bind_vertex_array(uint32_t id) { if (g_gl_loaded) g_gl.BindVertexArray(id); }
void agfx_gl_enable_vertex_attrib_array(uint32_t index) { if (g_gl_loaded) g_gl.EnableVertexAttribArray(index); }
void agfx_gl_disable_vertex_attrib_array(uint32_t index) { if (g_gl_loaded) g_gl.DisableVertexAttribArray(index); }
void agfx_gl_vertex_attrib_divisor(uint32_t index, uint32_t divisor) { if (g_gl_loaded) g_gl.VertexAttribDivisor(index, divisor); }
void agfx_gl_vertex_attrib_pointer(uint32_t index, int32_t size, uint32_t type, uint8_t normalized, int32_t stride, uintptr_t byte_offset) {
    if (g_gl_loaded) g_gl.VertexAttribPointer(index, size, (GLenum)type, (GLboolean)normalized, stride, (const void*)byte_offset);
}

void agfx_gl_gen_textures(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenTextures(n, out_ids); }
void agfx_gl_delete_textures(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteTextures(n, ids); }
void agfx_gl_active_texture(uint32_t unit) { if (g_gl_loaded) g_gl.ActiveTexture((GLenum)unit); }
void agfx_gl_bind_texture(uint32_t target, uint32_t id) { if (g_gl_loaded) g_gl.BindTexture((GLenum)target, id); }
void agfx_gl_tex_image_2d(uint32_t target, int32_t level, int32_t internal_format, int32_t w, int32_t h, int32_t border, uint32_t format, uint32_t type, const void* pixels) {
    if (g_gl_loaded) g_gl.TexImage2D((GLenum)target, level, internal_format, w, h, border, (GLenum)format, (GLenum)type, pixels);
}
void agfx_gl_tex_sub_image_2d(uint32_t target, int32_t level, int32_t xo, int32_t yo, int32_t w, int32_t h, uint32_t format, uint32_t type, const void* pixels) {
    if (g_gl_loaded) g_gl.TexSubImage2D((GLenum)target, level, xo, yo, w, h, (GLenum)format, (GLenum)type, pixels);
}
void agfx_gl_tex_parameteri(uint32_t target, uint32_t pname, int32_t param) { if (g_gl_loaded) g_gl.TexParameteri((GLenum)target, (GLenum)pname, param); }
void agfx_gl_generate_mipmap(uint32_t target) { if (g_gl_loaded) g_gl.GenerateMipmap((GLenum)target); }

void agfx_gl_gen_samplers(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenSamplers(n, out_ids); }
void agfx_gl_delete_samplers(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteSamplers(n, ids); }
void agfx_gl_bind_sampler(uint32_t unit, uint32_t id) { if (g_gl_loaded) g_gl.BindSampler(unit, id); }
void agfx_gl_sampler_parameteri(uint32_t sampler, uint32_t pname, int32_t param) { if (g_gl_loaded) g_gl.SamplerParameteri(sampler, (GLenum)pname, param); }
void agfx_gl_sampler_parameterf(uint32_t sampler, uint32_t pname, float param) { if (g_gl_loaded) g_gl.SamplerParameterf(sampler, (GLenum)pname, param); }

uint32_t agfx_gl_create_shader(uint32_t type) { return g_gl_loaded ? g_gl.CreateShader((GLenum)type) : 0u; }
void agfx_gl_delete_shader(uint32_t shader) { if (g_gl_loaded) g_gl.DeleteShader(shader); }
void agfx_gl_shader_source_len(uint32_t shader, const char* src, int32_t len) {
    if (g_gl_loaded) { const GLchar* s = src; GLint l = len; g_gl.ShaderSource(shader, 1, &s, &l); }
}
void agfx_gl_compile_shader(uint32_t shader) { if (g_gl_loaded) g_gl.CompileShader(shader); }
void agfx_gl_get_shaderiv(uint32_t shader, uint32_t pname, int32_t* out_val) { if (g_gl_loaded) g_gl.GetShaderiv(shader, (GLenum)pname, out_val); }
void agfx_gl_get_shader_info_log(uint32_t shader, int32_t cap, int32_t* out_len, char* out_log) {
    if (g_gl_loaded) g_gl.GetShaderInfoLog(shader, cap, out_len, out_log);
}

uint32_t agfx_gl_create_program(void) { return g_gl_loaded ? g_gl.CreateProgram() : 0u; }
void agfx_gl_delete_program(uint32_t program) { if (g_gl_loaded) g_gl.DeleteProgram(program); }
void agfx_gl_attach_shader(uint32_t program, uint32_t shader) { if (g_gl_loaded) g_gl.AttachShader(program, shader); }
void agfx_gl_detach_shader(uint32_t program, uint32_t shader) { if (g_gl_loaded) g_gl.DetachShader(program, shader); }
void agfx_gl_link_program(uint32_t program) { if (g_gl_loaded) g_gl.LinkProgram(program); }
void agfx_gl_get_programiv(uint32_t program, uint32_t pname, int32_t* out_val) { if (g_gl_loaded) g_gl.GetProgramiv(program, (GLenum)pname, out_val); }
void agfx_gl_get_program_info_log(uint32_t program, int32_t cap, int32_t* out_len, char* out_log) {
    if (g_gl_loaded) g_gl.GetProgramInfoLog(program, cap, out_len, out_log);
}
void agfx_gl_use_program(uint32_t program) { if (g_gl_loaded) g_gl.UseProgram(program); }

int32_t agfx_gl_get_uniform_location(uint32_t program, const char* name) {
    return g_gl_loaded ? g_gl.GetUniformLocation(program, name) : -1;
}
void agfx_gl_uniform1i(int32_t loc, int32_t v0) { if (g_gl_loaded && loc >= 0) g_gl.Uniform1i(loc, v0); }
void agfx_gl_uniform1f(int32_t loc, float v0) { if (g_gl_loaded && loc >= 0) g_gl.Uniform1f(loc, v0); }
void agfx_gl_uniform2f(int32_t loc, float v0, float v1) { if (g_gl_loaded && loc >= 0) g_gl.Uniform2f(loc, v0, v1); }
void agfx_gl_uniform3f(int32_t loc, float v0, float v1, float v2) { if (g_gl_loaded && loc >= 0) g_gl.Uniform3f(loc, v0, v1, v2); }
void agfx_gl_uniform4f(int32_t loc, float v0, float v1, float v2, float v3) { if (g_gl_loaded && loc >= 0) g_gl.Uniform4f(loc, v0, v1, v2, v3); }
void agfx_gl_uniform_matrix3fv(int32_t loc, int32_t count, uint8_t transpose, const float* val) {
    if (g_gl_loaded && loc >= 0) g_gl.UniformMatrix3fv(loc, count, (GLboolean)transpose, val);
}
void agfx_gl_uniform_matrix4fv(int32_t loc, int32_t count, uint8_t transpose, const float* val) {
    if (g_gl_loaded && loc >= 0) g_gl.UniformMatrix4fv(loc, count, (GLboolean)transpose, val);
}
uint32_t agfx_gl_get_uniform_block_index(uint32_t program, const char* name) {
    return g_gl_loaded ? g_gl.GetUniformBlockIndex(program, name) : 0xFFFFFFFFu;
}
void agfx_gl_uniform_block_binding(uint32_t program, uint32_t block_index, uint32_t binding) {
    if (g_gl_loaded) g_gl.UniformBlockBinding(program, block_index, binding);
}

void agfx_gl_gen_framebuffers(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenFramebuffers(n, out_ids); }
void agfx_gl_delete_framebuffers(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteFramebuffers(n, ids); }
void agfx_gl_bind_framebuffer(uint32_t target, uint32_t id) { if (g_gl_loaded) g_gl.BindFramebuffer((GLenum)target, id); }
void agfx_gl_framebuffer_texture_2d(uint32_t target, uint32_t attachment, uint32_t textarget, uint32_t texture, int32_t level) {
    if (g_gl_loaded) g_gl.FramebufferTexture2D((GLenum)target, (GLenum)attachment, (GLenum)textarget, texture, level);
}
uint32_t agfx_gl_check_framebuffer_status(uint32_t target) {
    return g_gl_loaded ? (uint32_t)g_gl.CheckFramebufferStatus((GLenum)target) : 0u;
}

void agfx_gl_buffer_storage(uint32_t target, ptrdiff_t size, const void* data, uint32_t flags) {
    if (g_gl_loaded && g_gl.BufferStorage) {
        g_gl.BufferStorage((GLenum)target, (GLsizeiptr)size, data, (GLbitfield)flags);
    }
}
void* agfx_gl_map_buffer_range(uint32_t target, ptrdiff_t offset, ptrdiff_t length, uint32_t access) {
    return (g_gl_loaded && g_gl.MapBufferRange)
        ? g_gl.MapBufferRange((GLenum)target, (GLintptr)offset, (GLsizeiptr)length, (GLbitfield)access)
        : NULL;
}
int32_t agfx_gl_unmap_buffer(uint32_t target) {
    return (g_gl_loaded && g_gl.UnmapBuffer) ? (int32_t)g_gl.UnmapBuffer((GLenum)target) : 0;
}

void agfx_gl_gen_queries(int32_t n, uint32_t* out_ids) { if (g_gl_loaded) g_gl.GenQueries(n, out_ids); }
void agfx_gl_delete_queries(int32_t n, const uint32_t* ids) { if (g_gl_loaded) g_gl.DeleteQueries(n, ids); }
void agfx_gl_begin_query(uint32_t target, uint32_t id) { if (g_gl_loaded) g_gl.BeginQuery((GLenum)target, id); }
void agfx_gl_end_query(uint32_t target) { if (g_gl_loaded) g_gl.EndQuery((GLenum)target); }
void agfx_gl_get_query_objectuiv(uint32_t id, uint32_t pname, uint32_t* out_val) {
    if (g_gl_loaded) g_gl.GetQueryObjectuiv(id, (GLenum)pname, out_val);
}
void agfx_gl_get_query_objectui64v(uint32_t id, uint32_t pname, uint64_t* out_val) {
    if (g_gl_loaded) g_gl.GetQueryObjectui64v(id, (GLenum)pname, out_val);
}

void agfx_gl_draw_arrays(uint32_t mode, int32_t first, int32_t count) {
    if (g_gl_loaded) g_gl.DrawArrays((GLenum)mode, first, count);
}
void agfx_gl_draw_elements(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset) {
    if (g_gl_loaded) g_gl.DrawElements((GLenum)mode, count, (GLenum)type, (const void*)byte_offset);
}
void agfx_gl_draw_elements_base_vertex(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset, int32_t base_vertex) {
    if (g_gl_loaded) g_gl.DrawElementsBaseVertex((GLenum)mode, count, (GLenum)type, (const void*)byte_offset, base_vertex);
}
void agfx_gl_draw_arrays_instanced(uint32_t mode, int32_t first, int32_t count, int32_t instance_count) {
    if (g_gl_loaded) g_gl.DrawArraysInstanced((GLenum)mode, first, count, instance_count);
}
void agfx_gl_draw_elements_instanced_base_vertex(uint32_t mode, int32_t count, uint32_t type, uintptr_t byte_offset, int32_t instance_count, int32_t base_vertex) {
    if (g_gl_loaded) g_gl.DrawElementsInstancedBaseVertex((GLenum)mode, count, (GLenum)type, (const void*)byte_offset, instance_count, base_vertex);
}
void agfx_gl_read_pixels(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t format, uint32_t type, void* out_data) {
    if (g_gl_loaded) g_gl.ReadPixels(x, y, w, h, (GLenum)format, (GLenum)type, out_data);
}
void agfx_gl_pixel_storei(uint32_t pname, int32_t param) { if (g_gl_loaded) g_gl.PixelStorei((GLenum)pname, param); }
