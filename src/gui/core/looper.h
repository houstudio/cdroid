/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __ALOOPER_H__
#define __ALOOPER_H__
#include <core/cdroidefs.h>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <list>
#include <cstdint>
#include <core/callbackbase.h>
#include <core/message.h>

namespace cdroid{
typedef int64_t nsecs_t;
typedef int (*Looper_callbackFunc)(int fd, int events, void* data);
class Handler;
class MessageQueue;

class CDROID_PUBLIC_API LooperCallback{
protected:
    virtual ~LooperCallback();
public:
    virtual int handleEvent(int fd, int events, void* data) = 0;
};

class CDROID_PUBLIC_API MessageHandler{
private:
    uint32_t mFlags;
    friend class Looper;
protected:
    MessageHandler();
    virtual ~MessageHandler();
    void setOwned(bool looper);
public:
    virtual void dispatchMessage(Message&);
    virtual void handleMessage(Message& message)=0;
    virtual void handleIdle();
    // CDROID: called by ~Looper for every registered handler. The Looper owns
    // the MessageQueue, so handlers still holding back-pointers must drop them
    // here or a handler destroyed after the Looper reads freed memory.
    virtual void onLooperDestroyed(){}
};

class CDROID_PUBLIC_API EventHandler{
protected:
    uint32_t mFlags;
    friend class Looper;
protected:
    EventHandler();
    virtual ~EventHandler();
    void setOwned(bool looper);
public:
    virtual int checkEvents()=0;
    virtual int handleEvents()=0;
};

class CDROID_PUBLIC_API Looper{
private:
    using SequenceNumber = uint64_t;
    struct CDROID_PUBLIC_API Request {
        int fd;
        int ident;
        int events;
        LooperCallback* callback1;
        Looper_callbackFunc callback2;
        void* data;
    };
    struct CDROID_PUBLIC_API Response {
        SequenceNumber seq;
        int events;
        Request request;
    };

    struct CDROID_PUBLIC_API MessageEnvelope {
        MessageEnvelope() : uptime(0),handler(nullptr){}
        MessageEnvelope(nsecs_t u, MessageHandler* h,
            const Message& m) : uptime(u), handler(h), message(m) {
        }
        nsecs_t uptime;
        MessageHandler* handler;
        Message message;
    };
    
    int  mWakeEventFd; // read end, immutable (eventfd: same as write end)
    int  mWakeWriteFd; // write end, immutable (pipe/socket pair; ==mWakeEventFd for eventfd)
    std::recursive_mutex mLock;

    std::list<MessageEnvelope> mMessageEnvelopes; // guarded by mLock
    std::list<MessageHandler*>mHandlers;
    std::list<EventHandler*> mEventHandlers;

    MessageQueue* mQueue;  // Java MessageQueue (CDROID extension), owned by this Looper

    // Whether we are currently waiting for work.  Not protected by a lock,
    // any use of it is racy anyway.
    bool mPolling;
    bool mSendingMessage; // guarded by mLock
    bool mAllowNonCallbacks; // immutable
    bool mEpollRebuildRequired; // guarded by mLock

    class IOEventProcessor* mEpoll;
    //int  mEpollFd;// guarded by mLock but only modified on the looper thread

    // Locked list of file descriptor monitoring requests.
    std::unordered_map<SequenceNumber, Request> mRequests; //guarded by mLock
    std::unordered_map<int,SequenceNumber>mSequenceNumberByFd; //guarded by mLock
    SequenceNumber mNextRequestSeq;

    // This state is only used privately by pollOnce and does not require a lock since
    // it runs on a single thread.
    std::vector<Response> mResponses;
    size_t mResponseIndex;
    nsecs_t mNextMessageUptime;
private:
    static Looper*sMainLooper;
    int doEventHandlers();
    int pollInner(int timeoutMillis);
    int removeSequenceNumberLocked(SequenceNumber seq);
    void awoken();
    // Open/close the wake channel. Backend chosen at compile time: eventfd on
    // Linux when available, else a POSIX self-pipe, else a loopback socket pair
    // (Windows/wepoll only polls sockets).
    bool openWakeFds();
    void closeWakeFds();
    void pushResponse(int events, const Request& request);
    void rebuildEpollLocked();
    void scheduleEpollRebuildLocked();
    int  addFd(int fd, int ident, int events,const LooperCallback* callback1,Looper_callbackFunc callback2, void* data);
protected:
public:
    enum {
        POLL_WAKE = -1,
        POLL_CALLBACK = -2,
        POLL_TIMEOUT = -3,
        POLL_ERROR = -4,
    };
    enum {
        EVENT_INPUT = 1 << 0,
        EVENT_OUTPUT = 1 << 1,
        EVENT_ERROR = 1 << 2,
        EVENT_HANGUP = 1 << 3,
        EVENT_INVALID = 1 << 4,
    };

    enum {
        PREPARE_ALLOW_NON_CALLBACKS = 1<<0
    };
public:
    Looper(bool allowNonCallbacks=false);
    virtual ~Looper();
    [[deprecated("This function is deprecated, please use myLooper() or getMainLooper() instead.")]]
    static Looper*getDefault();
    static Looper*getMainLooper();
    static Looper*myLooper();
    static void prepareMainLooper();
    static Looper*prepare(int opts);
    static void setForThread(Looper* looper);
    static Looper* getForThread();
    bool getAllowNonCallbacks() const;
    MessageQueue* getQueue();
    /* Dispatch every DUE message + idle handlers, once. Normal pumps reach
       this through pollInner; quit-time teardown (WindowManager's sweep) calls
       it directly so deferred posts still run before their owners die. */
    void drainMessageQueue();
    int  pollOnce(int timeoutMillis, int* outFd, int* outEvents, void** outData);
    inline int pollOnce(int timeoutMillis) {
        return pollOnce(timeoutMillis, NULL, NULL, NULL);
    }
    int  pollAll(int timeoutMillis, int* outFd, int* outEvents, void** outData);
    inline int pollAll(int timeoutMillis) {
        return pollAll(timeoutMillis, NULL, NULL, NULL);
    }
    bool loopOnce();
    void loop();
    void wake();
    // Looper.java:382 — shut down this looper (drops pending messages).
    // The main thread's queue is not allowed to quit (MessageQueue guard).
    void quit();
    // Looper.java:391 — process already-due messages, then shut down.
    void quitSafely();
    int  addFd(int fd, int ident, int events, Looper_callbackFunc callback, void* data);
    int  addFd(int fd, int ident, int events, const LooperCallback* callback, void* data);
    int  removeFd(int fd);
    void sendMessage(const MessageHandler* handler, const Message& message);
    void sendMessageDelayed(nsecs_t uptimeDelay, const MessageHandler* handler,const Message& message);
    void sendMessageAtTime(nsecs_t uptime, const MessageHandler* handler,const Message& message);
    bool hasMessages(const MessageHandler* handler,int what,void*obj);
    void removeMessages(const MessageHandler* handler);
    void removeMessages(const MessageHandler* handler, int what);
    void removeCallbacks(const MessageHandler* handler,const Runnable& r);
    bool isPolling() const;

    void addHandler(MessageHandler*);
    void removeHandler(MessageHandler*);
    void addEventHandler(const EventHandler*handler);
    void removeEventHandler(const EventHandler*handler);
};
}
#endif
