/* Separate Frame Tap adaptation of sysdvr-lite v1.3.1 sink_drm.c. */
#define _GNU_SOURCE
#include "sink.h"
#include "dock_notify.h"
#include "sink_nv12.h"
#include <stdatomic.h>
static atomic_int direct_test_xor;
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "NV12 signal toggle requires lock-free atomic");
void sink_drm_toggle_nv12(void) {
    atomic_fetch_xor_explicit(&direct_test_xor, 1, memory_order_relaxed);
}
#include "status_led.h"
#include "hdmi_audio.h"
#include "hdmi_warning.h"
#include "waiting_screen.h"
#include "font.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#ifdef HAVE_GL
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <gbm.h>
#include <drm_fourcc.h>
#endif

/* Plain KMS output without X/Wayland. The H618 display engine in mainline has no YUV
 * planes, so frames are converted to XRGB8888 on the CPU into a dumb buffer. The video is
 * shown 1:1 (centered), the display mode is chosen to match it, never scaled. */

typedef struct { uint32_t handle, fb, pitch; size_t size; uint8_t *map; int prime; unsigned fbo, tex; void *img; } dbuf;

typedef struct {
    int fd;
    uint32_t crtc, conn;
    drmModeModeInfo mode;
    drmModeCrtc *saved;
    pthread_mutex_t lock;        /* show() runs in the decode thread, idle()/resume() in the reader thread */
    int idle;
    int video_error;
    int waiting, waiting_valid, waiting_game, waiting_warning;
    char waiting_decoder[32], waiting_audio[128];
    int vw, vh;                  /* size of the video */
    int exact;                   /* the mode has the size of the video */
    int scale;                   /* fit the picture to the display when the sizes differ (GPU path only) */
    int gone;                    /* the display is switched off or unplugged: nothing is drawn */
    uint64_t audio_check_ns;
    uint32_t audio_blob;
    int audio_support, edid_available;
    hdmi_warning_timer audio_warning;
    uint64_t check_ns;           /* last time the connector was looked at */
    dbuf buf[2];
    int back, flip_pending, first;
    nv12_scanout *direct; int direct_tried;
    int diagnostic_mode;
    uint64_t inflight_ready; double work_sum,work_samples[150];
    sft_frame_timing inflight_timing;
    double stage_samples[SFT_TIMING_STAGES][150];unsigned stage_n;
    uint64_t inflight_recv;      /* arrival time of the frame in the pending flip */
    double lat_sum, lat_max, lat_samples[150]; unsigned lat_n;
    uint64_t cadence_prev; double cadence_sum, cadence_max;
    unsigned cadence_n,cadence_long;
#ifdef HAVE_GL
    int gl_ok, gl_tried, gbm_fd;
    struct gbm_device *gbm;
    EGLDisplay dpy; EGLContext ctx;
    unsigned prog; int loc_pos;
    void *src_img[16]; int src_fd[16];
    PFNEGLCREATEIMAGEKHRPROC create_image;
    PFNEGLDESTROYIMAGEKHRPROC destroy_image;
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_target;
#endif
} drm;

static int make_buf(drm *d, dbuf *b)
{
    struct drm_mode_create_dumb cr = { .width = d->mode.hdisplay, .height = d->mode.vdisplay, .bpp = 32 };
    if (drmIoctl(d->fd, DRM_IOCTL_MODE_CREATE_DUMB, &cr)) return -1;
    b->handle = cr.handle; b->pitch = cr.pitch; b->size = cr.size;
    if (drmModeAddFB(d->fd, cr.width, cr.height, 24, 32, cr.pitch, cr.handle, &b->fb)) return -1;
    struct drm_mode_map_dumb mp = { .handle = cr.handle };
    if (drmIoctl(d->fd, DRM_IOCTL_MODE_MAP_DUMB, &mp)) return -1;
    b->map = mmap(NULL, cr.size, PROT_READ | PROT_WRITE, MAP_SHARED, d->fd, mp.offset);
    if (b->map == MAP_FAILED) return -1;
    memset(b->map, 0, cr.size);
    return 0;
}

static inline uint8_t clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* NV12 (BT.709 limited range) -> XRGB8888, 1:1, centered, clipped to the buffer */
static void __attribute__((unused)) convert(const frame *f, dbuf *b, int bw, int bh)
{
    int ox = (bw - f->width) / 2, oy = (bh - f->height) / 2;
    int w = f->width, h = f->height, sx = 0, sy = 0;
    if (ox < 0) { sx = -ox; w += ox; ox = 0; }
    if (oy < 0) { sy = -oy; h += oy; oy = 0; }
    if (w > bw) w = bw;
    if (h > bh) h = bh;
    sx &= ~1; sy &= ~1;
    for (int y = 0; y < h; y++) {
        const uint8_t *Y = f->data[0] + (size_t)(y + sy) * f->stride[0] + sx;
        const uint8_t *UV = f->data[1] + (size_t)((y + sy) >> 1) * f->stride[1] + (f->fmt == PIX_NV12 ? sx : sx / 2);
        const uint8_t *V = f->data[2] ? f->data[2] + (size_t)((y + sy) >> 1) * f->stride[2] + sx / 2 : NULL;
        uint32_t *out = (uint32_t *)(b->map + (size_t)(y + oy) * b->pitch) + ox;
        for (int x = 0; x < w; x += 2) {
            int u, v;
            if (f->fmt == PIX_NV12) { u = UV[x] - 128; v = UV[x + 1] - 128; }
            else { u = UV[x >> 1] - 128; v = V[x >> 1] - 128; }
            int rv = 459 * v, gv = -55 * u - 136 * v, bu = 541 * u;
            for (int k = 0; k < 2; k++) {
                int yy = 298 * (Y[x + k] - 16) + 128;
                out[x + k] = (uint32_t)clamp8((yy + rv) >> 8) << 16 | clamp8((yy + gv) >> 8) << 8 | clamp8((yy + bu) >> 8);
            }
        }
    }
}

