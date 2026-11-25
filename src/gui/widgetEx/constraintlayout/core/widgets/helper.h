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

/*
 * Ported to C++ for CDROID from androidx.constraintlayout.core.widgets.Helper.
 * Header-only: interface to virtual objects (Guideline/Barrier/Group/...).
 */
#ifndef CDROID_CONSTRAINTLAYOUT_CORE_WIDGETS_HELPER_H
#define CDROID_CONSTRAINTLAYOUT_CORE_WIDGETS_HELPER_H
#include <core/cdroidefs.h>

namespace cdroid {

class ConstraintWidget;
class ConstraintWidgetContainer;

/** Interface to virtual objects */
class CDROID_PUBLIC_API Helper {
  public:
    virtual ~Helper() = default;
    virtual void updateConstraints(ConstraintWidgetContainer* container) = 0;
    virtual void add(ConstraintWidget* widget) = 0;
    virtual void removeAllIds() = 0;
};

} // namespace cdroid

#endif // CDROID_CONSTRAINTLAYOUT_CORE_WIDGETS_HELPER_H
