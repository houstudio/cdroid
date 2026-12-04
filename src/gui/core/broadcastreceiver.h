#ifndef __CDROID_BROADCAST_RECEIVER_H__
#define __CDROID_BROADCAST_RECEIVER_H__
#include <core/cdroidefs.h>
/*
 * Port of android.content.BroadcastReceiver — the onReceive half. The
 * goAsync()/PendingResult ordered-broadcast machinery is not carried:
 * CDROID broadcasts are unordered, delivered synchronously or posted to the
 * receiver's scheduler Handler (Context.registerReceiver).
 */
namespace cdroid {

class Context;
class Intent;

class CDROID_PUBLIC_API BroadcastReceiver {
public:
    virtual ~BroadcastReceiver() = default;

    /** BroadcastReceiver.java:405 — called on the registration's scheduler
     *  Handler thread (the registering view's handler), or the
     *  broadcaster's thread when no scheduler was given. */
    virtual void onReceive(Context* context, Intent& intent) = 0;
};

} // namespace cdroid

#endif /* __CDROID_BROADCAST_RECEIVER_H__ */
