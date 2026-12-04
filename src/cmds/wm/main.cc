/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// wm — the AOSP /system/bin/wm role for CDROID. ARTEMIS calls
// `wm dismiss-keyguard` in its awake sequence (CDROID has no keyguard:
// instant success) and `wm size` when enriching device facts. The physical
// size comes from the live framebuffer when one exists, else the
// SCREEN_SIZE=WxH build/runtime override (the xcb/rfb backends' own knob),
// so reported coordinates match what screencap will capture.
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/fb.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

static void usage() {
    fprintf(stderr,
        "usage: wm <subcommand>\n"
        "  wm size [WxH|reset]        print (or tolerate setting) screen size\n"
        "  wm density [D]             print (or tolerate setting) density dpi\n"
        "  wm dismiss-keyguard        no keyguard on CDROID: instant success\n");
}

// The one true size: what the active graphics backend scans out. /dev/fb0
// first (fb backend + fbdev-compatible DRM), SCREEN_SIZE second (headless
// xcb/rfb builds), else unknown.
static bool screenSize(int& w, int& h) {
    const int fd = open("/dev/fb0", O_RDONLY);
    if (fd >= 0) {
        fb_var_screeninfo vinfo;
        const bool ok = ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) == 0;
        close(fd);
        if (ok && vinfo.xres && vinfo.yres) {
            w = (int)vinfo.xres;
            h = (int)vinfo.yres;
            return true;
        }
    }
    const char* env = getenv("SCREEN_SIZE");
    if (env && *env) {
        int ew = 0, eh = 0;
        if (sscanf(env, "%dx%d", &ew, &eh) == 2 && ew > 0 && eh > 0) {
            w = ew;
            h = eh;
            return true;
        }
    }
    return false;
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }
    const std::string cmd = argv[1];
    if (cmd == "dismiss-keyguard" || cmd == "dismiss_keyguard") return 0;
    if (cmd == "size") {
        // The panel is fixed; a set/reset is accepted and ignored.
        int w = 0, h = 0;
        if (screenSize(w, h)) {
            printf("Physical size: %dx%d\n", w, h);
            return 0;
        }
        fprintf(stderr, "Error: cannot determine screen size "
                "(no /dev/fb0, no SCREEN_SIZE)\n");
        return 1;
    }
    if (cmd == "density") {
        // CDROID's default density bucket is mdpi (160) unless the backend
        // overrides it; good enough for the fact collectors that call this.
        printf("Physical density: 160\n");
        return 0;
    }
    usage();
    return 1;
}