static int compare_double(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;return (x>y)-(x<y);
}
static void on_flip(int fd, unsigned seq, unsigned sec, unsigned usec, void *data)
{
    drm *d = data;
    d->flip_pending=0;
    if (!getenv("SYSDVR_LATENCY") || !d->inflight_recv) return;
    /* vblank time of the flip (CLOCK_MONOTONIC) minus the arrival time of the frame's packet */
    double ms = ((uint64_t)sec * 1000000ull + usec) / 1e3 - d->inflight_recv / 1e6;
    uint64_t tick=(uint64_t)sec*1000000000ull+(uint64_t)usec*1000;
    if(d->cadence_prev && tick>d->cadence_prev) {
        double dt=(tick-d->cadence_prev)/1e6;
        d->cadence_sum+=dt;d->cadence_n++;
        if(dt>d->cadence_max)d->cadence_max=dt;
        if(dt>42)d->cadence_long++;
    }
    d->cadence_prev=tick;
    /* Optional per-frame evidence, no scheduling or buffering policy change. */
    static FILE *trace;
    static int trace_opened;
    static unsigned trace_frames;
    if(!trace_opened) {
        trace_opened=1;
        const char *path=getenv("SYSDVR_VIDEO_TRACE");
        if(path) { trace=fopen(path,"wx");if(!trace)perror("video trace"); }
    }
    if(trace && trace_frames<9000) {
        const sft_frame_timing *t=&d->inflight_timing;
        fprintf(trace,"%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%u,%d\n",
                (unsigned long long)d->inflight_recv,(unsigned long long)d->inflight_ready,(unsigned long long)tick,
                (unsigned long long)t->usb_first_ns,(unsigned long long)t->assembled_ns,
                (unsigned long long)t->enqueued_ns,(unsigned long long)t->dequeued_ns,
                (unsigned long long)t->decode_start_ns,(unsigned long long)t->decoded_ns,
                (unsigned long long)t->show_ns,t->sequence,d->diagnostic_mode);
        trace_frames++;
        if(trace_frames%150==0)fflush(trace);
        if(trace_frames==9000){fclose(trace);trace=NULL;fprintf(stderr,"video trace: 9000-frame capture complete\n");}
    }
    uint64_t stage_times[10];
    if(sft_stage_times(&d->inflight_timing,d->inflight_ready,tick,stage_times)) {
        for(int k=0;k<SFT_TIMING_STAGES;k++)d->stage_samples[k][d->stage_n]=(stage_times[k+1]-stage_times[k])/1e6;
        if(++d->stage_n==150) {
            static const char *names[SFT_TIMING_STAGES]={"usb_read_span","parser","enqueue","queue","prepare","decode","present_queue","render_submit","vblank_wait"};
            for(int k=0;k<SFT_TIMING_STAGES;k++) {
                double sum=0;for(int j=0;j<150;j++)sum+=d->stage_samples[k][j];
                qsort(d->stage_samples[k],150,sizeof(double),compare_double);
                fprintf(stderr,"video stage ms: %s avg %.3f p95 %.3f\n",names[k],sum/150,d->stage_samples[k][142]);
            }
            d->stage_n=0;
        }
    }
    double work=d->inflight_ready>=d->inflight_recv?(d->inflight_ready-d->inflight_recv)/1e6:0;
    d->work_samples[d->lat_n]=work;d->work_sum+=work;
    d->lat_samples[d->lat_n]=ms;
    d->lat_sum += ms; if (ms > d->lat_max) d->lat_max = ms;
    if (++d->lat_n == 150) {
        qsort(d->lat_samples,150,sizeof(double),compare_double);
        qsort(d->work_samples,150,sizeof(double),compare_double);
        fprintf(stderr,"video work ms: arrival -> HDMI submission avg %.3f p95 %.3f\n",d->work_sum/150,d->work_samples[142]);
        d->work_sum=0;
        fprintf(stderr,"latency ms: arrival -> on screen (vblank) avg %.2f p50 %.2f p95 %.2f max %.2f\n",
            d->lat_sum/150,d->lat_samples[74],d->lat_samples[142],d->lat_max);
        if(d->cadence_n)fprintf(stderr,"vblank cadence: %.2f fps max_interval_ms=%.2f gaps_over_42ms=%u/%u\n",
            d->cadence_n*1000.0/d->cadence_sum,d->cadence_max,d->cadence_long,d->cadence_n);
        d->lat_sum=d->lat_max=0;d->lat_n=0;
        d->cadence_sum=d->cadence_max=0;d->cadence_n=d->cadence_long=0;
    }
}

static void wait_flip(drm *d)
{
    while (d->flip_pending) {
        struct pollfd p = { d->fd, POLLIN, 0 };
        int rc=poll(&p,1,100);
        if(rc<0 && errno==EINTR)continue;
        if(rc<=0 || !(p.revents&POLLIN)) {
            fprintf(stderr,"drm: page flip did not complete; ending worker without reusing scanout\n");
            _Exit(1);
        }
        drmEventContext ev = { .version = 3, .page_flip_handler = on_flip };
        if(drmHandleEvent(d->fd,&ev))_Exit(1);
    }
}

static uint64_t now_ns(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}

/* Read the EDID attached to this exact DRM connector; no forced probes or modesets. */
static void check_hdmi_audio(drm *d, const drmModeConnector *c, int force)
{
    uint64_t now = now_ns();
    if (!force && now - d->audio_check_ns < 1000000000ull) return;
    d->audio_check_ns = now;
    hdmi_audio_support support = HDMI_AUDIO_UNKNOWN;
    uint32_t blob_id = 0;
    int edid_available=0;
    if (c && c->connection == DRM_MODE_CONNECTED) {
        for (int i = 0; i < c->count_props; i++) {
            drmModePropertyRes *prop = drmModeGetProperty(d->fd, c->props[i]);
            if (!prop) continue;
            int edid = !strcmp(prop->name, "EDID") && (prop->flags & DRM_MODE_PROP_BLOB);
            drmModeFreeProperty(prop);
            if (!edid) continue;
            blob_id = (uint32_t)c->prop_values[i];
            drmModePropertyBlobRes *blob = blob_id ? drmModeGetPropertyBlob(d->fd, blob_id) : NULL;
            if (blob) {
                edid_available=hdmi_edid_available(blob->data,blob->length);
                support = hdmi_audio_parse_edid(blob->data, blob->length);
                drmModeFreePropertyBlob(blob);
            }
            break;
        }
    }
    if(d->edid_available!=edid_available){d->edid_available=edid_available;d->waiting_valid=0;}
    if (d->audio_blob != blob_id) {
        d->waiting_valid = 0;
        d->audio_blob = blob_id;
        d->audio_warning.previous = -1; /* New display, including another unsupported display. */
    }
    if (d->audio_support != (int)support) {
        d->audio_support = support;
        fprintf(stderr, "HDMI audio: %s\n", support == HDMI_AUDIO_SUPPORTED ? "display supports stereo LPCM 48 kHz / 16 bit" :
                support == HDMI_AUDIO_UNSUPPORTED ? "display does not advertise stereo LPCM 48 kHz / 16 bit" :
                "display audio capabilities unknown");
    }
    hdmi_audio_set_support(support);
}

