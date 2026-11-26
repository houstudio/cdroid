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
#include <animation/property.h>
#include <core/classloader.h>   // the property table rides it (borrowed singletons)
#include <view/viewgroup.h>
#include <widget/textview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
namespace cdroid{

Property::PropertyResolverFn Property::defaultResolver = nullptr;

using namespace cdroid::internal;

Property::Property(const std::string&name){
    mName = name;
    mType = UNDEFINED;
}

Property::Property(const std::string&name,int type){
    mName = name;
    mType = type;
}

AnimateValue Property::get(void* t) const{
    AnimateValue v=0.f;
    return v;
}

void Property::set(void* object,const AnimateValue& value) const{
}

int Property::getType()const{
    return mType;
}

const std::string Property::getName()const{
    return mName;
}

class DrawableAlphaProperty:public Property{
public:
    static DrawableAlphaProperty DRAWABLE_ALPHA;// = DrawableAlphaProperty();

    DrawableAlphaProperty() :Property("drawableAlpha",INT_TYPE){}

    AnimateValue get(void* object) const override{
        return ((Drawable*)object)->getAlpha();
    }
    void set(void*object, const AnimateValue&v) const override{
        ((Drawable*)object)->setAlpha(GET_VARIANT(v,int));
    }
};
DrawableAlphaProperty DrawableAlphaProperty::DRAWABLE_ALPHA;

class ChildrenAlphaProperty :public Property{

public:
    static ChildrenAlphaProperty CHILDREN_ALPHA;

    ChildrenAlphaProperty():Property("childrenAlpha",FLOAT_TYPE){}
    AnimateValue get(void*object) const override{
        void* tag = ((ViewGroup*)object)->getTag(R::id::mtrl_internal_children_alpha_tag);
        if (tag!=0) {
            float fltAlpha;
            const int intTag = (int)long(tag);
            memcpy(&fltAlpha,&intTag,sizeof(int));
            return fltAlpha;
        } else {
            return 1.f;
        }
    }

