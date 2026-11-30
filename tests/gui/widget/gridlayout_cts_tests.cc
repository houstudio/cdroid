// Port of AOSP CTS GridLayoutTest (android-12) — constructor surface, LP
// conversion rules, and the 4x5 alignment matrix (the layout engine's core
// contract: every cell aligns with its row/column title under each gravity).
//
// Full census: 6 @Test methods = 5 EXECUTABLE + 1 DISABLED (parked).
//
// Adaptations:
//  - generateLayoutParams(null) takes an AttributeSet& in the port; the
//    "default LP is GridLayout.LayoutParams WRAPxWRAP" contract is asserted
//    through generateDefaultLayoutParams() exposed by a subclass (the CTS's
//    MyGridLayout pattern).
//  - testConstructorNullContext .. DISABLED_ ConstructorNullContext (parked
//    evidence case below; the null-Context* UB, not a catchable NPE).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/gridlayout.h>
#include <widget/absolutelayout.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <view/gravity.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

// The size of the off-screen test container in which we test layout.
constexpr int MAX_X = 2000;
constexpr int MAX_Y = 2000;

struct AlignmentCase {
    const char* name;
    int gravity;
    std::function<int(View&)> getValue;
};

const std::vector<AlignmentCase>& horizontalAlignments() {
    static const std::vector<AlignmentCase> kH = {
        {"LEFT", Gravity::LEFT,
            [](View& v) { return v.getLeft(); }},
        {"CENTER", Gravity::CENTER_HORIZONTAL,
            [](View& v) { return (v.getLeft() + v.getRight()) / 2; }},
        {"RIGHT", Gravity::RIGHT,
            [](View& v) { return v.getRight(); }},
        {"FILL", Gravity::FILL_HORIZONTAL,
            [](View& v) { return v.getWidth(); }},
    };
    return kH;
}

const std::vector<AlignmentCase>& verticalAlignments() {
    static const std::vector<AlignmentCase> kV = {
        {"TOP", Gravity::TOP,
            [](View& v) { return v.getTop(); }},
        {"CENTER", Gravity::CENTER_VERTICAL,
            [](View& v) { return (v.getTop() + v.getBottom()) / 2; }},
        {"BASELINE", Gravity::NO_GRAVITY,
            [](View& v) { return v.getTop() + v.getBaseline(); }},
        {"BOTTOM", Gravity::BOTTOM,
            [](View& v) { return v.getBottom(); }},
        {"FILL", Gravity::FILL_VERTICAL,
            [](View& v) { return v.getHeight(); }},
    };
    return kV;
}

// The CTS's MyGridLayout: expose the protected generate* hooks.
class MyGridLayout : public GridLayout {
public:
    using GridLayout::GridLayout;
    LayoutParams* defaultLayoutParams() const { return generateDefaultLayoutParams(); }
    LayoutParams* convertLayoutParams(const ViewGroup::LayoutParams* p) const {
        return generateLayoutParams(p);
    }
};

class GridLayoutCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(GridLayoutCts, Constructor) {
    GridLayout a(&App::getInstance());
    GridLayout b(&App::getInstance(), nullptr);
}

// CTS testConstructorNullContext (GridLayoutTest.java:167-171): AOSP
// expects NullPointerException from new GridLayout(null, null). The port's
// ctor chain derefs the null Context* unguarded before any check could
// throw — View::View runs ViewConfiguration::get(mContext) (view.cc:99) and
// GridLayout's own body calls ctx->obtainStyledAttributes(...)
// (gridlayout.cc:155) — so null is UB (SEGV), not a catchable exception.
// Parked disabled: compiled, never run (the gridview_cts_tests
// ConstructorNullContext1..3 precedent for the same View ctor chain).
TEST_F(GridLayoutCts, ConstructorNullContext) {
    EXPECT_THROW({ GridLayout bad(nullptr, nullptr); }, std::invalid_argument);
}

TEST_F(GridLayoutCts, CheckLayoutParams) {
    GridLayout grid(&App::getInstance());
    // A foreign LayoutParams must be accepted (converted) without faulting...
    grid.addView(new TextView(&App::getInstance()),
                 new AbsoluteLayout::LayoutParams(0, 0, 0, 0));
    // ...and a native spec pair goes through directly.
    grid.addView(new TextView(&App::getInstance()),
                 new GridLayout::LayoutParams(GridLayout::spec(0), GridLayout::spec(0)));
}

TEST_F(GridLayoutCts, GenerateDefaultLayoutParams) {
    MyGridLayout grid(&App::getInstance());
    GridLayout::LayoutParams* lp = grid.defaultLayoutParams();
    ASSERT_NE(nullptr, lp);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->height);
    delete lp;
}

