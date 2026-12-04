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
#ifndef __VIEWMODEL_H__
#define __VIEWMODEL_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.lifecycle.ViewModel. Coroutine viewModelScope is omitted;
 * the addCloseable/getCloseable/clear/onCleared contract is preserved.
 *********************************************************************************/
#include <string>
#include <vector>
#include <unordered_map>
#include <lifecycle/closeable.h>
namespace cdroid{
namespace lifecycle{

class CDROID_PUBLIC_API ViewModel{
public:
    ViewModel() = default;
    virtual ~ViewModel();

    // Adds a closeable bound to key; replaces (and closes) any previous one.
    // If already cleared, closes closeable immediately.
    void addCloseable(const std::string& key, Closeable* closeable);
    // Adds a closeable without a key.
    virtual void addCloseable(Closeable* closeable);
    // Returns the closeable bound to key, or null.
    Closeable* getCloseable(const std::string& key);

protected:
    // Called when this ViewModel is no longer used and will be destroyed.
    virtual void onCleared() {}

public: // internal
    // Closes all resources in order (keyed, then keyless), then invokes onCleared.
    void clear();

private:
    std::unordered_map<std::string, Closeable*> mKeyedCloseables;
    std::vector<Closeable*> mCloseables;
    bool mCleared = false;
};

}//namespace lifecycle
}//namespace cdroid
#endif
