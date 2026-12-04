#if 1//ndef HAVE_INPUT_H
#include<linux/input.h>
#else
#define EV_SYN                  0x00
#define EV_KEY                  0x01
#define EV_REL                  0x02
#define EV_ABS                  0x03
#define EV_MSC                  0x04
#define EV_SW                   0x05
#define EV_LED                  0x11
#define EV_SND                  0x12
#define EV_REP                  0x14
#define EV_FF                   0x15
#endif
#ifdef HAVE_POLL_H
#include <poll.h>
#endif
#ifdef HAVE_EPOLL_H
#include <sys/epoll.h>
#endif
#include <cdtypes.h>
#include <cdinput.h>
#include <map>
#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <cdlog.h>
#include <string.h>
#include <sys/types.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <climits>
#include <sys/inotify.h>
#include <time.h>
typedef struct DeviceNode{
    int fd;
    std::string name;
    DeviceNode(int _fd,const std::string&str){
        fd=_fd;
        name=str;
    }
} DEVICENODE;

/* A node whose open loses the udev re-chown race parks here instead of
 * sleeping inside InputGetEvents — that function is the single reader loop
 * for ALL input (and the UI thread's per-frame probe in choreographer mode);
 * any sleep there freezes input delivery, and the UI itself in that mode.
 * Each poll tick retries one non-blocking attempt; IN_ATTRIB (udev's chmod)
 * wakes select immediately; the deadline drops the path with a log. */
typedef struct PendingOpen {
    std::string path;
    int64_t deadlineMs;   // CLOCK_MONOTONIC ms
    int lastErrno;
    PendingOpen(const std::string&p,int64_t d,int e):path(p),deadlineMs(d),lastErrno(e){}
} PENDINGOPEN;
typedef struct {
    int maxfd;
    int inotify;
    int pipe[2];
    std::vector<DEVICENODE> fds;
    std::vector<DEVICENODE>::iterator findByFd(int fd) {
        for(auto it=fds.begin(); it!=fds.end(); it++)
            if(it->fd==fd)return it;
        return fds.end();
    }

    std::vector<DEVICENODE>::iterator findByPath(const std::string&path) {
        for(auto it=fds.begin(); it!=fds.end(); it++)
            if(it->name==path)return it;
        return fds.end();
    }
    std::vector<PENDINGOPEN> pendingOpens;
} INPUTDEVICEMGR;

static INPUTDEVICEMGR dev= {0,0};
#define WATCHED_PATH "/dev/input"
int32_t InputInit() {
    if(dev.pipe[0] > 0)
        return 0;
    pipe(dev.pipe);
    dev.fds.push_back({dev.pipe[0],"pipe"});
    dev.maxfd = dev.pipe[0];
    int rc = fcntl(dev.pipe[0],F_SETFL,O_NONBLOCK);
    struct dirent **namelist=nullptr;
    LOGD("cplusplus=%d fcntl=%d fd[0]=%d input_event.size=%d %d",__cplusplus,rc,dev.fds[0].fd,sizeof(struct input_event),sizeof(struct timeval));
    int nf=scandir(WATCHED_PATH,&namelist,[](const struct dirent * ent)->int{
        char fname[PATH_MAX];
        int fd = -1;
        snprintf(fname,sizeof(fname),WATCHED_PATH"/%s",ent->d_name);
        if(ent->d_type != DT_DIR) {
            const int clock = CLOCK_MONOTONIC;
            /*if your kernel's CONFIG_INPUT_PROC_CLOCK is realtime and no RTC,the clock must be setted as CLOCK_MONOTONIC*/
            fd = open(fname,O_RDWR|O_NONBLOCK);
            ioctl(fd,EVIOCSCLOCKID,&clock);
            if(fd > 0) {
                dev.maxfd=std::max(dev.maxfd,fd);
                dev.fds.push_back({fd,fname});
            }
        }
        return fd>0;
    },nullptr);
    for (int i = 0; i < nf; i++) {
        free(namelist[i]); // scandir's contract: each entry is caller-owned
    }
    free(namelist);
    dev.inotify = inotify_init1(IN_NONBLOCK);
    dev.fds.push_back({dev.inotify,WATCHED_PATH});
    // maxfd must cover the inotify fd too — without this, select() never
    // watches it and the hot-plug branch below is unreachable (observed
    // "maxfd=5 ... inotify=7": uinput devices came and went unseen).
    dev.maxfd = std::max(dev.maxfd, dev.inotify);
    // IN_ATTRIB: udev's re-chown of a just-created node wakes the reader at
    // once instead of waiting out the poll tick (the pending-open signal).
    inotify_add_watch (dev.inotify,WATCHED_PATH,IN_CREATE | IN_DELETE | IN_ATTRIB);//|IN_OPEN | IN_CLOSE|IN_MODIFY);
    LOGI("maxfd=%d numfd=%d inotify=%d\r\n",dev.maxfd,nf+1,dev.inotify);
    return 0;
}