/* Prefer progressive 60Hz for reproducible timing and HDMI audio. Otherwise
 * choose the closest refresh at the requested resolution. Without an exact mode:
 * the picture is then shown 1:1 or scaled up as little as possible. SYSDVR_MODE=WxH forces a mode (testing). */
static int choose_mode(const drmModeConnector *c, int vw, int vh, int *exact)
{
    int best = -1;
    for (int i = 0; i < c->count_modes; i++) {
        const drmModeModeInfo *m = &c->modes[i];
        if ((m->flags & DRM_MODE_FLAG_INTERLACE) || m->hdisplay != vw || m->vdisplay != vh) continue;
        if (best < 0 || abs((int)m->vrefresh - 60) < abs((int)c->modes[best].vrefresh - 60)) best = i;
    }
    *exact = best >= 0;
    const char *forced = getenv("SYSDVR_MODE");
    int fw, fh;
    if (forced && sscanf(forced, "%dx%d", &fw, &fh) == 2) {
        for (int i = 0; i < c->count_modes; i++)
            if (c->modes[i].hdisplay == fw && c->modes[i].vdisplay == fh && !(c->modes[i].flags & DRM_MODE_FLAG_INTERLACE)) {
                *exact = fw == vw && fh == vh;
                return i;
            }
    }
    if (best >= 0) return best;
    long area = 0;
    for (int i = 0; i < c->count_modes; i++) {
        const drmModeModeInfo *m = &c->modes[i];
        if ((m->flags & DRM_MODE_FLAG_INTERLACE) || m->hdisplay < vw || m->vdisplay < vh) continue;
        long a = (long)m->hdisplay * m->vdisplay;
        if (best < 0 || a < area || (a == area && abs((int)m->vrefresh-60) < abs((int)c->modes[best].vrefresh-60))) { best = i; area = a; }
    }
    return best >= 0 ? best : 0;                    /* nothing is big enough: the connector's preferred mode */
}

/* Finds the connected display and the mode to use on it (also used again when the display comes back) */
static int pick_display(drm *d, int vw, int vh, int quiet)
{
    drmModeRes *r = drmModeGetResources(d->fd);
    drmModeConnector *c = NULL;
    for (int i = 0; r && i < r->count_connectors; i++) {
        c = drmModeGetConnector(d->fd, r->connectors[i]);
        if (c && c->connection == DRM_MODE_CONNECTED && c->count_modes) break;
        drmModeFreeConnector(c); c = NULL;
    }
    if (!c) {
        if (!quiet) fprintf(stderr, "drm: no connected display, waiting for one\n");
        drmModeFreeResources(r);
        return -1;
    }
    int exact;
    d->mode = c->modes[choose_mode(c, vw, vh, &exact)];
    d->exact = exact;
    d->conn = c->connector_id;
    check_hdmi_audio(d, c, 1);
    drmModeEncoder *e = c->encoder_id ? drmModeGetEncoder(d->fd, c->encoder_id) : NULL;
    d->crtc = e ? e->crtc_id : r->crtcs[0];
    if (e) drmModeFreeEncoder(e);
    if (!d->saved) d->saved = drmModeGetCrtc(d->fd, d->crtc);        /* the console's own state, put back later */
    drmModeFreeConnector(c);
    drmModeFreeResources(r);
    return 0;
}

/* The display was switched off, unplugged or replaced while streaming? Looked at twice a second.
 * Returns 1 when drawing makes sense. Called with the lock held. */
/* Changing the video mode needs the DRM master. Without it the stream keeps playing (sound!) and no picture ever appears,
 * silently: this happened when a second client had the display. Ask for it again; when it cannot be had, say so and end
 * (SIGTERM), so that systemd starts the client again. */
static int same_mode(const drmModeModeInfo *a,const drmModeModeInfo *b)
{
    return a->clock==b->clock && a->hdisplay==b->hdisplay &&
           a->hsync_start==b->hsync_start && a->hsync_end==b->hsync_end &&
           a->htotal==b->htotal && a->hskew==b->hskew &&
           a->vdisplay==b->vdisplay && a->vsync_start==b->vsync_start &&
           a->vsync_end==b->vsync_end && a->vtotal==b->vtotal &&
           a->vscan==b->vscan && a->flags==b->flags;
}

static int set_mode(drm *d, dbuf *b)
{
    /* Adopt the running HDMI timing with a vblank flip. A full modeset is
     * needed only after a real mode/connector change, never just a new owner. */
    if(getenv("SYSDVR_DOCK_HANDOFF")) {
        drmModeCrtc *current=drmModeGetCrtc(d->fd,d->crtc);
        int compatible=current && current->mode_valid && current->buffer_id &&
                       current->x==0 && current->y==0 && same_mode(&current->mode,&d->mode);
        drmModeFreeCrtc(current);
        if(compatible && !drmModePageFlip(d->fd,d->crtc,b->fb,DRM_MODE_PAGE_FLIP_EVENT,d)) {
            d->flip_pending=1;d->inflight_recv=0;
            fprintf(stderr,"drm: adopted scanout with vblank flip\n");
            return 0;
        }
    }
    int r = drmModeSetCrtc(d->fd, d->crtc, b->fb, 0, 0, &d->conn, 1, &d->mode);
    if (r == 0) return 0;
    int master = drmIsMaster(d->fd);
    fprintf(stderr, "drm: cannot set the video mode (error %d), %s the DRM master\n", r, master ? "this client is" : "this client is not");
    if (!master) {
        drmSetMaster(d->fd);
        if (drmIsMaster(d->fd) && drmModeSetCrtc(d->fd, d->crtc, b->fb, 0, 0, &d->conn, 1, &d->mode) == 0) {
            fprintf(stderr, "drm: became the DRM master again\n");
            return 0;
        }
        fprintf(stderr, "drm: another program has the display, ending so that the service starts again\n");
        raise(SIGTERM);
    }
    return -1;
}

