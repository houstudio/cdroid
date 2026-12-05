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
#ifndef __ANIMATION_PROPERTY_H__
#define __ANIMATION_PROPERTY_H__
#include <core/cdroidefs.h>
#include <string>
#include <core/any.h>
#include <core/variant.h>
#include <core/rect.h>
#include <drawable/pathparser.h>
#define VARIANT_AS_ANIMATEDVAUE 1
namespace cdroid{
#if VARIANT_AS_ANIMATEDVAUE
  // Rect/RectF/PointF added for android.transition ofObject(Rect/PointF) animations (ChangeBounds etc.).
  // Cairo::Matrix is intentionally NOT here: transitions animate matrices by driving a fraction
  // and computing the matrix directly (see ChangeTransform/ChangeImageTransform), since cairo's
  // matrix type is kept out of this variant.
  typedef nonstd::variant<int,float,PathParser::PathData,Rect,RectF,PointF>AnimateValue;
  #if variant_CPP17_OR_GREATER
     #define GET_VARIANT(vt,type) std::get<type>(vt)
  #else
     #define GET_VARIANT(vt,type) vt.get<type>()
  #endif
#else
  typedef nonstd::any AnimateValue;
  #define GET_VARIANT(vt,type) nonstd::any_cast<type>(vt)
#endif

class CDROID_PUBLIC_API Property{
public:
    static constexpr int UNDEFINED =-1;
    static constexpr int INT_TYPE = 0;
    static constexpr int COLOR_TYPE=1;
    static constexpr int FLOAT_TYPE=2;
    static constexpr int PATH_TYPE =3;
protected:
    int mType;
    std::string mName;
public:
    Property(const std::string&name);
    Property(const std::string&name,int type);
    virtual AnimateValue get(void* t)const;
    virtual void set(void* object,const AnimateValue& value)const;
    const std::string getName()const;
    int getType()const;
    /* Default by-name resolver slot: view.cc seeds it at static-init with a
     * shim that virtual-dispatches the target's ofProperty(const std::string&)
     * (the vtable is the no-reflection stand-in for AOSP's per-Class reflection
     * lookup, PVH.java:102). The animation layer itself must not depend on
     * view.h — callers hand the target through as void*. */
    using PropertyResolverFn = const Property*(*)(void* target, const std::string&);
    static PropertyResolverFn defaultResolver;
    /* String-form resolution through the default slot (objectanimator's
     * ofObject-by-name path; loud miss mirrors AOSP's "not found on target
     * class" — the animation becomes a no-op instead of crashing). */
    static const Property* resolveFor(void* target, const std::string& name) {
        return defaultResolver ? defaultResolver(target, name) : nullptr;
    }
};

class CDROID_PUBLIC_API FloatProperty:public Property{
public:
    FloatProperty(const std::string& name):Property(name,FLOAT_TYPE){
    }

    virtual void setValue(void* object, float value)const{
        set(object,value);
    }

    float getValue(void*object)const{
        return GET_VARIANT(get(object),float);
    };
};

}/*endof namespace*/

/* Property registry macros. Entries are borrowed singletons (static storage;
 * nothing is created or freed). REGISTER_PROPERTY_IN targets a module table
 * (view.cc's viewProperties is the reference); REGISTER_APP_PROPERTY is the
 * app face for custom View-subclass properties (ofFloat("name") resolves
 * them; collisions with framework names lose silently). */
#include <core/classloader.h>
/* one extra hop so __COUNTER__ expands inside nested macros */
#define CDROID_PROPERTY_REG_3(cnt, tableFn, key, expr)                            \
    static const bool cdroid_property_##cnt = [](){                              \
        ::cdroid::Property* const p_ = (::cdroid::Property*)(expr);                \
        tableFn().registerFunction(key, [p_]{ return p_; });                      \
        return true; }()
#define CDROID_PROPERTY_REG_2(cnt, tableFn, key, expr)                            \
    CDROID_PROPERTY_REG_3(cnt, tableFn, key, expr)
#define REGISTER_PROPERTY_IN(tableFn, key, expr)                                  \
    CDROID_PROPERTY_REG_2(__COUNTER__, tableFn, key, expr)

#define REGISTER_APP_PROPERTY(key, expr)                                          \
    static const bool cdroid_appproperty_##__COUNTER__ = [](){                    \
        ::cdroid::View::registerPropertyForName(key,                              \
                []{ return (::cdroid::Property*)(expr); });                       \
        return true; }()

#endif/*__ANIMATION_PROPERTY_H__*/