#define SET_BIT(array,bit)    ((array)[(bit)/8] |= (1<<((bit)%8)))

int32_t InputGetDeviceInfo(int device,INPUTDEVICEINFO*devinfo) {
    int rc1,rc2,rcc = 0,version = -1;
    memset(devinfo,0,sizeof(INPUTDEVICEINFO));
    struct input_id id = {0,0};
    rc1 = ioctl(device, EVIOCGNAME(sizeof(devinfo->name) - 1),devinfo->name);
    rc2 = ioctl(device, EVIOCGID, &id);
    rc2 = ioctl(device, EVIOCGVERSION,&version);
    rc2 = ioctl(device, EVIOCGUNIQ(sizeof(devinfo->uniqueId)),devinfo->uniqueId);
    LOGD("device[%s]%d  vid:%d pid:%d ver:%d id:%s clockset=%d",devinfo->name,device,id.vendor,id.product,version,devinfo->uniqueId,rcc);

    for(int i=0,j=0; i<ABS_CNT; i++) {
        struct input_absinfo info;
        if((0==ioctl(device, EVIOCGABS(i),&info))&&(info.minimum!=info.maximum)) {
            INPUTAXISINFO*a = devinfo->axis+j++;
            a->axis   = i;
            a->fuzz   = info.fuzz;
            a->flat   = info.flat;
            a->minimum= info.minimum;
            a->maximum= info.maximum;
            a->resolution=info.resolution;
            LOGI_IF(a->maximum-a->minimum||1,"dev %d axis[%d]=[%d,%d,%d]",device,a->axis, a->minimum,a->maximum,a->resolution);
        }
    }
    devinfo->product= id.product;
    devinfo->vendor = id.vendor;
    devinfo->version= id.version;
    ioctl(device, EVIOCGBIT(EV_KEY, sizeof(devinfo->keyBitMask)), devinfo->keyBitMask);
    ioctl(device, EVIOCGBIT(EV_ABS, sizeof(devinfo->absBitMask)), devinfo->absBitMask);
    ioctl(device, EVIOCGBIT(EV_REL, sizeof(devinfo->relBitMask)), devinfo->relBitMask);
    ioctl(device, EVIOCGBIT(EV_SW, sizeof(devinfo->swBitMask)), devinfo->swBitMask);
    ioctl(device, EVIOCGBIT(EV_LED, sizeof(devinfo->ledBitMask)), devinfo->ledBitMask);
    ioctl(device, EVIOCGBIT(EV_FF, sizeof(devinfo->ffBitMask)), devinfo->ffBitMask);
    ioctl(device, EVIOCGPROP(sizeof(devinfo->propBitMask)), devinfo->propBitMask);
    switch(device) {
    case INJECTDEV_TOUCH:
        strcpy(devinfo->name,"Touch-Inject");
        devinfo->vendor = INJECTDEV_TOUCH>>16;
        devinfo->product= INJECTDEV_TOUCH&0xFF;
#if 0  //case to make injectdevice as single touch
        SET_BIT(devinfo->keyBitMask,BTN_TOUCH);
        SET_BIT(devinfo->absBitMask,ABS_X);
        SET_BIT(devinfo->absBitMask,ABS_Y);
#else
        SET_BIT(devinfo->keyBitMask,BTN_TOUCH);
        SET_BIT(devinfo->absBitMask,ABS_MT_POSITION_X);
        SET_BIT(devinfo->absBitMask,ABS_MT_POSITION_Y);
#endif
        SET_BIT(devinfo->propBitMask,INPUT_PROP_POINTER);
        SET_BIT(devinfo->propBitMask,INPUT_PROP_DIRECT);
        break;
    case INJECTDEV_MOUSE:
        strcpy(devinfo->name,"Mouse-Inject");
        devinfo->vendor = INJECTDEV_MOUSE>>16;
        devinfo->product= INJECTDEV_MOUSE&0xFF;
        SET_BIT(devinfo->keyBitMask,BTN_MOUSE);
        SET_BIT(devinfo->relBitMask,REL_X);
        SET_BIT(devinfo->relBitMask,REL_Y);
        SET_BIT(devinfo->propBitMask,INPUT_PROP_POINTER);
        break;
    case INJECTDEV_KEY:
        strcpy(devinfo->name,"qwerty");
        devinfo->vendor = INJECTDEV_KEY>>16;
        devinfo->product= INJECTDEV_KEY&0xFF;
        SET_BIT(devinfo->keyBitMask,BTN_MISC);
        SET_BIT(devinfo->keyBitMask,KEY_OK);
        SET_BIT(devinfo->propBitMask,0);
        break;
    default:
        break;
    }
    return 0;
}

