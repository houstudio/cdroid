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
#ifndef __CLOSEABLE_H__
#define __CLOSEABLE_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Minimal port of java.lang.AutoCloseable used by ViewModel to track resources
 * that must be released on clear().
 *********************************************************************************/
namespace cdroid{
namespace lifecycle{

class CDROID_PUBLIC_API Closeable{
public:
    virtual ~Closeable() = default;
    virtual void close() {}
};

}//namespace lifecycle
}//namespace cdroid
#endif
