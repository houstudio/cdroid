/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// screencap — the AOSP /system/bin/screencap role for CDROID. ARTEMIS's
// degraded (helper-less) path runs `adb exec-out screencap -p` and reads
// the PNG straight off stdout.
//
// Capture is layered on the cdgraph platform API, not on raw fb/DRM ioctls:
// GFXInit + GFXCreateSurface(dispid 0, hw) + GFXLockSurface reads the very
// memory the backend scans out, linked against the same tvhal the app
// builds with — that is the production path on every backend whose display
// memory is a shared system resource (the fb family, ad102 included).
//
// The fallbacks exist only for backends where a second process CANNOT see
// the app's memory through cdgraph: a fresh cdgraph init would create its
// OWN surfaces (xlib window, DRM dumb buffer), not the app's. There the
// platform-native route is the only honest one:
//   DRM   — KMS plane walk + dumb-buffer mmap of the SCANOUT buffer
//   $DISPLAY — root-window XGetImage (desktop/dev hosts)
// Order: /dev/fb0 present -> cdgraph; else DRM planes; else X11; else a
// best-effort cdgraph attempt (directfb/sdl and friends).
//
// PNG encoding goes through cairo's C API directly (ImageSurface over the
// converted ARGB32 rows) — vendored cairomm's write_to_png_stream slot
// machinery passes a dangling closure and crashes, so it is not used.
#include <cdgraph.h>
#include <cairo.h>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef HAVE_DRM
#include <xf86drm.h>
#include <xf86drmMode.h>
#endif

#ifdef HAVE_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

static void usage() {
    fprintf(stderr,
        "usage: screencap [-p] [file.png]\n"
        "  screencap -p                 PNG to stdout (adb exec-out form)\n"
        "  screencap file.png           PNG to file\n"
        "capture: cdgraph (fb backends) / DRM scanout / $DISPLAY root\n");
}

// PNG sink — cairo C API, closure carries the FILE*. Only compiled when the
// deployed cairo actually exports the PNG functions (CAIRO_HAS_PNG_FUNCTIONS,
// cairo-features.h): PNG-less cairo builds would fail at link time on the
// write_to_png_stream reference.
#if CAIRO_HAS_PNG_FUNCTIONS
static cairo_status_t pngToFile(void* closure, const unsigned char* data, unsigned int length) {
    return fwrite(data, 1, length, (FILE*)closure) == length
        ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
}
#endif  // CAIRO_HAS_PNG_FUNCTIONS

// ------------------------------------------------------------ cdgraph path

// The platform API readout. GPF_* map to native-endian 32-bit words
// (graph_fb's var offsets: ARGB = 0xAARRGGBB, ABGR = 0xAABBGGRR).
static bool captureCdgraph(std::vector<uint32_t>& pixels, int& w, int& h) {
    if (GFXInit() != 0) return false;
    uint32_t dw = 0, dh = 0;
    if (GFXGetDisplaySize(0, &dw, &dh) != 0 || dw == 0 || dh == 0) return false;
    GFXHANDLE surface = nullptr;
    if (GFXCreateSurface(0, &surface, dw, dh, GPF_ARGB, true) != 0 || surface == nullptr)
        return false;
    uint32_t sw = 0, sh = 0;
    int32_t format = GPF_UNKNOWN;
    if (GFXGetSurfaceInfo(surface, &sw, &sh, &format) != 0) {
        GFXDestroySurface(surface);
        return false;
    }
    void* buffer = nullptr;
    uint32_t pitch = 0;
    if (GFXLockSurface(surface, &buffer, &pitch) != 0 || buffer == nullptr) {
        GFXDestroySurface(surface);
        return false;
    }
    w = (int)sw;
    h = (int)sh;
    pixels.resize((size_t)w * h);
    for (int y = 0; y < h; y++) {
        const uint32_t* row = (const uint32_t*)((uint8_t*)buffer + (size_t)y * pitch);
        for (int x = 0; x < w; x++) {
            uint32_t px = row[x];
            if (format == GPF_ABGR) {   // 0xAABBGGRR -> 0xAARRGGBB
                const uint32_t b = (px >> 16) & 0xff, r = px & 0xff;
                px = (px & 0xff00ff00u) | (r << 16) | b;
            }
            if (format == GPF_RGB32) px |= 0xff000000u;   // X -> opaque
            pixels[(size_t)y * w + x] = px;
        }
    }
    GFXUnlockSurface(surface);
    GFXDestroySurface(surface);
    return true;
}