int32_t InputInjectEvents(const INPUTEVENT*es,uint32_t count,uint32_t timeout) {
    const char*evtnames[] = {"SYN","KEY","REL","ABS","MSC","SW"};
    struct timespec tv;
    INPUTEVENT*events = (INPUTEVENT*)malloc(count*sizeof(INPUTEVENT));
    memcpy(events,es,count*sizeof(INPUTEVENT));

    if(dev.pipe[1]>0) {
        int rc = write(dev.pipe[1],events,count*sizeof(INPUTEVENT));
        LOGV_IF(count&&(es->type<=EV_SW),"pipe=%d %s,%x,%x write=%d",dev.pipe[1],evtnames[es->type],es->code,es->value,rc);
    }
    free(events);
    return count;
}

static int64_t steadyNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (int64_t)ts.tv_sec*1000 + ts.tv_nsec/1000000;
}

/* One non-blocking open attempt per parked path — called every InputGetEvents
 * round (the poll tick bounds the rate; IN_ATTRIB makes udev's chmod wake
 * select at once). Emits EV_ADD on success; drops at the deadline. Never
 * sleeps: a failure parks, the next tick retries. */
static void processPendingOpens(INPUTEVENT*&e,int&count,uint32_t max) {
    if(dev.pendingOpens.empty())return;
    const int64_t now = steadyNowMs();
    for(auto it=dev.pendingOpens.begin(); it!=dev.pendingOpens.end();) {
        const int fd = open(it->path.c_str(),O_RDWR|O_NONBLOCK);
        if(fd>=0) {
            if(count>=max) { close(fd); break; }   // batch full — next round
            const int clock = CLOCK_MONOTONIC;     // same stamp as InputInit
            ioctl(fd,EVIOCSCLOCKID,&clock);
            dev.fds.push_back({fd,it->path});
            dev.maxfd=std::max(dev.maxfd,fd);
            e->device = fd;
            e->type = EV_ADD;
            e++;count++;
            LOGI("device %s:%d created (deferred open)",it->path.c_str(),fd);
            it = dev.pendingOpens.erase(it);
        } else if(now>=it->deadlineMs) {
            LOGW("device %s open abandoned after deadline: %s",
                 it->path.c_str(),strerror(it->lastErrno));
            it = dev.pendingOpens.erase(it);
        } else {
            it->lastErrno = errno;
            ++it;
        }
    }
}

