/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * C++ port of android.os.Handler (Java model, cdroid::MessageQueue backend).
 * Reference: /opt/android-sdk/sources/android-36/android/os/Handler.java
 *********************************************************************************/
#include <core/handler.h>
#include <core/messagequeue.h>
#include <core/systemclock.h>
#include <porting/cdlog.h>
namespace cdroid{

Handler::Handler():Handler(Looper::getMainLooper()){
}

Handler::Handler(Callback callback)
    :Handler(Looper::getMainLooper(),callback){
}

Handler::Handler(Looper*looper):Handler(looper,nullptr){
}

Handler::Handler(Looper*looper,Callback callback)
    :mLooper(looper)
    ,mQueue(looper?looper->getQueue():nullptr)
    ,mCallback(callback)
    ,mAsynchronous(false){
    if(mLooper)mLooper->addHandler(this);  // kept: register into mHandlers so handleIdle takes effect
}

Handler::~Handler(){
    // Clear this Handler's pending messages from the Java MessageQueue first (Android relies on GC;
    // C++ must clear explicitly to avoid UAF).
    if(mQueue) mQueue.load()->removeCallbacksAndMessages(this,nullptr);
    if(mLooper){
        mLooper->removeMessages(this);   // libutils mMessageEnvelopes leftovers (posted via looper->sendMessage)
        mLooper->removeHandler(this);
    }
}

void Handler::onLooperDestroyed(){
    // The owning Looper (and its MessageQueue) is gone; ~Handler() above must
    // stay a no-op for the late-destroyed static handlers (App::sLaunchHandler,
    // Choreographer's frame handler, ...).
    mLooper = nullptr;
    mQueue = nullptr;
}

// Handler.java:980-992
Message* Handler::getPostMessage(const Runnable& r){
    Message* m = Message::obtain();
    m->callback = r;
    return m;
}

Message* Handler::getPostMessage(const Runnable& r,void*token){
    Message* m = Message::obtain();
    m->obj = token;
    m->callback = r;
    return m;
}

// Handler.java:994-996
void Handler::handleCallback(Message* message){
    if(message->callback) message->callback();
}

void Handler::handleIdle(){
}

// MessageQueue-path dispatch (Handler.java:101-112): called by Looper::drainMessageQueue; msg is a pooled Message*.
void Handler::dispatchMessage(Message* msg){
    if(msg->callback){
        handleCallback(msg);
    }else{
        if(mCallback){
            if(mCallback(*msg))return;
        }
        handleMessage(*msg);  // the handleMessage(Message&) overridden by apps/consumers
    }
}

// libutils-path dispatch: messages posted by apps via looper->sendMessage(this, structMsg) (mMessageEnvelopes) reach here via pollInner.
void Handler::dispatchMessage(Message& msg){
    if(msg.callback){
        msg.callback();
    }else{
        if(mCallback){
            if(mCallback(msg))return;
        }
        handleMessage(msg);  // the handleMessage(Message&) overridden by apps/consumers
    }
}

Looper* Handler::getLooper()const{
    return mLooper;
}

MessageQueue* Handler::getQueue()const{
    return mQueue;
}

// —— has/remove: delegate to MessageQueue (real impl, replacing the old LOGE("TODO")/hardcoded stubs) ——
bool Handler::hasMessages(int what){
    return mQueue && mQueue.load()->hasMessages(this,what,nullptr);
}

bool Handler::hasMessages(int what,void*object){
    return mQueue && mQueue.load()->hasMessages(this,what,object);
}

bool Handler::hasCallbacks(const Runnable& r){
    return mQueue && mQueue.load()->hasMessages(this,r,nullptr);
}

void Handler::removeMessages(int what){
    if(mQueue) mQueue.load()->removeMessages(this,what,nullptr);
}

void Handler::removeMessages(int what,void*object){
    if(mQueue) mQueue.load()->removeMessages(this,what,object);
}

void Handler::removeCallbacks(const Runnable& r){
    if(mQueue) mQueue.load()->removeMessages(this,r,nullptr);
}

void Handler::removeCallbacksAndMessages(void*token){
    if(mQueue) mQueue.load()->removeCallbacksAndMessages(this,token);
}

// —— send/post (aligning with Handler.java) ——
bool Handler::sendMessage(Message* msg){
    return sendMessageDelayed(msg,0);
}

bool Handler::sendEmptyMessage(int what){
    return sendEmptyMessageDelayed(what,0);
}

bool Handler::sendEmptyMessageDelayed(int what,long delayMillis){
    if (mQueue == nullptr) { LOGW("sendEmptyMessageDelayed: looper gone, dropping what=%d", what); return false; }
    Message* msg = Message::obtain(this,what);
    return sendMessageDelayed(msg,delayMillis);
}

bool Handler::sendEmptyMessageAtTime(int what,int64_t uptimeMillis){
    if (mQueue == nullptr) { LOGW("sendEmptyMessageAtTime: looper gone, dropping what=%d", what); return false; }
    Message* msg = Message::obtain(this,what);
    return sendMessageAtTime(msg,uptimeMillis);
}

bool Handler::sendMessageDelayed(Message* msg,long delayMillis){
    if(delayMillis<0) delayMillis = 0;
    return sendMessageAtTime(msg,SystemClock::uptimeMillis()+delayMillis);
}

bool Handler::sendMessageAtTime(Message* msg,int64_t uptimeMillis){
    MessageQueue* const queue = mQueue;   // snapshot: Handler.java:751
    if(queue==nullptr){
        LOGW("sendMessageAtTime: no mQueue (looper not set)");
        /* The caller already obtained this Message (Handler.java lets GC
         * reclaim the orphan); the port owns it - recycle or it leaks one
         * per teardown-time post (vg soak W5-3: 8 records, all posts made
         * while the looper was already gone). */
        msg->recycleUnchecked();
        return false;
    }
    return enqueueMessage(queue,msg,uptimeMillis);
}

bool Handler::sendMessageAtFrontOfQueue(Message* msg){
    MessageQueue* const queue = mQueue;   // snapshot: Handler.java:751
    if(queue==nullptr){
        LOGW("sendMessageAtFrontOfQueue: no mQueue (looper not set)");
        msg->recycleUnchecked();   // the sendMessageAtTime twin (W5-3)
        return false;
    }
    return enqueueMessage(queue,msg,0);
}

// Handler.java:782-791
bool Handler::enqueueMessage(MessageQueue* queue,Message* msg,int64_t uptimeMillis){
    msg->target = this;
    if(mAsynchronous) msg->setAsynchronous(true);
    return queue->enqueueMessage(msg,uptimeMillis);
}

// —— obtainMessage: take from the pool, target=this ——
Message* Handler::obtainMessage(){
    return Message::obtain(this);
}

Message* Handler::obtainMessage(int what){
    return Message::obtain(this,what);
}

Message* Handler::obtainMessage(int what,void*obj){
    return Message::obtain(this,what,obj);
}

Message* Handler::obtainMessage(int what,int arg1,int arg2){
    return Message::obtain(this,what,arg1,arg2);
}

Message* Handler::obtainMessage(int what,int arg1,int arg2,void*obj){
    return Message::obtain(this,what,arg1,arg2,obj);
}

/* The self-obtaining senders (post family, sendEmptyMessage*) must not
 * obtain a Message they cannot deliver: on the dead-looper path
 * (onLooperDestroyed nulls mQueue) Java drops the obtained reference for
 * GC, C++ would leak it whole (vg: one 88B Message + its callback block
 * per teardown-time post — e.g. the scrollbar fade awakened while
 * fragments apply special-effect state during the exit sweep). The
 * pre-check owns the fix; the quitting-queue path needs none —
 * MessageQueue::enqueueMessage already recycles there
 * (MessageQueue.java:599). Recycling at the wrapper instead would
 * double-recycle against that path (pool-full deletes the Message). */
bool Handler::post(const Runnable& r){
    if (mQueue == nullptr) { LOGW("post: looper gone, dropping callback"); return false; }
    return sendMessageDelayed(getPostMessage(r),0);
}

bool Handler::postAtTime(const Runnable& r,int64_t uptimeMillis){
    if (mQueue == nullptr) { LOGW("postAtTime: looper gone, dropping callback"); return false; }
    return sendMessageAtTime(getPostMessage(r),uptimeMillis);
}

bool Handler::postAtTime(const Runnable& r,void* token,int64_t uptimeMillis){
    if (mQueue == nullptr) { LOGW("postAtTime: looper gone, dropping callback"); return false; }
    return sendMessageAtTime(getPostMessage(r,token),uptimeMillis);
}

bool Handler::postDelayed(const Runnable& r,long delayMillis){
    if (mQueue == nullptr) { LOGW("postDelayed: looper gone, dropping callback"); return false; }
    return sendMessageDelayed(getPostMessage(r),delayMillis);
}

bool Handler::postAtFrontOfQueue(const Runnable&r){
    if (mQueue == nullptr) { LOGW("postAtFrontOfQueue: looper gone, dropping callback"); return false; }
    /* Handler.java:557-559 verbatim: when==0, the true head insert —
     * sendMessageDelayed(m,0) stamps "now" and the queue's insertion walk
     * slots it BEHIND every already-due message, silently demoting the
     * only in-tree caller (View::postUpdate, incl. the back-to-back
     * keep-clear/gesture pair) from front-of-queue to FIFO-among-due. */
    return sendMessageAtFrontOfQueue(getPostMessage(r));
}

}//namespace cdroid