#ifdef HAVE_DRM
// KMS readout of the scanout buffer: an enabled plane's front buffer,
// mapped. drmModeGetFB's handle is created against the CALLER's fd (kernel
// drm_mode_getfb does the GEM handle transfer), and CDROID's DRM backend
// scans out dumb buffers, so DRM_IOCTL_MODE_MAP_DUMB yields the mmap
// offset. Scanout format is XRGB8888 (32bpp) on these boards.
static bool captureDrm(std::vector<uint32_t>& pixels, int& w, int& h) {
    const char* cards[] = {"/dev/dri/card0", "/dev/dri/card1"};
    for (const char* card : cards) {
        const int fd = open(card, O_RDWR);
        if (fd < 0) continue;
        drmModePlaneRes* planes = drmModeGetPlaneResources(fd);
        if (planes == nullptr) { close(fd); continue; }
        bool got = false;
        for (uint32_t i = 0; i < planes->count_planes && !got; i++) {
            drmModePlane* plane = drmModeGetPlane(fd, planes->planes[i]);
            if (plane == nullptr) continue;
            if (plane->fb_id == 0 || plane->crtc_id == 0) {
                drmModeFreePlane(plane);
                continue;
            }
            drmModeFB* fb = drmModeGetFB(fd, plane->fb_id);
            if (fb != nullptr && fb->handle != 0 && fb->bpp == 32
                    && fb->width > 0 && fb->height > 0) {
                drm_mode_map_dumb map{};
                map.handle = fb->handle;
                if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) == 0) {
                    const size_t size = (size_t)fb->pitch * fb->height;
                    void* data = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, map.offset);
                    if (data != MAP_FAILED) {
                        w = fb->width;
                        h = fb->height;
                        pixels.resize((size_t)w * h);
                        for (int y = 0; y < h; y++) {
                            const uint8_t* row = (const uint8_t*)data + (size_t)y * fb->pitch;
                            for (int x = 0; x < w; x++) {
                                const uint8_t b = row[x * 4 + 0];
                                const uint8_t g = row[x * 4 + 1];
                                const uint8_t r = row[x * 4 + 2];
                                pixels[(size_t)y * w + x] =
                                    0xff000000u | (r << 16) | (g << 8) | b;
                            }
                        }
                        munmap(data, size);
                        got = true;
                    }
                }
            }
            if (fb != nullptr) drmModeFreeFB(fb);
            drmModeFreePlane(plane);
        }
        drmModeFreePlaneResources(planes);
        close(fd);
        if (got) return true;
    }
    return false;
}
#endif

#ifdef HAVE_X11
static bool captureX11(std::vector<uint32_t>& pixels, int& w, int& h) {
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) return false;
    Window root = DefaultRootWindow(dpy);
    XWindowAttributes attr;
    if (XGetWindowAttributes(dpy, root, &attr) != 0 && attr.width && attr.height) {
        w = attr.width;
        h = attr.height;
        XImage* img = XGetImage(dpy, root, 0, 0, w, h, AllPlanes, ZPixmap);
        if (img != nullptr) {
            pixels.resize((size_t)w * h);
            for (int y = 0; y < h; y++) {
                const unsigned char* row =
                    (const unsigned char*)img->data + (size_t)y * img->bytes_per_line;
                if (img->depth >= 24 && img->bytes_per_line >= w * 3) {
                    if (img->depth == 32 || img->bytes_per_line >= w * 4) {
                        for (int x = 0; x < w; x++) {
                            // ZPixmap little-endian: B,G,R in the first three bytes
                            pixels[(size_t)y * w + x] = 0xff000000u
                                | (row[x * 4 + 2] << 16) | (row[x * 4 + 1] << 8) | row[x * 4 + 0];
                        }
                    } else {
                        for (int x = 0; x < w; x++) {
                            pixels[(size_t)y * w + x] = 0xff000000u
                                | (row[x * 3 + 2] << 16) | (row[x * 3 + 1] << 8) | row[x * 3 + 0];
                        }
                    }
                }
            }
            XDestroyImage(img);
            XCloseDisplay(dpy);
            return !pixels.empty();
        }
    }
    XCloseDisplay(dpy);
    return false;
}
#endif

static bool fbDevicePresent() {
    const int fd = open("/dev/fb0", O_RDONLY);
    if (fd < 0) return false;
    close(fd);
    return true;
}

int main(int argc, char** argv) {
    bool toStdout = false;
    const char* file = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p")) toStdout = true;
        else if (argv[i][0] != '-') file = argv[i];
    }
    if (!toStdout && file == nullptr) { usage(); return 1; }

    std::vector<uint32_t> pixels;
    int w = 0, h = 0;
    // Order (see the header comment): cdgraph where the display memory is
    // shared (the fb family — /dev/fb0 present); else the platform-native
    // fallbacks; else a best-effort cdgraph attempt.
    bool got = false;
    if (fbDevicePresent()) {
        got = captureCdgraph(pixels, w, h);
    } else {
#ifdef HAVE_DRM
        got = captureDrm(pixels, w, h);
#endif
#ifdef HAVE_X11
        if (!got) got = captureX11(pixels, w, h);
#endif
        if (!got) got = captureCdgraph(pixels, w, h);
    }
    if (!got) {
        fprintf(stderr, "Error: no capturable display (cdgraph/DRM/$DISPLAY all failed)\n");
        return 1;
    }

    FILE* out = stdout;
    if (file != nullptr) {
        out = fopen(file, "wb");
        if (out == nullptr) {
            fprintf(stderr, "Error: cannot open %s\n", file);
            return 1;
        }
    }
#if CAIRO_HAS_PNG_FUNCTIONS
    cairo_surface_t* surface = cairo_image_surface_create_for_data(
            (unsigned char*)pixels.data(), CAIRO_FORMAT_ARGB32, w, h, w * 4);
    const cairo_status_t status = cairo_surface_write_to_png_stream(surface, pngToFile, out);
    cairo_surface_destroy(surface);
    if (file != nullptr) fclose(out);
    if (status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "Error: png encode failed\n");
        return 1;
    }
    return 0;
#else
    // Capture worked but this cairo cannot encode PNG (no libpng backend):
    // keep the tool buildable and say so instead of failing at link time.
    if (file != nullptr) fclose(out);
    fprintf(stderr, "Error: cairo was built without PNG support\n");
    return 1;
#endif
}
