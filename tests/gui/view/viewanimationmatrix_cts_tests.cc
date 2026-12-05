// Port of AOSP CTS ViewAnimationMatrixTest.java (android.view.View animation
// matrix), android-16 CTS tree (r4):
//   tests/tests/view/src/android/view/cts/ViewAnimationMatrixTest.java
//   tests/tests/view/src/android/view/cts/ViewAnimationMatrixActivity.java
//   tests/tests/view/res/layout/view_animationmatrix_layout.xml
// (activity + layout replicated in code below — the harness has no Activities).
//
// CDROID adaptation notes:
//  - android.graphics.Matrix -> Cairo::Matrix. Composition convention
//    (pinned empirically): the VENDORED cairomm operator*(a, b) ==
//    cairo_matrix_multiply(&m, &a, &b) applies a to coordinates BEFORE b
//    (row-vector convention). Member translate/rotate/scale pre-concatenate
//    in application order (they apply before the matrix's existing
//    transform) and are therefore Android *pre*-ops; Android *post*-ops
//    are expressed with operator* (left factor = applied first).
//    Android takes degrees, cairo radians.
//  - Matrix.equals is element-wise (android-36 Matrix.java:299), so the getter
//    case compares the six matrix elements.
//  - waitForDraw uses ViewTreeObserver.registerFrameCommitCallback — not ported
//    (framework gap). The deterministic replacement drains the main looper
//    (pumpUntilIdle) before the offscreen draw.
//  - PixelCopy.request(window, ...) is not ported. captureView is replaced by
//    drawing the root into a fresh ARGB32 surface (the harness-canonical
//    offscreen draw) and scanning the CTS's captured region: the top-left
//    view.w x view.h rect of the root (the CTS srcRect sits at the root's
//    window location, sized to the view).
//
// Draw composition order (resolved): hwui applies the render-node transform
// as translate(left, top) -> concat(animationMatrix) -> concat(propertyMatrix)
// (RenderNodeDrawable.cpp, Android-12 tree), so a local point maps
// device = T . A . P(p); view.cc applies the animation-matrix block before
// the property block, which cairo (later transform applies first to user
// coordinates) lands on exactly that order. The historical red of
// testAnimationMatrixAppliedDuringDrawing was NOT a framework divergence:
// the stage's matrix helpers assumed the opposite operator* convention, so
// the "undo rotation" animation matrix was actually built as a rotation
// about the negated pivot plus a pre-translate, and the view never reached
// the top-left corner.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/framelayout.h>
#include <drawable/colordrawable.h>
#include <core/canvas.h>
#include <cairomm/matrix.h>
#include <cmath>
#include <ios>

using namespace cdroid;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Matrix.setRotate(degrees, px, py): rotation about a point ==
// p -> R(p - pivot) + pivot. The vendored cairomm operator*(a, b) maps to
// cairo_matrix_multiply(&m, &a, &b), whose product applies a to coordinates
// BEFORE b (row-vector convention - pinned empirically: T(p)*R*T(-p) with
// p=(15,15), R(-45deg) yielded the rotation about (-15,-15), x0=+6.21).
// So write the factors in application order, left to right:
// T(-pivot) then R then T(pivot).
Cairo::Matrix androidSetRotateAboutPoint(float degrees, float px, float py) {
    const double rad = degrees * kPi / 180.0;
    return Cairo::translation_matrix(-px, -py)
         * Cairo::rotation_matrix(rad)
         * Cairo::translation_matrix(px, py);
}

// Matrix.postTranslate(dx, dy): translation applied in OUTPUT space, i.e.
// after m. Vendored operator* applies the left factor first, so m goes left.
Cairo::Matrix androidPostTranslate(const Cairo::Matrix& m, float dx, float dy) {
    return m * Cairo::translation_matrix(dx, dy);
}

// android.graphics.Matrix.equals(Object) is element-wise (Matrix.java:299,
// nEquals); the port compares the six affine elements.
void expectMatricesEqual(const Cairo::Matrix& expected, const Cairo::Matrix& actual) {
    EXPECT_FLOAT_EQ(static_cast<float>(expected.xx), static_cast<float>(actual.xx));
    EXPECT_FLOAT_EQ(static_cast<float>(expected.yx), static_cast<float>(actual.yx));
    EXPECT_FLOAT_EQ(static_cast<float>(expected.xy), static_cast<float>(actual.xy));
    EXPECT_FLOAT_EQ(static_cast<float>(expected.yy), static_cast<float>(actual.yy));
    EXPECT_FLOAT_EQ(static_cast<float>(expected.x0), static_cast<float>(actual.x0));
    EXPECT_FLOAT_EQ(static_cast<float>(expected.y0), static_cast<float>(actual.y0));
}

// ViewAnimationMatrixActivity + view_animationmatrix_layout.xml, built in code:
// FrameLayout root (white, fills the window) > View 30x30, leftMargin 100,
// rotation 45, black background. The layout's dp units are taken as px at the
// harness density (the assertions are scale-free).
struct AnimationMatrixStage {
    FrameLayout* root = nullptr;
    View* view = nullptr;
    static constexpr int SIZE = 240; // root measures/lays out to this square

