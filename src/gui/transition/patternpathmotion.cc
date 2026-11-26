/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * (LGPL 2.1+) — ported from android-36 android.transition.PatternPathMotion.
 *********************************************************************************/
#include <transition/patternpathmotion.h>

#include <cmath>
#include <stdexcept>

#include <core/attributeset.h>
#include <core/context.h>
#include <core/pathmeasure.h>
#include <content/typedarray.h>
#include <drawable/pathparser.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>

#include <porting/cdlog.h>
namespace cdroid {
REGISTER_PATHMOTION(PatternPathMotion, "android.transition.PatternPathMotion");


PatternPathMotion::PatternPathMotion() {
    mPatternPath.lineTo(1, 0);
    mOriginalPatternPath = mPatternPath;
}

PatternPathMotion::PatternPathMotion(Context* context, AttributeSet* attrs)
    : PathMotion(context, attrs) {
    auto a = context->obtainStyledAttributes(attrs, internal::R::styleable::PatternPathMotion);
    const std::string pathData = a->getString(
            internal::R::styleable::PatternPathMotion_patternPathData);
    if (pathData.empty()) {
        throw std::runtime_error("pathData must be supplied for patternPathMotion");
    }
    auto parsed = PathParser::createPathFromPathData(pathData); // shared_ptr<Path>
    if (parsed) {
        setPatternPath(*parsed);
    }
}

PatternPathMotion::PatternPathMotion(const Path& patternPath) {
    setPatternPath(patternPath);
}

void PatternPathMotion::setPatternPath(const Path& patternPath) {
    Cairo::RefPtr<Path> ref(new Path(patternPath));
    PathMeasure pathMeasure(ref, false);
    double length = pathMeasure.getLength();
    double pos[2] = {0, 0};
    pathMeasure.getPosTan(length, pos, nullptr);
    float endX = (float)pos[0];
    float endY = (float)pos[1];
    pathMeasure.getPosTan(0, pos, nullptr);
    float startX = (float)pos[0];
    float startY = (float)pos[1];

    if (startX == endX && startY == endY) {
        throw std::invalid_argument("pattern must not end at the starting point");
    }

    // android: setTranslate(-startX,-startY); postScale(scale,scale);
    // postRotate(-angle) — postConcat is M' = other * M, so the point map is
    // M = R(-angle) * S * T(-start). cairo's in-place ops RIGHT-multiply
    // (m = m * op), so build by applying T first, then S, then R.
    // Target point-map M = R(-angle) * S(1/d) * T(-start); cairo right-multiplies
    // (m = m * op), so the FIRST op applied ends up leftmost: rotate, scale,
    // translate — in that order.
    mTempMatrix = Cairo::identity_matrix();
    float dx = endX - startX;
    float dy = endY - startY;
    float distance = (float)std::hypot(dx, dy);
    float scale = 1 / distance;
    double angle = std::atan2(dy, dx);
    mTempMatrix.rotate(-angle);
    mTempMatrix.scale(scale, scale);
    mTempMatrix.translate(-startX, -startY);
    Path src = patternPath; // const param → mutable copy (Path::transform is non-const)
    // android.graphics.Path#transform(matrix, dst) REPLACES dst; CDROID's Path::transform
    // APPENDS — without the reset, the ctor's straight segment survives every
    // setPatternPath and the emitted motion path carries stale segments.
    mPatternPath.reset();
    src.transform(mTempMatrix, mPatternPath);
    mOriginalPatternPath = patternPath;
}

Path PatternPathMotion::getPath(float startX, float startY, float endX, float endY) {
    double dx = endX - startX;
    double dy = endY - startY;
    float length = (float)std::hypot(dx, dy);
    double angle = std::atan2(dy, dx);

    // android: setScale(length,length); postRotate(angle);
    // postTranslate(startX,startY) — postConcat is M' = other * M, so the
    // point map is M = T(start) * R(angle) * S(length). cairo's in-place ops
    // RIGHT-multiply (m = m * op), so build by applying S first... i.e. apply
    // them in REVERSE: translate, then rotate, then scale. (Cairo::Matrix()
    // default-constructs uninitialized memory — cairomm matrix.h:63.)
    mTempMatrix = Cairo::identity_matrix();
    mTempMatrix.translate(startX, startY);
    mTempMatrix.rotate(angle);
    mTempMatrix.scale(length, length);
    Path path;
    mPatternPath.transform(mTempMatrix, path);
    return path;
}

} // namespace cdroid