    void set(void*object, const AnimateValue& value)const override {
        int intAlpha;
        const float fltAlpha = GET_VARIANT(value,float);
        memcpy(&intAlpha,&fltAlpha,sizeof(int));
        ((ViewGroup*)object)->setTag(R::id::mtrl_internal_children_alpha_tag, (void*)long(intAlpha));
        for (int i = 0, count = ((ViewGroup*)object)->getChildCount(); i < count; i++) {
            View* child = ((ViewGroup*)object)->getChildAt(i);
            child->setAlpha(fltAlpha);
        }
    }
};
ChildrenAlphaProperty ChildrenAlphaProperty::CHILDREN_ALPHA;
////////////////////////////////////////////////////////////////////////////

#define DEFINE_FLOATPROPERTY(PROPNAME, METHOD, PROJ)        \
namespace {                                                 \
class prop_##PROJ : public Property {                       \
public:                                                     \
    prop_##PROJ() : Property(PROPNAME,FLOAT_TYPE) {}        \
    void set(void*obj,const AnimateValue& v)const override{ \
        ((View*)obj)->set##METHOD(GET_VARIANT(v,float));    \
    }                                                       \
    AnimateValue get(void*obj)const override                \
            { return ((View*)obj)->get##METHOD(); }         \
};                                                          \
static const prop_##PROJ PROJ;        \
}

#define DEFINE_INTPROPERTY(PROPNAME, METHOD, PROJ)          \
namespace {                                                 \
class prop_##PROJ : public Property {                       \
public:                                                     \
    prop_##PROJ() : Property(PROPNAME,INT_TYPE) {}          \
    void set(void*obj,const AnimateValue& v)const override{ \
        ((View*)obj)->set##METHOD(GET_VARIANT(v,int));      \
    }                                                       \
    AnimateValue get(void*obj)const override                \
            { return ((View*)obj)->get##METHOD(); }         \
};                                                          \
static const prop_##PROJ PROJ;        \
}

DEFINE_FLOATPROPERTY("elevation",Elevation,ELEVATION);
DEFINE_FLOATPROPERTY("pivotX",PivotX,PIVOT_X);
DEFINE_FLOATPROPERTY("pivotY",PivotY,PIVOT_Y);

DEFINE_INTPROPERTY("left",Left,LEFT);
DEFINE_INTPROPERTY("top",Top,TOP);
DEFINE_INTPROPERTY("right",Right,RIGHT);
DEFINE_INTPROPERTY("bottom",Bottom,BOTTOM);
DEFINE_INTPROPERTY("scrollX",ScrollX,SCROLL_X);
DEFINE_INTPROPERTY("scrollY",ScrollY,SCROLL_Y);

namespace {

class __TEXT_SIZE:public Property{
public:
    __TEXT_SIZE():Property("textSize",FLOAT_TYPE){}
    AnimateValue get(void* object)const override{
        TextView*tv=(TextView*)object;
        if (tv == nullptr) {
            return 0;
        }
        return tv->getTextSize();
    }
    void set(void* object,const AnimateValue& value)const override{
        TextView*tv=(TextView*)object;
        if (tv == nullptr) return;
        tv->setTextSize(GET_VARIANT(value,float));
    }

};
const __TEXT_SIZE TEXT_SIZE;

//////////////////////////////////////////////////////////////////////////////////////////

class __BACKGROUND_COLOR:public Property{
public:
    __BACKGROUND_COLOR():Property("backgroundColor",COLOR_TYPE){}
    AnimateValue get(void* object)const override{
        ColorDrawable*cd = dynamic_cast<ColorDrawable*>(((View*)object)->getBackground());
        if (cd == nullptr) {
            LOGE("backgroundColor property: background is not a ColorDrawable");
            return 0;
        }
        return cd->getColor();
    }
    void set(void* object,const AnimateValue& value)const override{
        ColorDrawable*cd = dynamic_cast<ColorDrawable*>(((View*)object)->getBackground());
        if (cd == nullptr) return;
        cd->mutate()->setColor(GET_VARIANT(value,int));
    }
};
const __BACKGROUND_COLOR BACKGROUND_COLOR;

//////////////////////////////////////////////////////////////////////////////////////////
class __CLIP_BOUNDS:public Property{
public:
    __CLIP_BOUNDS():Property("clipBounds"){}
    AnimateValue get(void* object)const override{
        Rect r;
        ((View*)object)->getClipBounds(r);
        return r;
    }
    void set(void* object,const AnimateValue& value)const override{
        Rect r = GET_VARIANT(value, Rect);
        ((View*)object)->setClipBounds(&r);
    }
};
const __CLIP_BOUNDS CLIP_BOUNDS;

}
/* Legacy global table: the entries below are View-family properties
 * (they static_cast the target to View) but their classes historically live
 * in this TU. View's own table (view.cc) carries the VIEW_PROPERTY family;
 * this table serves reigsterProperty-era app registrations and keeps the
 * historic entries until they migrate to their owner TUs. BORROWED
 * SINGLETONS ONLY (find(), never create()/createRaw()). */
/* IIFE-seeded at static-init (unconditionally — the old lazy static-local
 * never fired once fromName/reigsterProperty stopped calling props()): the
 * entries join ClassLoader<Property>::instance(), the same process-wide
 * table view.cc's VIEW_PROPERTY seeds, so View::ofProperty finds both. */
static const bool legacy_props_seeded = [] {
    ClassLoader<Property>& table = ClassLoader<Property>::instance();
        table.registerFunction("bottom", []{ return (Property*)&BOTTOM; });
        table.registerFunction("backgroundColor", []{ return (Property*)&BACKGROUND_COLOR; });
        table.registerFunction("clipBounds", []{ return (Property*)&CLIP_BOUNDS; });
        table.registerFunction("elevation", []{ return (Property*)&ELEVATION; });
        table.registerFunction("left", []{ return (Property*)&LEFT; });
        table.registerFunction("pivotX", []{ return (Property*)&PIVOT_X; });
        table.registerFunction("pivotY", []{ return (Property*)&PIVOT_Y; });
        table.registerFunction("textSize", []{ return (Property*)&TEXT_SIZE; });
        table.registerFunction("right", []{ return (Property*)&RIGHT; });
        table.registerFunction("scrollX", []{ return (Property*)&SCROLL_X; });
        table.registerFunction("scrollY", []{ return (Property*)&SCROLL_Y; });
        table.registerFunction("top", []{ return (Property*)&TOP; });
        table.registerFunction("drawableAlpha", []{ return (Property*)&DrawableAlphaProperty::DRAWABLE_ALPHA; });
    table.registerFunction("childrenAlpha", []{ return (Property*)&ChildrenAlphaProperty::CHILDREN_ALPHA; });
    return true;
}();




}/*endof namespace*/