    void build(Context* ctx) {
        root = new FrameLayout(ctx);
        root->setBackground(new ColorDrawable(Color::WHITE));

        view = new View(ctx);
        auto* lp = new FrameLayout::LayoutParams(30, 30);
        lp->leftMargin = 100;
        view->setRotation(45);
        view->setBackground(new ColorDrawable(Color::BLACK));
        root->addView(view, lp);

        root->measure(View::MeasureSpec::makeMeasureSpec(SIZE, View::MeasureSpec::EXACTLY),
                      View::MeasureSpec::makeMeasureSpec(SIZE, View::MeasureSpec::EXACTLY));
        root->layout(0, 0, SIZE, SIZE);
    }
};

// The CTS moveToTopLeftCorner: undo the view's rotation about the layout
// center, then cancel the left margin.
Cairo::Matrix moveToTopLeftCorner(View* view) {
    auto* lp = static_cast<ViewGroup::MarginLayoutParams*>(view->getLayoutParams());
    Cairo::Matrix matrix = androidSetRotateAboutPoint(-view->getRotation(),
            lp->width / 2.f, lp->height / 2.f);
    matrix = androidPostTranslate(matrix, static_cast<float>(-lp->leftMargin), 0.f);
    return matrix;
}

// PixelCopy replacement: draw the root into a fresh ARGB32 surface.
Cairo::RefPtr<Cairo::ImageSurface> captureRoot(FrameLayout* root) {
    auto bitmap = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
                                              AnimationMatrixStage::SIZE,
                                              AnimationMatrixStage::SIZE);
    Canvas canvas(bitmap);
    root->draw(canvas);
    bitmap->flush();
    return bitmap;
}

// assertAllPixelsAre(color, bitmap), scanning the CTS's captured region minus
// the 2px antialiasing border: the top-left view.w x view.h rect of the root
// capture. Failures aggregate into one expectation with a sample coordinate.
void assertAllPixelsAre(uint32_t color, const Cairo::RefPtr<Cairo::ImageSurface>& bitmap,
                        int width, int height) {
    bitmap->flush();
    const uint32_t* data = reinterpret_cast<const uint32_t*>(bitmap->get_data());
    const int strideWords = bitmap->get_stride() / 4;
    int bad = 0;
    int firstBadX = -1, firstBadY = -1;
    uint32_t firstBadPixel = 0;
    for (int j = 2; j < height - 2; j++) {
        for (int i = 2; i < width - 2; i++) {
            const uint32_t pixel = data[j * strideWords + i];
            if (pixel != color) {
                if (bad == 0) { firstBadX = i; firstBadY = j; firstBadPixel = pixel; }
                bad++;
            }
        }
    }
    EXPECT_EQ(0, bad) << "expected 0x" << std::hex << color << " everywhere; " << std::dec
                      << bad << " mismatching pixels, first at (" << firstBadX << ","
                      << firstBadY << ") = 0x" << std::hex << firstBadPixel;
}

} // namespace

class ViewAnimationMatrixCts : public testing::Test {
protected:
    void TearDown() override {
        // The root owns (and cascades to) its child and both backgrounds.
        delete mStage.root;
        mStage.root = nullptr;
        mStage.view = nullptr;
    }

    AnimationMatrixStage mStage;
};

TEST_F(ViewAnimationMatrixCts, testAnimationMatrixGetter) {
    View view(&App::getInstance());
    Cairo::Matrix matrix = Cairo::translation_matrix(34, 65); // matrix.setTranslate(34, 65);
    matrix = Cairo::rotation_matrix(45.f * kPi / 180.f);      // matrix.setRotate(45); (set* replaces)
    view.setAnimationMatrix(&matrix);

    expectMatricesEqual(matrix, view.getAnimationMatrix());
}

TEST_F(ViewAnimationMatrixCts, testAnimationMatrixAppliedDuringDrawing) {
    mStage.build(&App::getInstance());
    // view has some offset and rotation originally; now it should be in the
    // top left corner of the parent.
    Cairo::Matrix matrix = moveToTopLeftCorner(mStage.view);
    mStage.view->setAnimationMatrix(&matrix);

    pumpUntilIdle();
    auto bitmap = captureRoot(mStage.root);
    assertAllPixelsAre(0xFF000000 /* Color.BLACK */, bitmap,
                       mStage.view->getWidth(), mStage.view->getHeight());
}

TEST_F(ViewAnimationMatrixCts, testAnimationMatrixClearedWithPassingNull) {
    mStage.build(&App::getInstance());

    Cairo::Matrix matrix = moveToTopLeftCorner(mStage.view);
    mStage.view->setAnimationMatrix(&matrix);
    mStage.view->setAnimationMatrix(nullptr);

    pumpUntilIdle();
    auto bitmap = captureRoot(mStage.root);
    // view should again be drawn with the original offset, so our target rect
    // is empty (all background).
    assertAllPixelsAre(0xFFFFFFFF /* Color.WHITE */, bitmap,
                       mStage.view->getWidth(), mStage.view->getHeight());
}
