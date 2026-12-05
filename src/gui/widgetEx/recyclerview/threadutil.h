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
#ifndef __THREAD_UTIL_H__
#define __THREAD_UTIL_H__
#include <core/cdroidefs.h>

#include <widgetEx/recyclerview/tilelist.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.ThreadUtil<T>: the proxy surface
 * AsyncListUtil uses to talk to itself across threads.
 */
template <class T>
class ThreadUtil {
public:
    /** The main-thread side of the message contract. */
    class CDROID_PUBLIC_API MainThreadCallback {
    public:
        virtual ~MainThreadCallback() = default;
        virtual void updateItemCount(int generation, int itemCount) = 0;
        virtual void addTile(int generation, typename TileList<T>::Tile* tile) = 0;
        virtual void removeTile(int generation, int position) = 0;
    };

    /** The background-thread side of the message contract. */
    class CDROID_PUBLIC_API BackgroundCallback {
    public:
        virtual ~BackgroundCallback() = default;
        virtual void refresh(int generation) = 0;
        virtual void updateRange(int rangeStart, int rangeEnd,
                int extRangeStart, int extRangeEnd, int scrollHint) = 0;
        virtual void loadTile(int position, int scrollHint) = 0;
        virtual void recycleTile(typename TileList<T>::Tile* tile) = 0;
    };

    virtual ~ThreadUtil() = default;
    /** Returns a proxy that queues calls onto the main thread (heap-owned by the caller). */
    virtual MainThreadCallback* getMainThreadProxy(MainThreadCallback& callback) = 0;
    /** Returns a proxy that queues calls onto a background thread (heap-owned by the caller). */
    virtual BackgroundCallback* getBackgroundProxy(BackgroundCallback& callback) = 0;
};

} /*endof namespace*/
#endif /*__THREAD_UTIL_H__*/