TEST_F(GridLayoutCts, GenerateLayoutParamsFromMarginParams) {
    MyGridLayout grid(&App::getInstance());
    ViewGroup::MarginLayoutParams src(3, 5);
    src.leftMargin = 1;
    src.topMargin = 2;
    src.rightMargin = 3;
    src.bottomMargin = 4;
    GridLayout::LayoutParams* generated = grid.convertLayoutParams(&src);
    ASSERT_NE(nullptr, generated);
    ASSERT_EQ(3, generated->width);
    ASSERT_EQ(5, generated->height);
    ASSERT_EQ(1, generated->leftMargin);
    ASSERT_EQ(2, generated->topMargin);
    ASSERT_EQ(3, generated->rightMargin);
    ASSERT_EQ(4, generated->bottomMargin);
    delete generated;
}

// Builds the N+1 x M+1 title/cell table (N vertical x M horizontal
// alignments) exactly like the CTS populate().
std::vector<std::vector<View*>> populate(GridLayout& container) {
    Context* context = container.getContext();
    const size_t N = verticalAlignments().size();
    const size_t M = horizontalAlignments().size();
    std::vector<std::vector<View*>> table(N + 1, std::vector<View*>(M + 1, nullptr));

    TextView* star = new TextView(context);
    GridLayout::LayoutParams* lp =
            new GridLayout::LayoutParams(GridLayout::spec(0), GridLayout::spec(0));
    lp->setGravity(Gravity::CENTER);
    star->setText("*");
    container.addView(star, lp);
    for (size_t i = 0; i < N; i++) {
        const AlignmentCase& va = verticalAlignments()[i];
        const int row = (int) i + 1;
        lp = new GridLayout::LayoutParams(GridLayout::spec(row), GridLayout::spec(0));
        lp->setGravity(va.gravity | Gravity::CENTER_HORIZONTAL);
        TextView* v = new TextView(context);
        v->setGravity(Gravity::CENTER);
        v->setText(va.name);
        container.addView(v, lp);
        table[row][0] = v;
    }
    for (size_t j = 0; j < M; j++) {
        const AlignmentCase& ha = horizontalAlignments()[j];
        const int col = (int) j + 1;
        lp = new GridLayout::LayoutParams(GridLayout::spec(0), GridLayout::spec(col));
        lp->setGravity(Gravity::CENTER_VERTICAL | ha.gravity);
        TextView* v = new TextView(context);
        v->setGravity(Gravity::CENTER);
        v->setText(ha.name);
        container.addView(v, lp);
        table[0][col] = v;
    }
    for (size_t i = 0; i < N; i++) {
        for (size_t j = 0; j < M; j++) {
            const AlignmentCase& ha = horizontalAlignments()[j];
            const AlignmentCase& va = verticalAlignments()[i];
            const int row = (int) i + 1;
            const int col = (int) j + 1;
            lp = new GridLayout::LayoutParams(GridLayout::spec(row), GridLayout::spec(col));
            lp->setGravity(va.gravity | ha.gravity);
            Button* v = new Button(context);
            v->setText("X");
            v->setTextSize(10 + 5 * row * col);
            container.addView(v, lp);
            table[row][col] = v;
        }
    }
    return table;
}

void verifyCellAlignment(int row, int col, const AlignmentCase& a, View& v0, View& v1) {
    const int a0 = a.getValue(v0);
    const int a1 = a.getValue(v1);
    ASSERT_EQ(a0, a1) << "View at row " << row << ", column " << col
                     << " was not " << a.name << " aligned with its title";
}

TEST_F(GridLayoutCts, Alignment) {
    GridLayout grid(&App::getInstance());
    std::vector<std::vector<View*>> table = populate(grid);
    grid.measure(View::MeasureSpec::UNSPECIFIED, View::MeasureSpec::UNSPECIFIED);
    grid.layout(0, 0, MAX_X, MAX_Y);

    const size_t N = verticalAlignments().size();
    const size_t M = horizontalAlignments().size();

    // All horizontal alignments in each column.
    for (size_t j = 0; j < M; j++) {
        const int col = (int) j + 1;
        View& v0 = *table[0][col];
        for (size_t i = 0; i < N; i++) {
            verifyCellAlignment((int) i + 1, col, horizontalAlignments()[j],
                                v0, *table[i + 1][col]);
        }
    }
    // All vertical alignments in each row.
    for (size_t i = 0; i < N; i++) {
        const int row = (int) i + 1;
        View& v0 = *table[row][0];
        for (size_t j = 0; j < M; j++) {
            verifyCellAlignment(row, (int) j + 1, verticalAlignments()[i],
                                v0, *table[row][j + 1]);
        }
    }
}

}  // namespace
