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
#include <cstdio>
#include <animation/transformation.h>

namespace cdroid{

Transformation::Transformation() {
    clear();
}

void Transformation::operator=(const Transformation&o){
    mMatrix  = o.mMatrix;
    mClipRect= o.mClipRect;
    mAlpha   = o.mAlpha;
    mHasClipRect=o.mHasClipRect;
    mTransformationType=o.mTransformationType;
}

void Transformation::clear(){
    mMatrix=Cairo::identity_matrix();
    mClipRect.setEmpty();
    mHasClipRect = false;
    mAlpha = 1.0f;
    mTransformationType = TYPE_BOTH;
}

int Transformation::getTransformationType()const{
    return mTransformationType;
}

void Transformation::setTransformationType(int transformationType) {
    mTransformationType = transformationType;
}

void Transformation::set(const Transformation& t) {
    mAlpha = t.getAlpha();
    mMatrix= t.getMatrix();
    if (t.mHasClipRect) {
        setClipRect(t.getClipRect());
    } else {
        mHasClipRect = false;
        mClipRect.setEmpty();
    }
    mTransformationType = t.getTransformationType();
}

void Transformation::compose(const Transformation& t) {
    Matrix tm = t.getMatrix();
    mAlpha *= t.getAlpha();
    mMatrix.multiply(mMatrix,tm);//preConcat(t.getMatrix());
    if (t.mHasClipRect) {
        Rect bounds = t.getClipRect();
        if (mHasClipRect) {
            setClipRect(mClipRect.left + bounds.left, mClipRect.top + bounds.top,
                    mClipRect.width + bounds.width, mClipRect.height + bounds.height);
        } else {
            setClipRect(bounds);
        }
    }
}

void Transformation::postCompose(const Transformation& t) {
    Matrix tm = t.getMatrix();
    mAlpha *= t.getAlpha();
    mMatrix.multiply(mMatrix,tm);//postConcat(t.getMatrix());
    if (t.mHasClipRect) {
        Rect bounds = t.getClipRect();
        if (mHasClipRect) {
            setClipRect(mClipRect.left + bounds.left, mClipRect.top + bounds.top,
                    mClipRect.width + bounds.width, mClipRect.height + bounds.height);
        } else {
            setClipRect(bounds);
        }
    }
}

Matrix& Transformation::getMatrix(){
    return mMatrix;
}

const Matrix& Transformation::getMatrix()const{
    return mMatrix;
}

void Transformation::setAlpha(float alpha) {
    mAlpha = alpha;
}

float Transformation::getAlpha()const {
    return mAlpha;
}

void Transformation::setClipRect(const Rect& r) {
    setClipRect(r.left, r.top, r.width, r.height);
}

void Transformation::setClipRect(int l, int t, int w, int h) {
    mClipRect.set(l, t, w, h);
    mHasClipRect = true;
}

Rect Transformation::getClipRect()const{
    return mClipRect;
}

bool Transformation::hasClipRect()const {
    return mHasClipRect;
}

void Transformation::setInsets(int left, int top, int right, int bottom) {
    mInsets = Insets::of(left, top, right, bottom);
}

const Insets& Transformation::getInsets()const{
    return mInsets;
}
}

namespace cdroid{

// Java Float.toString: shortest representation that round-trips (enough to
// append %g-style output for the CTS smoke asserts).
static void appendFloat(std::string& out, float v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%g", (double) v);
    out += buf;
}

// android-36 Matrix.toShortString: three rows "[a, b, c]" including the
// affine perspective row (0, 0, 1 for cairo matrices), values order
// getValues() = [xx xy x0][yx yy y0][p0 p1 p2].
static void appendMatrixShort(std::string& out, const Cairo::Matrix& m) {
    const float v[9] = { (float) m.xx, (float) m.xy, (float) m.x0,
                         (float) m.yx, (float) m.yy, (float) m.y0,
                         0.f, 0.f, 1.f };
    for (int row = 0; row < 3; row++) {
        out += '[';
        appendFloat(out, v[row * 3]);
        out += ", ";
        appendFloat(out, v[row * 3 + 1]);
        out += ", ";
        appendFloat(out, v[row * 3 + 2]);
        out += ']';
    }
}

std::string Transformation::toString() const {
    // android-36:242-247 — "Transformation" + toShortString.
    std::string out = "Transformation";
    out += toShortString();
    return out;
}

std::string Transformation::toShortString() const {
    // android-36:261-264 — "{alpha=<a> matrix=<matrix.toShortString()>}".
    std::string out = "{alpha=";
    appendFloat(out, mAlpha);
    out += " matrix=";
    appendMatrixShort(out, mMatrix);
    out += '}';
    return out;
}

}/*endof namespace cdroid*/

