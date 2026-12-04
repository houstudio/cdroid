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
 * Ported to C++ for CDROID from androidx.constraintlayout.widget.Placeholder.
 */
#include <widgetEx/constraintlayout/helpers/placeholder.h>

#include <porting/cdlog.h>
#include <view/view.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <widgetEx/widgetex_styleable.h>
#include <widgetEx/constraintlayout/constraintlayout.h>


namespace cdroid {
using namespace cdroid::internal;
DECLARE_WIDGET2(Placeholder, "androidx.constraintlayout.widget.Placeholder");

Placeholder::Placeholder(Context* ctx,const AttributeSet* attrs):Placeholder(ctx,attrs,0){}

Placeholder::Placeholder(Context* ctx,const AttributeSet* pAttrs,int defStyleAttr)
    : View(ctx, pAttrs, defStyleAttr) {
    init(pAttrs);
}

void Placeholder::init(const AttributeSet* attrs) {
    setVisibility(mEmptyVisibility);
    if (attrs == nullptr) return;
    // TypedArray reads typed binary AXML values directly (AOSP pattern). content is a reference;
    // placeholder_emptyVisibility is an enum (visible/invisible/gone == View visibility ints).
    auto ta = getContext()->obtainStyledAttributes(attrs, R::styleable::Placeholder);
    if (ta) {
        namespace P = R::styleable;
        mContentId = (int)ta->getResourceId(P::Placeholder_content, -1);
        int emptyVis = ta->getInt(P::Placeholder_placeholder_emptyVisibility, mEmptyVisibility);
        if (emptyVis == View::VISIBLE || emptyVis == View::INVISIBLE || emptyVis == View::GONE) {
            mEmptyVisibility = emptyVis;
            setVisibility(mEmptyVisibility);
        }
    }
}

int Placeholder::getEmptyVisibility() const {
    return mEmptyVisibility;
}

void Placeholder::setEmptyVisibility(int visibility) {
    mEmptyVisibility = visibility;
}

void Placeholder::setContentId(int id) {
    if (mContentId == id) {
        return;
    }
    if (mContent != nullptr) {
        mContent->setVisibility(View::VISIBLE);
        if (auto* lp = dynamic_cast<ConstraintLayout::LayoutParams*>(mContent->getLayoutParams())) {
            lp->mIsInPlaceholder = false;
        }
        mContent = nullptr;
    }
    mContentId = id;
    if (id != ConstraintLayout::LayoutParams::UNSET) {
        View* parent = getParent();
        if (parent != nullptr) {
            View* v = parent->findViewById(id);
            if (v != nullptr) {
                v->setVisibility(View::GONE);
            }
        }
    }
}

void Placeholder::updatePreLayout(ConstraintLayout* container) {
    if (mContentId == -1) {
        setVisibility(mEmptyVisibility);
        return;
    }
    mContent = (container != nullptr) ? container->findViewById(mContentId) : nullptr;
    if (mContent != nullptr) {
        if (auto* lp = dynamic_cast<ConstraintLayout::LayoutParams*>(mContent->getLayoutParams())) {
            lp->mIsInPlaceholder = true;
        }
        mContent->setVisibility(View::VISIBLE);
        setVisibility(View::VISIBLE);
    }
}

void Placeholder::updatePostMeasure(ConstraintLayout* /*container*/) {
    if (mContent == nullptr) {
        return;
    }
    auto* lp = dynamic_cast<ConstraintLayout::LayoutParams*>(getLayoutParams());
    auto* lpContent = dynamic_cast<ConstraintLayout::LayoutParams*>(mContent->getLayoutParams());
    if (lp == nullptr || lpContent == nullptr || lp->mWidget == nullptr || lpContent->mWidget == nullptr) {
        return;
    }
    lpContent->mWidget->setVisibility(View::VISIBLE);
    // Adopt the content's resolved size unless the placeholder is FIXED on that axis.
    if (lp->mWidget->getHorizontalDimensionBehaviour()
            != ConstraintWidget::DimensionBehaviour::FIXED) {
        lp->mWidget->setWidth(lpContent->mWidget->getWidth());
    }
    if (lp->mWidget->getVerticalDimensionBehaviour()
            != ConstraintWidget::DimensionBehaviour::FIXED) {
        lp->mWidget->setHeight(lpContent->mWidget->getHeight());
    }
    lpContent->mWidget->setVisibility(View::GONE);
}

} // namespace cdroid