int32_t InputGetEvents(INPUTEVENT*outevents,uint32_t max,uint32_t timeout) {
    int rc,count = 0,event_pos = 0;
    struct timeval tv;
    struct input_event events[64];
    char inotifyBuffer[512];
    INPUTEVENT*e = outevents;
    fd_set rfds;
    static const char*type2name[]= {"SYN","KEY","REL","ABS","MSC","SW"};
    tv.tv_usec= (timeout%1000)*1000;//1000L*timeout;
    tv.tv_sec = timeout/1000;
    FD_ZERO(&rfds);
    for(int i = 0; i < dev.fds.size(); i++) {
        FD_SET(dev.fds[i].fd,&rfds);
    }
    if((rc = select(dev.maxfd+1,&rfds,NULL,NULL,&tv))<0) {
        LOGD("select error");
        return E_ERROR;
    }
    /* Deferred opens ride every round (tick-driven, zero sleep) — including
     * rounds where select timed out with nothing readable. */
    processPendingOpens(e,count,max);
    std::vector<DEVICENODE> FDS = dev.fds;
    for(int i=0; i < FDS.size(); i++) {
        if(!FD_ISSET(FDS[i].fd,&rfds))continue;
        if(FDS[i].fd == dev.pipe[0]) { //for pipe
            rc = read(FDS[i].fd,e, (max-count)*sizeof(INPUTEVENT));
            e += rc/sizeof(INPUTEVENT);
            count += rc/sizeof(INPUTEVENT);
        } else if(FDS[i].fd == dev.inotify) {
            int elen=0;
            struct inotify_event*ievent=(struct inotify_event*)inotifyBuffer;
            const int total = read(dev.inotify,inotifyBuffer,sizeof(inotifyBuffer));
            LOGI("read(dev.inotify=%d/%d)",total,sizeof(struct inotify_event));
            if(total<sizeof(struct inotify_event))
                continue;
            while(elen<total) {
                ievent = (struct inotify_event*)(inotifyBuffer+event_pos);
                std::string path = WATCHED_PATH;
                path.append("/").append(ievent->name);
                const int eventsize = sizeof(struct inotify_event)+ievent->len;
                rc -= eventsize;
                event_pos += eventsize;
                if(ievent->mask & IN_DELETE) {
                    auto it = dev.findByPath(path);
                    if(it==dev.fds.end()) {   // an untracked node (open parked/abandoned)
                        LOGW("..device %s deleted but not tracked",path.c_str());
                    } else {
                    e->device = it->fd;
                    e->type = EV_REMOVE;
                    LOGI("..device %s:%d/%d deleted",path.c_str(),ievent->wd,it->fd);
                        /* Short-lived injector tools write their final events
                         * and exit within microseconds — the tail (a tap's
                         * UP frame) can land in the buffer after this round's
                         * device read but before this delete. A hot-plugged
                         * node sits AFTER the inotify fd in the scan order,
                         * so this branch may run before that slot: drain the
                         * dying fd into the batch BEFORE closing (reads are
                         * O_NONBLOCK — the drain ends on EAGAIN, no block),
                         * then FD_CLR keeps the stale FDS slot a no-op. */
                        while((rc = read(it->fd, events, sizeof(events))) > 0) {
                            for(int j=0; j<rc/sizeof(struct input_event) && count<max; j++,e++,count++) {
                                e->tv_sec  = events[j].time.tv_sec;
                                e->tv_usec = events[j].time.tv_usec;
                                e->type    = events[j].type;
                                e->code    = events[j].code;
                                e->value   = events[j].value;
                                e->device  = it->fd;
                            }
                        }
                        FD_CLR(it->fd,&rfds);
                        close(it->fd);
                        dev.fds.erase(it);
                        e++;
                    }
                } else if(ievent->mask & IN_CREATE) {
                    /* The node appears with the kernel default (root:root
                       0600) and udev re-chowns it a few ms later — an
                       immediate open loses that race with EACCES. One
                       non-blocking attempt now; a failure parks the path on
                       the pending list (retried each tick / on IN_ATTRIB,
                       dropped at the deadline) — InputGetEvents must never
                       sleep, it is the single reader loop for all input. */
                    const int newfd = open(path.c_str(),O_RDWR|O_NONBLOCK);
                    if(newfd>=0) {
                        const int clock = CLOCK_MONOTONIC;
                        ioctl(newfd,EVIOCSCLOCKID,&clock);
                        dev.fds.push_back({newfd,path});
                        dev.maxfd=std::max(dev.maxfd,newfd);
                        e->device = newfd;
                        e->type = EV_ADD;
                        e++;count++;
                        LOGI("device %s:%d created",path.c_str(),newfd);
                    } else {
                        dev.pendingOpens.push_back(
                            {path,steadyNowMs()+2000,errno});
                        LOGI("device %s open deferred (%s), parked for retry",
                             path.c_str(),strerror(errno));
                    }
                } else if(ievent->mask & IN_ATTRIB) {
                    /* udev re-chowned a node (the chmod the pending opens are
                       waiting for): the round-start processor already retried
                       this tick — nothing further to do here. */
                } else {
                    LOGI("device %s:%d event=%x rc=%d",path.c_str(),ievent->wd,ievent->mask,IN_CREATE,IN_DELETE,rc);
                }
                elen+=(sizeof(struct inotify_event)+ievent->len);
            }
        } else {/*for input devices*/
            rc = read(FDS[i].fd,events, sizeof(events)/sizeof(struct input_event));
            for(int j=0; (rc>0)&&j<rc/sizeof(struct input_event)&&(count<max); j++,e++,count++) {
                e->tv_sec = events[j].time.tv_sec;
                e->tv_usec= events[j].time.tv_usec;
                e->type = events[j].type;
                e->code = events[j].code;
                e->value= events[j].value;
                e->device = FDS[i].fd;
                LOGV_IF(e->type<EV_SW,"fd:%d [%s]%02x,%02x,%02x time=%ld.%06ld",FDS[i].fd,
                        type2name[e->type],e->type,e->code,e->value,e->tv_sec,e->tv_usec);
            }
        }
    }
    return e-outevents;
}

