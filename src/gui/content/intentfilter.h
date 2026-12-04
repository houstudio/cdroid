#ifndef __CDROID_INTENT_FILTER_H__
#define __CDROID_INTENT_FILTER_H__
#include <core/cdroidefs.h>
/*
 * Port of android.content.IntentFilter — the action-matching half. The
 * data (scheme/host/path) and category matching halves are not carried:
 * the in-process broadcast channel matches on actions only (nothing
 * registers data filters today; they follow when a consumer needs them).
 */
#include <string>
#include <vector>

namespace cdroid {

class CDROID_PUBLIC_API IntentFilter {
public:
    IntentFilter() = default;

    /** IntentFilter.java:119 — new IntentFilter(action). */
    explicit IntentFilter(const std::string& action) {
        addAction(action);
    }

    /** IntentFilter.java:263. */
    IntentFilter& addAction(const std::string& action) {
        mActions.push_back(action);
        return *this;
    }

    /** IntentFilter.java:637. */
    bool hasAction(const std::string& action) const {
        for (const std::string& a : mActions) {
            if (a == action) return true;
        }
        return false;
    }

    int countActions() const { return static_cast<int>(mActions.size()); }

    /** IntentFilter.java:matchAction — action-set containment. */
    bool matchAction(const std::string& action) const { return hasAction(action); }

private:
    std::vector<std::string> mActions;
};

} // namespace cdroid

#endif /* __CDROID_INTENT_FILTER_H__ */