static int display_ok(drm *d, int vw, int vh)
{
    uint64_t t = now_ns();
    if (t - d->check_ns < 500000000ull) return !d->gone;
    d->check_ns = t;
    drmModeConnector *c = drmModeGetConnectorCurrent(d->fd, d->conn);
    int connected = c && c->connection == DRM_MODE_CONNECTED;
    check_hdmi_audio(d, c, 0);
    drmModeFreeConnector(c);
    if (!connected) {
        if (!d->gone) { fprintf(stderr, "drm: the display went away\n"); d->gone = 1; }
        return 0;
    }
    if (!d->gone) return 1;
    int ow = d->mode.hdisplay, oh = d->mode.vdisplay;
    if (pick_display(d, vw, vh, 1)) return 0;
    d->gone = 0;
    if (d->mode.hdisplay != ow || d->mode.vdisplay != oh) {         /* the buffers have the old size: start over */
        fprintf(stderr, "drm: a different display (%dx%d -> %dx%d), restarting\n", ow, oh, d->mode.hdisplay, d->mode.vdisplay);
        raise(SIGTERM);
        return 0;
    }
    fprintf(stderr, "drm: the display is back\n");
    d->first = 1;                                                    /* set the mode again */
    return 1;
}

#ifdef HAVE_GL
static const char *VS =
    "attribute vec2 p; varying highp vec2 t; uniform vec2 uv_scale;\n"
    "void main() { t = vec2(p.x * 0.5 + 0.5, 0.5 + p.y * 0.5) * uv_scale; gl_Position = vec4(p, 0.0, 1.0); }\n";
static const char *FS =
    "#extension GL_OES_EGL_image_external : require\n"
    "precision mediump float; varying highp vec2 t; uniform highp vec2 uv_max; uniform samplerExternalOES s;\n"
    "void main() { gl_FragColor = vec4(texture2D(s, min(t, uv_max)).rgb, 1.0); }\n";

static unsigned compile(unsigned type, const char *src)
{
    unsigned sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    int ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(sh, sizeof log, NULL, log); fprintf(stderr, "gl: shader: %s\n", log); return 0; }
    return sh;
}

static int gl_init(drm *d)
{
    d->gbm_fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
    if (d->gbm_fd < 0) return -1;
    d->gbm = gbm_create_device(d->gbm_fd);
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_dpy = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (!d->gbm || !get_dpy) return -1;
    d->dpy = get_dpy(EGL_PLATFORM_GBM_KHR, d->gbm, NULL);
    EGLint maj, min;
    if (!eglInitialize(d->dpy, &maj, &min)) return -1;
    const char *ext = eglQueryString(d->dpy, EGL_EXTENSIONS);
    if (!strstr(ext, "EGL_EXT_image_dma_buf_import") || !strstr(ext, "EGL_KHR_surfaceless_context")) {
        fprintf(stderr, "gl: missing EGL extensions\n"); return -1;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
    EGLConfig cfg; EGLint n;
    if (!eglChooseConfig(d->dpy, ca, &cfg, 1, &n) || !n) return -1;
    EGLint cx[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    d->ctx = eglCreateContext(d->dpy, cfg, EGL_NO_CONTEXT, cx);
    if (d->ctx == EGL_NO_CONTEXT || !eglMakeCurrent(d->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, d->ctx)) return -1;
    d->create_image = (void *)eglGetProcAddress("eglCreateImageKHR");
    d->destroy_image = (void *)eglGetProcAddress("eglDestroyImageKHR");
    d->image_target = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!d->create_image || !d->image_target) return -1;
    fprintf(stderr, "gl: %s / %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));

    unsigned vs = compile(GL_VERTEX_SHADER, VS), fs = compile(GL_FRAGMENT_SHADER, FS);
    if (!vs || !fs) return -1;
    d->prog = glCreateProgram();
    glAttachShader(d->prog, vs); glAttachShader(d->prog, fs);
    glBindAttribLocation(d->prog, 0, "p");
    glLinkProgram(d->prog);
    int ok = 0; glGetProgramiv(d->prog, GL_LINK_STATUS, &ok);
    if (!ok) { fprintf(stderr, "gl: link failed\n"); return -1; }

    /* render targets: the same dumb buffers that KMS scans out, shared through dmabuf */
    for (int i = 0; i < 2; i++) {
        dbuf *b = &d->buf[i];
        if (drmPrimeHandleToFD(d->fd, b->handle, DRM_CLOEXEC | DRM_RDWR, &b->prime)) { perror("gl: prime export"); return -1; }
        EGLint ia[] = { EGL_WIDTH, d->mode.hdisplay, EGL_HEIGHT, d->mode.vdisplay,
            EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_XRGB8888,
            EGL_DMA_BUF_PLANE0_FD_EXT, b->prime, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
            EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)b->pitch, EGL_NONE };
        b->img = d->create_image(d->dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, ia);
        if (!b->img) { fprintf(stderr, "gl: cannot import scanout buffer (0x%x)\n", eglGetError()); return -1; }
        glGenTextures(1, &b->tex);
        glBindTexture(GL_TEXTURE_2D, b->tex);
        d->image_target(GL_TEXTURE_2D, b->img);
        glGenFramebuffers(1, &b->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, b->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, b->tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "gl: scanout fbo incomplete\n"); return -1; }
    }
    for (int i = 0; i < 16; i++) d->src_fd[i] = -1;
    return 0;
}

