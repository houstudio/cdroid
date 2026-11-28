/*********************************************************************************
 * MemoryTag implementation (header: memorytag.h). Unwired per user directive.
 *********************************************************************************/
#include <core/memorytag.h>
#include <utility>

namespace cdroid {

void MemoryTag::add(uint64_t b) {
    const uint64_t v = bytes.fetch_add(b) + b;
    objects.fetch_add(1);
    // High-water: monotone ratchet; races may miss a transient peak — the
    // accounting is for attribution, not a lockstep meter.
    uint64_t prev = highWaterBytes.load(std::memory_order_relaxed);
    while (v > prev && !highWaterBytes.compare_exchange_weak(prev, v)) {}
    uint64_t prevO = highWaterObjects.load(std::memory_order_relaxed);
    const uint64_t nowO = objects.load(std::memory_order_relaxed);
    while (nowO > prevO && !highWaterObjects.compare_exchange_weak(prevO, nowO)) {}
}

void MemoryTag::sub(uint64_t b) {
    bytes.fetch_sub(b);
    objects.fetch_sub(1);
}

void MemoryTag::addBulk(uint64_t b, uint64_t n) {
    const uint64_t v = bytes.fetch_add(b) + b;
    objects.fetch_add(n);
    uint64_t prev = highWaterBytes.load(std::memory_order_relaxed);
    while (v > prev && !highWaterBytes.compare_exchange_weak(prev, v)) {}
    uint64_t prevO = highWaterObjects.load(std::memory_order_relaxed);
    const uint64_t nowO = objects.load(std::memory_order_relaxed);
    while (nowO > prevO && !highWaterObjects.compare_exchange_weak(prevO, nowO)) {}
}

void MemoryTag::subBulk(uint64_t b, uint64_t n) {
    bytes.fetch_sub(b);
    objects.fetch_sub(n);
}

std::mutex MemoryTagRegistry::sMutex;
std::vector<std::unique_ptr<MemoryTagRegistry::Node>> MemoryTagRegistry::sTags;

MemoryTag* MemoryTagRegistry::findOrCreate(const std::string& name) {
    std::lock_guard<std::mutex> lock(sMutex);
    for (const auto& n : sTags) {
        if (n->tag->name == name) return n->tag.get();
    }
    Node* n = new Node;
    n->tag.reset(new MemoryTag());
    n->tag->name = name;
    sTags.emplace_back(n);
    return n->tag.get();
}

std::vector<MemoryTagRegistry::Entry> MemoryTagRegistry::report() {
    std::lock_guard<std::mutex> lock(sMutex);
    std::vector<Entry> out;
    out.reserve(sTags.size());
    for (const auto& n : sTags) {
        out.push_back(Entry{
            n->tag->name,
            n->tag->bytes.load(),
            n->tag->objects.load(),
            n->tag->highWaterBytes.load(),
        });
    }
    return out;
}

size_t MemoryTagRegistry::tagCount() {
    std::lock_guard<std::mutex> lock(sMutex);
    return sTags.size();
}

void MemoryTagRegistry::resetCountersForTest() {
    std::lock_guard<std::mutex> lock(sMutex);
    for (const auto& n : sTags) {
        n->tag->bytes.store(0);
        n->tag->objects.store(0);
        n->tag->highWaterBytes.store(0);
        n->tag->highWaterObjects.store(0);
    }
}

} // namespace cdroid
