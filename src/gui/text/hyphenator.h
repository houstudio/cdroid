#ifndef __CDROID_TEXT_HYPHENATOR_H__
#define __CDROID_TEXT_HYPHENATOR_H__
#include <core/cdroidefs.h>

namespace cdroid {

// Port of android.text.Hyphenator (@hide) and its JNI
// frameworks/base/core/jni/android_text_Hyphenator.cpp: populates minikin's
// HyphenatorMap from the hyphenation pattern binaries shipped as root-level
// pak entries hyph-<locale>.hyb (compiled from AOSP
// external/hyphenation-patterns by frameworks/minikin/tools/mk_hyb_file.py).
// AOSP's Zygote calls this before any layout; CDROID calls it from the App
// constructor once every pak is loaded.
class CDROID_PUBLIC_API Hyphenator {
public:
    static void init();
};

}  // namespace cdroid

#endif  // __CDROID_TEXT_HYPHENATOR_H__