/* Returns 0 if the frame was drawn into the back buffer */
static int gl_draw(drm *d, const frame *f, dbuf *b)
{
    int id = f->buf_id & 15;
    if (d->src_fd[id] != f->dmabuf_fd || !d->src_img[id]) {
        if (d->src_img[id]) d->destroy_image(d->dpy, d->src_img[id]);
        EGLint ia[] = { EGL_WIDTH, f->width, EGL_HEIGHT, f->height,
            EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_NV12,
            EGL_DMA_BUF_PLANE0_FD_EXT, f->dmabuf_fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0, EGL_DMA_BUF_PLANE0_PITCH_EXT, f->stride[0],
            EGL_DMA_BUF_PLANE1_FD_EXT, f->dmabuf_fd, EGL_DMA_BUF_PLANE1_OFFSET_EXT, f->stride[0] * f->height, EGL_DMA_BUF_PLANE1_PITCH_EXT, f->stride[1],
            EGL_YUV_COLOR_SPACE_HINT_EXT, EGL_ITU_REC709_EXT, EGL_SAMPLE_RANGE_HINT_EXT, EGL_YUV_NARROW_RANGE_EXT, EGL_NONE };
        d->src_img[id] = d->create_image(d->dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, ia);
        d->src_fd[id] = f->dmabuf_fd;
        if (!d->src_img[id]) { fprintf(stderr, "gl: cannot import decoder buffer (0x%x)\n", eglGetError()); return -1; }
    }
    static unsigned tex;
    if (!tex) glGenTextures(1, &tex);
    glBindFramebuffer(GL_FRAMEBUFFER, b->fbo);
    int W = d->mode.hdisplay, H = d->mode.vdisplay;
    int visible_w = f->visible_width ? f->visible_width : f->width;
    int visible_h = f->visible_height ? f->visible_height : f->height;
    int pw = visible_w, ph = visible_h;                      /* size of the picture on screen */
    if (d->scale && (pw != W || ph != H)) {                 /* no mode of the video's size: fit it, keeping the aspect ratio */
        if ((long)W * ph <= (long)H * pw) { pw = W; ph = (int)((long)visible_h * W / visible_w); }
        else { ph = H; pw = (int)((long)visible_w * H / visible_h); }
    }
    if (pw != W || ph != H) { glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    glViewport((W - pw) / 2, (H - ph) / 2, pw, ph);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex);
    d->image_target(GL_TEXTURE_EXTERNAL_OES, d->src_img[id]);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glUseProgram(d->prog);
    glUniform2f(glGetUniformLocation(d->prog, "uv_scale"),
                (float)visible_w / f->width, (float)visible_h / f->height);
    /* The external NV12 sampler filters chroma at half resolution. Keep its
     * footprint within the last visible chroma sample, not aligned padding.
     * High precision coordinates avoid rounding this boundary into padding. */
    glUniform2f(glGetUniformLocation(d->prog, "uv_max"),
                visible_w < f->width ? (float)(visible_w - 1) / f->width : 1.0f,
                visible_h < f->height ? (float)(visible_h - 1) / f->height : 1.0f);
    static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glFinish();
    if (getenv("SYSDVR_GLDEBUG")) {
        unsigned char px[4] = {0};
        glReadPixels(W / 2, H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        static int n; if (n++ < 3) fprintf(stderr, "gl: err=0x%x fbo=0x%x center=%u,%u,%u,%u mapbyte=%u\n", glGetError(),
            glCheckFramebufferStatus(GL_FRAMEBUFFER), px[0], px[1], px[2], px[3], b->map[(H / 2) * b->pitch + (W / 2) * 4 + 2]);
    }
    return 0;
}
#endif

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }

static void gl_setup(drm *d)
{
#ifdef HAVE_GL
    if (!d->gl_tried) {     /* EGL contexts are per-thread: create it in the thread that draws */
        d->gl_tried = 1;
        if (!getenv("SYSDVR_NOGL")) {
            if (gl_init(d) == 0) { d->gl_ok = 1; fprintf(stderr, "drm: GPU conversion enabled\n"); }
            else fprintf(stderr, "drm: GPU path unavailable\n");
        }
    }
#else
    (void)d;
#endif
}

static int direct_requested(void)
{
    const char *mode=getenv("SFT_DIRECT_NV12");
    return (mode && !strcmp(mode,"1")) ^ atomic_load_explicit(&direct_test_xor,memory_order_relaxed);
}

static void direct_setup(drm *d)
{
    if(!d->direct_tried && direct_requested()) {
        d->direct_tried=1;
        d->direct=nv12_scanout_new(d->fd,d->crtc,d->mode.hdisplay,d->mode.vdisplay);
    }
}

static void warmup(sink *s)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    direct_setup(d);
    if(!d->direct || !direct_requested())gl_setup(d);
    else fprintf(stderr,"drm: deferring GPU initialization until fallback is needed\n");
    pthread_mutex_unlock(&d->lock);
}

/* 0=unknown, 1=GPU, 2=successful NV12 commit. Requested mode is not proof. */
static void diagnostic_video_mode(drm *d,int mode)
{
    if(d->diagnostic_mode==mode)return;
    d->diagnostic_mode=mode;d->stage_n=0;
    fprintf(stderr,"diagnostic video mode: %s\n",mode==2?"NV12":"GPU");
    d->lat_n=0;d->work_sum=d->lat_sum=d->lat_max=0;
    d->cadence_prev=0;d->cadence_sum=d->cadence_max=0;
    d->cadence_n=d->cadence_long=0;
}

static int gpu_present(drm *d,dbuf *b,const frame *f)
{
    if (d->first) {
        if (set_mode(d, b)) { perror("drm: modeset"); d->video_error=1; return -1; }
        status_led_frame();
        d->first = 0;
    } else {
        wait_flip(d);
        d->inflight_timing=f->timing;
        d->inflight_recv = f->recv_ns;
        d->inflight_ready=now_ns();
        if (!drmModePageFlip(d->fd, d->crtc, b->fb, DRM_MODE_PAGE_FLIP_EVENT, d)) {
            d->flip_pending = 1;
            status_led_frame();
        } else { perror("drm: page flip"); d->video_error=1; return -1; }
    }
    diagnostic_video_mode(d,1);
    d->back ^= 1;
    return 0;
}

