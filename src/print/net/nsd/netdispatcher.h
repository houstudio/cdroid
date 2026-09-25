/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * EventDispatcher seam for lib cdprintnet (the android.net.nsd port).
 *
 * Same shape as src/net/wifi/wifimanager.h: when installed, every listener
 * notification coming off the engine's background threads is dispatched
 * through it -- the Executor analog of AOSP NsdManager's executor-taking
 * callbacks. The cdroid integration installs a main-looper dispatcher
 * before any listener is registered; without one, notifications run inline
 * on the calling thread (headless module tests).
 *
 * lib cdprintnet is headless by design: no cdroid headers, no Handler, no
 * Bundle -- plain C++14 + POSIX -- so the seam lives here instead of
 * reaching for a core dispatch utility.
 *********************************************************************************/
#ifndef __CDPRINT_NET_NETDISPATCHER_H__
#define __CDPRINT_NET_NETDISPATCHER_H__

#include <functional>

namespace cdroid {
namespace net {

using EventDispatcher = std::function<void(std::function<void()>)>;

} // namespace net
} // namespace cdroid

#endif /* __CDPRINT_NET_NETDISPATCHER_H__ */
