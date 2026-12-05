#ifndef CDROID_TEXT_CHAR16SCRATCH_H
#define CDROID_TEXT_CHAR16SCRATCH_H
#include <core/cdroidefs.h>

#include <cassert>
#include <cstddef>
#include <vector>

namespace cdroid {

// Depth-keyed per-thread scratch for the char16_t adapter copies in the
// text measure/draw paths (Paint's CharSequence* overloads, Layout's
// single-run fast path, TextLine's non-cached draw path). Today's in-tree
// call sites are all leaf scopes, but the CharSequence* adapters accept
// arbitrary user sequences — getChars() is user code and may re-enter the
// adapter layer (a custom span or sequence measuring text from inside its
// own getChars) — so a single shared buffer could be silently corrupted by
// nesting: each nesting level takes its own buffer instead. Buffers keep
// their capacity across calls (steady state: zero allocation).
//
// The storage belongs to the pool: a ScopedChar16Buffer must not outlive
// the expressions that consume its data() (every underlying call copies
// synchronously — minikin shape/Layout measure — same contract the by-value
// vectors had).
class CDROID_PUBLIC_API ScopedChar16Buffer {
public:
    explicit ScopedChar16Buffer(size_t count) {
        take(count);
    }
    ~ScopedChar16Buffer() {
        --inUse();
    }
    ScopedChar16Buffer(const ScopedChar16Buffer&) = delete;
    ScopedChar16Buffer& operator=(const ScopedChar16Buffer&) = delete;

    char16_t* data() { return pool()[mDepth].data(); }
    const char16_t* data() const { return pool()[mDepth].data(); }
    size_t size() const { return pool()[mDepth].size(); }

private:
    // One buffer per nesting level; entries persist so their capacity is
    // reused once a level goes quiet again.
    static std::vector<std::vector<char16_t>>& pool() {
        static thread_local std::vector<std::vector<char16_t>> p;
        return p;
    }
    static size_t& inUse() {
        static thread_local size_t n = 0;
        return n;
    }
    void take(size_t count) {
        mDepth = inUse();
        // Grow/resize BEFORE claiming the level so a throwing resize (huge
        // count from a wrapped negative length — vector's ctor threw on the
        // same input before) leaves the depth counter untouched.
        if (mDepth == pool().size()) pool().emplace_back();
        pool()[mDepth].resize(count);
        inUse() = mDepth + 1;
        // Tripwire for runaway recursion, not a real bound.
        assert(mDepth < 16 && "char16 scratch nesting deeper than any text pass should be");
    }

    size_t mDepth = 0;
};

} // namespace cdroid
#endif // CDROID_TEXT_CHAR16SCRATCH_H