static void show_locked(sink *s, const frame *f)
{
    drm *d = s->priv;
    uint64_t show_ns=now_ns();
    frame timed=*f;timed.timing.show_ns=show_ns;f=&timed;
    /* Retire the last flip before writing the buffer that may still be front. */
    wait_flip(d);
    int direct_enabled=direct_requested();
    direct_setup(d);
    hdmi_warning direct_warning=hdmi_audio_warning();
    if(d->direct && direct_enabled && !hdmi_audio_overlay_visible(&d->audio_warning,direct_warning,now_ns())) {
        if(d->first){
            if(set_mode(d,&d->buf[d->back])){d->video_error=1;return;}
            d->first=0;wait_flip(d);
            d->back^=1; /* Primary background is still scanned below the overlay. */
        }
        uint64_t tick=0;
        d->inflight_ready=now_ns();
        if(!nv12_scanout_show(d->direct,f,&tick)) {
            diagnostic_video_mode(d,2);
            d->inflight_ready=nv12_scanout_submit_ns(d->direct);
            d->inflight_timing=f->timing;
            d->inflight_recv=f->recv_ns;
            if(tick)on_flip(d->fd,0,(unsigned)(tick/1000000000ull),(unsigned)(tick%1000000000ull/1000),d);
            status_led_frame();return;
        }
        fprintf(stderr,"drm: NV12 commit rejected; returning to GPU\n");
        nv12_scanout_free(d->direct);d->direct=NULL;
    }
    if(nv12_scanout_clear(d->direct)){d->video_error=1;return;}
    gl_setup(d); /* Draw-thread EGL context, only for an actual GPU frame. */
    static double t_cp, t_cv, t_fl; static int n; static uint8_t *tmp;
    double a = now_ms();
    frame g;
    if (f->uncached && !(d->gl_ok && f->dmabuf_fd >= 0)) {            /* reading dma memory directly is ~3x slower than one linear copy */
        if (!tmp) tmp = malloc((size_t)f->stride[0] * f->height * 3 / 2);
        if (tmp) {                                                  /* without the copy the frame is read from dma memory, slower but fine */
            memcpy(tmp, f->data[0], (size_t)f->stride[0] * f->height * 3 / 2);
            g = *f; g.data[0] = tmp; g.data[1] = tmp + (size_t)f->stride[0] * f->height;
            f = &g;
        }
    }
    double tb = now_ms();
    dbuf *b = &d->buf[d->back];
#ifdef HAVE_GL
    if (d->gl_ok && f->dmabuf_fd >= 0 && f->fmt == PIX_NV12 && !gl_draw(d, f, b)) goto drawn;
#endif
    fprintf(stderr,"frame-tap: GPU frame import/render failed; refusing CPU fallback\n");
    d->video_error = 1;
    return;
drawn:;
    hdmi_warning warning = hdmi_audio_warning();
    if (hdmi_audio_overlay_visible(&d->audio_warning, warning, now_ns()))
        hdmi_warning_draw(b->map, d->mode.hdisplay, d->mode.vdisplay, b->pitch, warning);
    double c = now_ms();
    { static int cnt; const char *dump = getenv("SYSDVR_DUMP");
      if (dump && ++cnt == 60) {                  /* debugging aid: save what is being scanned out as raw XRGB */
          FILE *fp = fopen(dump, "wb");
          if (fp) { for (int y = 0; y < d->mode.vdisplay; y++) fwrite(b->map + (size_t)y * b->pitch, 4, d->mode.hdisplay, fp); fclose(fp); }
      } }
    if(gpu_present(d,b,f))return;
    double e = now_ms();
    t_cp += tb - a; t_cv += c - tb; t_fl += e - c;
    if (getenv("SYSDVR_PROF") && ++n == 60) { fprintf(stderr, "drm avg ms: copy %.2f convert %.2f flip %.2f\n", t_cp / 60, t_cv / 60, t_fl / 60); n = 0; t_cp = t_cv = t_fl = 0; }
}

static void show(sink *s, const frame *f)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    if (!d->idle && !d->waiting && display_ok(d, d->vw, d->vh)) {
        d->waiting_valid = 0;
        show_locked(s, f);
    }    /* frames in flight after the stream ended are dropped */
    pthread_mutex_unlock(&d->lock);
}

/* Stream ended: put the console framebuffer back and let go of the display */
static void idle(sink *s)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    if (!d->idle) {
        if(nv12_scanout_clear(d->direct))_Exit(1);
        if (!d->first) {                      /* something was shown, so the mode was changed */
            wait_flip(d);
            if (d->saved && d->saved->buffer_id && !getenv("SYSDVR_DOCK_HANDOFF"))
                drmModeSetCrtc(d->fd, d->saved->crtc_id, d->saved->buffer_id, d->saved->x, d->saved->y, &d->conn, 1, &d->saved->mode);
        }
        drmDropMaster(d->fd);                 /* otherwise the kernel console cannot draw */
        d->idle = 1;
        d->first = 1;
    }
    pthread_mutex_unlock(&d->lock);
}

static void resume(sink *s)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    d->waiting = 0;
    d->waiting_valid = 0;
    if (d->idle) {
        drmSetMaster(d->fd);
        d->idle = 0;
        d->audio_warning.previous = -1;
        d->first = 1;                         /* next frame sets the video mode again */
        int ow = d->mode.hdisplay, oh = d->mode.vdisplay;
        if (pick_display(d, d->vw, d->vh, 1)) d->gone = 1;               /* switched off meanwhile: display_ok() waits for it */
        else {
            d->gone = 0;
            if (d->mode.hdisplay != ow || d->mode.vdisplay != oh) {      /* a different display was plugged in */
                fprintf(stderr, "drm: a different display (%dx%d -> %dx%d), restarting\n", ow, oh, d->mode.hdisplay, d->mode.vdisplay);
                raise(SIGTERM);
            }
        }
    }
    pthread_mutex_unlock(&d->lock);
}

/* ---- messages: CPU drawn into the scanout buffer with the bitmap font ---- */

static uint32_t next_codepoint(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = *s++;
    if (c >= 0xF0)      { c = (c & 7) << 18 | (s[0] & 63) << 12 | (s[1] & 63) << 6 | (s[2] & 63); s += 3; }
    else if (c >= 0xE0) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; }
    else if (c >= 0xC0) { c = (c & 31) << 6 | (s[0] & 63); s += 1; }
    *p = (const char *)s;
    return c;
}

