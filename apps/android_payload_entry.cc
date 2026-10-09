/* Payload entry shim for the Android NativeActivity host.
 *
 * Android payload targets (samples, deskclock, ...) compile with
 * -Dmain=cdroid_app_main, which renames main() at preprocess time but leaves
 * a C++-mangled symbol. This shim re-exports it as a stable C symbol the
 * host dlsym()s, so the ABI does not depend on name mangling.
 *
 * The declaration must match the sample spelling `int main(int argc, const
 * char* argv[])`; a different signature fails at link time with an undefined
 * reference instead of crashing at runtime. */
#include <cdroid.h>

extern "C" __attribute__((visibility("default")))
int cdroid_payload_main(int argc, const char** argv);

/* Host-side teardown: App::exit() flips the quit flag so the payload's
 * exec() loop returns and cdroid_payload_main comes back. */
extern "C" __attribute__((visibility("default")))
void cdroid_payload_quit();

int cdroid_app_main(int argc, const char** argv);

extern "C" int cdroid_payload_main(int argc, const char** argv) {
    return cdroid_app_main(argc, argv);
}

extern "C" void cdroid_payload_quit() {
    cdroid::App::getInstance().exit();
}
