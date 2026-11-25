/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License
 * as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 *********************************************************************************/
#ifndef __GUI_WIDGET_CURSOR_H__
#define __GUI_WIDGET_CURSOR_H__
#include <core/cdroidefs.h>
/* Minimal port of android.database.Cursor (android-36): only the surface the
 * tree actually consumes today — AlphabetIndexer (widget/alphabetindexer.h)
 * rides a Cursor, and app/alertcontroller.h forward-declares this class for
 * its cursor-backed alert list. The full android.database.Cursor interface is
 * far larger (windows, extras, per-type getters, ...); grow this interface as
 * consumers appear rather than porting it wholesale.
 *
 * Nullable strings: Java's `String getString(int)` may return null; the port
 * seam is the pair getString()/isNull() (isNull is a real Cursor method in
 * android-36) — an empty getString() result is NOT necessarily null. */
#include <string>
#include <widget/adapter.h>   // DataSetObserver (android.database.DataSetObserver)

namespace cdroid{

class CDROID_PUBLIC_API Cursor{
public:
    virtual ~Cursor() = default;
    /* android.database.Cursor: "Returns the numbers of rows in the cursor." */
    virtual int  getCount()const=0;
    /* "Returns the current position of the cursor in the row set." -1 = before
     * first, getCount() = after last (AbstractCursor semantics). */
    virtual int  getPosition()const=0;
    /* "Move the cursor to an arbitrary position ... The return value is true
     * if the requested move was achieved, i.e. the windowed data access did
     * not fail." Out-of-range clamps to before-first/after-last (false). */
    virtual bool moveToPosition(int position)=0;
    /* "Returns the value of the requested column as a string." Null cells
     * surface as "" here — query isNull() to tell them apart. */
    virtual std::u16string getString(int columnIndex)const=0;
    /* "Returns true if the value in the indicated column is null." */
    virtual bool isNull(int columnIndex)const=0;
    /* "Register an observer that is called when changes happen to the content
     * backing this cursor." The port's DataSetObserver is a value EventSet —
     * a copy is stored; unregister with a copy of the SAME observer. */
    virtual void registerDataSetObserver(const DataSetObserver& observer)=0;
    /* "Unregister an observer that has previously been registered with this
     * cursor." */
    virtual void unregisterDataSetObserver(const DataSetObserver& observer)=0;
};

}//endof namespace
#endif/*__GUI_WIDGET_CURSOR_H__*/