static int text_width(const char *s, int scale)
{
    int n = 0;
    while (*s) { next_codepoint(&s); n++; }
    return n * FONT_CELL_W * scale;
}

static void draw_text(dbuf *b, int bw, int bh, int x, int y, const char *s, uint32_t color, int scale)
{
    while (*s) {
        const uint16_t *g = font_glyph(next_codepoint(&s));
        for (int row = 0; row < FONT_CELL_H; row++)
            for (int col = 0; col < FONT_CELL_W; col++) {
                if (!(g[row] >> (15 - col) & 1)) continue;
                for (int dy = 0; dy < scale; dy++) {
                    int py = y + row * scale + dy;
                    if (py < 0 || py >= bh) continue;
                    uint32_t *line = (uint32_t *)(b->map + (size_t)py * b->pitch);
                    for (int dx = 0; dx < scale; dx++) {
                        int px = x + col * scale + dx;
                        if (px >= 0 && px < bw) line[px] = color;
                    }
                }
            }
        x += FONT_CELL_W * scale;
    }
}

static void notice(sink *s, const notice_text *t, int count)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    if (!d->idle && !d->gone) {
        dbuf *b = &d->buf[d->back];
        int W = d->mode.hdisplay, H = d->mode.vdisplay;
        for (int y = 0; y < H; y++) {
            uint32_t *line = (uint32_t *)(b->map + (size_t)y * b->pitch);
            for (int x = 0; x < W; x++) line[x] = 0x001C1C1C;
        }
        d->audio_warning.previous = -1; /* The next game frame starts a fresh eight-second card. */
        hdmi_warning warning = hdmi_audio_warning();
        int reserved = warning == HDMI_WARNING_NONE ? 0 : (W >= 1920 && H >= 1000 ? 360 : 180);
        int sc = H >= (warning == HDMI_WARNING_NONE ? 1000 : 1600) ? 2 : 1;                                  /* body scale; the first block has a bigger title */
        int lh = (FONT_CELL_H + 6) * sc;
        int total = 0;
        for (int k = 0; k < count; k++) {
            int n = 0; while (n < 6 && t[k].lines[n]) n++;
            total += FONT_CELL_H * (k ? sc : 2 * sc) + 16 * sc + n * lh + (t[k].footer ? 12 * sc + FONT_CELL_H * sc : 0);
            if (k + 1 < count) total += 34 * sc;
        }
        int y = reserved + (H - reserved - total) / 2;
        if (y < reserved) y = reserved;
        for (int k = 0; k < count; k++) {
            int tsc = k ? sc : 2 * sc;
            uint32_t ct = k ? 0x00B4B4B4 : 0x00FFFFFF, cb = k ? 0x00909090 : 0x00D0D0D0, cf = k ? 0x002A9AB8 : 0x0032C8FF;
            draw_text(b, W, H, (W - text_width(t[k].title, tsc)) / 2, y, t[k].title, ct, tsc);
            y += FONT_CELL_H * tsc + 16 * sc;
            for (int i = 0; i < 6 && t[k].lines[i]; i++, y += lh)
                draw_text(b, W, H, (W - text_width(t[k].lines[i], sc)) / 2, y, t[k].lines[i], cb, sc);
            if (t[k].footer) {
                y += 12 * sc;
                draw_text(b, W, H, (W - text_width(t[k].footer, sc)) / 2, y, t[k].footer, cf, sc);
                y += FONT_CELL_H * sc;
            }
            y += 34 * sc;
        }
        hdmi_warning_draw(b->map, W, H, b->pitch, hdmi_audio_warning());
        const char *dump = getenv("SYSDVR_DUMP");
        if (dump) {                                                  /* debugging aid, like the dump of the 60th frame */
            char path[512]; snprintf(path, sizeof path, "%s.notice", dump);
            FILE *fp = fopen(path, "wb");
            if (fp) { for (int yy = 0; yy < H; yy++) fwrite(b->map + (size_t)yy * b->pitch, 4, W, fp); fclose(fp); }
        }
        if (d->first) { if(set_mode(d,b)){d->video_error=1;goto notice_out;} d->first = 0; }
        else {
            wait_flip(d);
            d->inflight_recv = 0;
            if (drmModePageFlip(d->fd,d->crtc,b->fb,DRM_MODE_PAGE_FLIP_EVENT,d)){d->video_error=1;goto notice_out;}
            d->flip_pending=1;
        }
        d->back ^= 1;
    }
notice_out:
    pthread_mutex_unlock(&d->lock);
}

/* No render loop: a static framebuffer is scanned out by the display controller. */
static double refresh_hz(const drmModeModeInfo *mode)
{
    double hz=mode->vrefresh;
    if(mode->clock && mode->htotal && mode->vtotal) {
        hz=(double)mode->clock*1000.0/((double)mode->htotal*mode->vtotal);
        if(mode->flags&DRM_MODE_FLAG_INTERLACE)hz*=2;
        if(mode->flags&DRM_MODE_FLAG_DBLSCAN)hz/=2;
        if(mode->vscan>1)hz/=mode->vscan;
    }
    return hz;
}

static void waiting_screen(sink *s, const char *decoder, const char *audio, int game_missing)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    if(nv12_scanout_clear(d->direct))_Exit(1);
    d->waiting = 1; /* Drop already queued game frames until resume(). */
    if (!display_ok(d, d->vw, d->vh)) { d->waiting_valid = 0; goto out; }
    hdmi_warning warning = hdmi_audio_warning();
    if (d->waiting_valid && d->waiting_game == game_missing && d->waiting_warning == (int)warning &&
        !strcmp(d->waiting_decoder, decoder) && !strcmp(d->waiting_audio, audio)) goto out;
    if (d->idle) { drmSetMaster(d->fd); d->idle = 0; d->first = 1; }
    wait_flip(d);
    dbuf *b = &d->buf[d->back];
    int gpu = 0;
#ifdef HAVE_GL
    gpu = d->gl_ok;
