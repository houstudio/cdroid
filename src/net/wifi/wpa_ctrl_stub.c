/*
 * wpa_ctrl_stub.c — Android stand-in for the vendored wpa_ctrl sources
 * (wpa_ctrl.c + utils/os_unix.c). Those two pull libcutils
 * (<cutils/sockets.h>) and the AOSP-private android_filesystem_config.h
 * on ANDROID builds — system-only headers an app payload cannot link.
 *
 * On Android there is no wpa_supplicant to talk to anyway: the framework
 * owns the wifi stack and its face is WifiManager. Until the JNI backend
 * (the cdblue/BtBridge pattern) lands, every entry point fails soft, so
 * SupplicantClient/HostapdClient behave exactly like their no-daemon
 * path on Linux: connect fails, isConnected() stays false, the settings
 * screens degrade gracefully. The vendored sources stay untouched
 * (they keep building verbatim on Linux).
 */
#include "wpa_ctrl.h"

struct wpa_ctrl { int unused; };

struct wpa_ctrl *wpa_ctrl_open(const char *ctrl_path) {
    (void)ctrl_path;
    return NULL;
}

struct wpa_ctrl *wpa_ctrl_open2(const char *ctrl_path, const char *cli_path) {
    (void)ctrl_path;
    (void)cli_path;
    return NULL;
}

void wpa_ctrl_close(struct wpa_ctrl *ctrl) {
    (void)ctrl;
}

int wpa_ctrl_request(struct wpa_ctrl *ctrl, const char *cmd, size_t cmd_len,
                     char *reply, size_t *reply_len,
                     void (*msg_cb)(char *msg, size_t len)) {
    (void)ctrl; (void)cmd; (void)cmd_len; (void)reply; (void)reply_len;
    (void)msg_cb;
    return -1;
}

int wpa_ctrl_attach(struct wpa_ctrl *ctrl) {
    (void)ctrl;
    return -1;
}

int wpa_ctrl_detach(struct wpa_ctrl *ctrl) {
    (void)ctrl;
    return -1;
}

int wpa_ctrl_recv(struct wpa_ctrl *ctrl, char *reply, size_t *reply_len) {
    (void)ctrl; (void)reply; (void)reply_len;
    return -1;
}

int wpa_ctrl_get_fd(struct wpa_ctrl *ctrl) {
    (void)ctrl;
    return -1;
}
