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
#ifndef __NOOPNAVIGATOR_H__
#define __NOOPNAVIGATOR_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation.NoOpNavigator. A placeholder navigator that creates
 * destinations but never actually navigates (used by NavDeepLinkBuilder fallback).
 *********************************************************************************/
#include <navigation/navigator.h>
namespace cdroid{

class CDROID_PUBLIC_API NoOpNavigator : public Navigator{
public:
    NoOpNavigator(){ mName = "NoOp"; }
    NavDestination* createDestination() override;
};

}//namespace cdroid
#endif