#endif
    const char *direct_mode=getenv("SFT_DIRECT_NV12");
    int nv12=((direct_mode && !strcmp(direct_mode,"1")) ^
              atomic_load_explicit(&direct_test_xor,memory_order_relaxed)) &&
             (!d->direct_tried || d->direct != NULL);
    waiting_screen_draw(b->map, d->mode.hdisplay, d->mode.vdisplay, b->pitch,
                        decoder, audio, gpu, nv12, game_missing, refresh_hz(&d->mode),d->edid_available,
                        warning, SYSDVR_VERSION);
    if (d->first) { if (set_mode(d, b)) {d->video_error=1;goto out;} d->first = 0; }
    else {
        d->inflight_recv = 0;
        if (drmModePageFlip(d->fd, d->crtc, b->fb, DRM_MODE_PAGE_FLIP_EVENT, d)) {d->video_error=1;goto out;}
        d->flip_pending = 1;
    }
    d->back ^= 1;
    wait_flip(d);
    if(d->video_error)goto out;
    dock_notify_ready();
    d->waiting_valid = 1;
    d->waiting_game = game_missing; d->waiting_warning = warning;
    snprintf(d->waiting_decoder, sizeof d->waiting_decoder, "%s", decoder);
    snprintf(d->waiting_audio, sizeof d->waiting_audio, "%s", audio);
    d->audio_warning.previous = -1;
out:
    pthread_mutex_unlock(&d->lock);
}

/* Reader thread: is a display connected right now? */
static int present(sink *s)
{
    drm *d = s->priv;
    pthread_mutex_lock(&d->lock);
    drmModeConnector *c = drmModeGetConnectorCurrent(d->fd, d->conn);
    int ok = c && c->connection == DRM_MODE_CONNECTED;
    check_hdmi_audio(d, c, 0);
    drmModeFreeConnector(c);
    if (!ok) {
        d->gone = 1;
        d->waiting_valid = 0;
    } else if (d->gone) {
        /* Hotplug while idle also needs a fresh EDID read. GetConnectorCurrent only
         * returns cached modes/properties; display_ok -> pick_display probes once. */
        d->check_ns = 0;
        ok = display_ok(d, d->vw, d->vh);
    }
    pthread_mutex_unlock(&d->lock);
    return ok;
}

static int video_ready(sink *s)
{
    drm *d=s->priv;
    /* Startup capability; actual renderer is reported only after submission. */
    return (d->gl_ok || d->direct) && !d->video_error;
}
static void reset_video(sink *s)
{
    drm *d=s->priv;
    if(nv12_scanout_clear(d->direct))_Exit(1);
#ifdef HAVE_GL
    if(d->gl_ok) {
        glFinish();
        for(int i=0;i<16;i++) {
            if(d->src_img[i])d->destroy_image(d->dpy,d->src_img[i]);
            d->src_img[i]=NULL;d->src_fd[i]=-1;
        }
    }
#endif
}

/* CLOSEFB is available in Linux >=6.8. Use the UAPI directly so older
 * libdrm headers/libraries can still build the client. */
static int close_framebuffer(int fd,uint32_t fb)
{
    struct { uint32_t fb_id,pad; } request={fb,0};
    return drmIoctl(fd,_IOC(_IOC_READ|_IOC_WRITE, DRM_IOCTL_BASE, 0xD0, sizeof(request)),&request);
}

static void cls(sink *s)
{
    drm *d = s->priv;
    nv12_scanout_free(d->direct);d->direct=NULL;
    if (!d->idle) wait_flip(d);
    if (d->saved && !d->idle && !d->first && !getenv("SYSDVR_DOCK_HANDOFF")) {
        drmModeSetCrtc(d->fd, d->saved->crtc_id, d->saved->buffer_id, d->saved->x, d->saved->y, &d->conn, 1, &d->saved->mode);
    }
    if (d->saved) drmModeFreeCrtc(d->saved);
    for (int i = 0; i < 2; i++) {
        if (d->buf[i].map) munmap(d->buf[i].map, d->buf[i].size);
        if (d->buf[i].fb) {
            /* RMFB disables a plane that is still scanning this framebuffer.
             * CLOSEFB retains it until the next client replaces it at vblank. */
            if(getenv("SYSDVR_DOCK_HANDOFF") && !close_framebuffer(d->fd,d->buf[i].fb)) {
                fprintf(stderr,"drm: released framebuffer %u without disabling scanout\n",d->buf[i].fb);
            } else {
                drmModeRmFB(d->fd,d->buf[i].fb);
            }
        }
    }
    close(d->fd);
    free(d);
}

sink *sink_drm_new(const char *dev, int vw, int vh, int scale)
{
    static int tries;                                   /* called again until a display shows up: complain only once */
    int quiet = tries++ > 0;
    drm *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->fd = open(dev ? dev : "/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (d->fd < 0) { if (!quiet) perror("drm open"); free(d); return NULL; }
    drmSetMaster(d->fd);
    if (!quiet && !drmIsMaster(d->fd)) fprintf(stderr, "drm: this client is not the DRM master (another program has the display)\n");
    d->vw = vw; d->vh = vh; d->scale = scale;
    d->audio_support = -1; d->audio_warning.previous = -1;
    if (pick_display(d, vw, vh, quiet)) { close(d->fd); free(d); return NULL; }
    fprintf(stderr, "drm: %s %dx%d@%d%s\n", dev ? dev : "/dev/dri/card0", d->mode.hdisplay, d->mode.vdisplay,
            d->mode.vrefresh, d->exact ? "" : scale ? " (no mode of the video's size, the picture is scaled to fit)"
                                                    : " (no mode of the video's size, the picture is centered)");
    if (make_buf(d, &d->buf[0]) || make_buf(d, &d->buf[1])) { fprintf(stderr, "drm: cannot create buffers\n"); close(d->fd); free(d); return NULL; }
    d->first = 1;
    pthread_mutex_init(&d->lock, NULL);
    sink *s = calloc(1, sizeof *s);
    if (!s) { close(d->fd); free(d); return NULL; }
    s->priv = d; s->show = show; s->idle = idle; s->resume = resume; s->present = present; s->notice = notice; s->warmup = warmup; s->waiting = waiting_screen; s->close = cls; s->video_ready = video_ready; s->reset_video = reset_video;
    return s;
}
