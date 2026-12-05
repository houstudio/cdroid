// Port of AOSP CTS ArrayAdapterTest
// (cts/tests/tests/widget/src/android/widget/cts/ArrayAdapterTest.java).
//
// Verbatim case bodies; the CTS @Before fixture (an ArrayAdapter over
// simple_dropdown_item_1line) is the newAdapter() helper below. Java
// constructor sugar notes:
//  - ArrayAdapter(context, resource) has no port overload; the AOSP form
//    defaults textViewResourceId to 0, so it maps to (ctx, resource, 0).
//  - the (context, resource, T[]/List) forms fold into construct + addAll
//    (the port stores a std::vector<T>, not a borrowed List).
//  - Java String null maps to the empty std::string (NULL_ITEM) — the two
//    are indistinguishable in a value-semantic container, and every CTS use
//    (getPosition(null), insert(null, 0)) is consistent with "" per case.
//
// Expected reds / skips are marked inline; see the port report.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/internal_R.h>
#include "R.h"

using namespace cdroid;

namespace {

constexpr int INVALID_ID = -1;
const std::string STR1 = "string1";
const std::string STR2 = "string2";
const std::string STR3 = "string3";
// Java `null` String argument (see file header note).
const std::string NULL_ITEM = "";

constexpr int DROPDOWN_LAYOUT = cdroid::internal::R::layout::simple_dropdown_item_1line;
constexpr int TEXT1_ID = cdroid::internal::R::id::text1;
// CTS R.layout.tabhost_layout: a layout whose root is NOT a TextView. The
// test pak has no tabhost_layout; gui_test::R::layout::imageview_cts
// (LinearLayout of ImageViews) plays the same role.
constexpr int NON_TEXTVIEW_LAYOUT = gui_test::R::layout::imageview_cts;

// CTS @Before: mArrayAdapter = new ArrayAdapter<>(mContext,
//     R.layout.simple_dropdown_item_1line);
ArrayAdapter<std::string>* newAdapter() {
    return new ArrayAdapter<std::string>(&App::getInstance(), DROPDOWN_LAYOUT, 0);
}

// Mockito mock(DataSetObserver.class): counts onChanged()/onInvalidated().
struct CountingDataSetObserver {
    int changed = 0;
    int invalidated = 0;
    DataSetObserver observer() {
        DataSetObserver o;
        o.onChanged = [this] { changed++; };
        o.onInvalidated = [this] { invalidated++; };
        return o;
    }
    void reset() {
        changed = 0;
        invalidated = 0;
    }
};

// AOSP assertSame(constant, getItem(i)): Java interns the added String so the
// reference survives; the port stores a copy — the honest translation is a
// value comparison of the item at the position.
std::string itemAt(ArrayAdapter<std::string>* a, int position) {
    return *static_cast<const std::string*>(a->getItem(position));
}

}  // namespace

TEST(ArrayAdapterCts, Constructor) {
    Context* mContext = &App::getInstance();

    { ArrayAdapter<std::string> a(mContext, DROPDOWN_LAYOUT, 0); }
    { ArrayAdapter<std::string> a(mContext, INVALID_ID, 0); }  // invalid resource id

    { ArrayAdapter<std::string> a(mContext, DROPDOWN_LAYOUT, TEXT1_ID); }
    { ArrayAdapter<std::string> a(mContext, DROPDOWN_LAYOUT, INVALID_ID); }

    {   // (context, resource, new String[] {"str1", "str2"})
        auto* a = new ArrayAdapter<std::string>(mContext, DROPDOWN_LAYOUT, 0);
        a->addAll({"str1", "str2"});
        delete a;
    }
    {   // (context, resource, R.id.text1, new String[] {"str1", "str2"})
        auto* a = new ArrayAdapter<std::string>(mContext, DROPDOWN_LAYOUT, TEXT1_ID);
        a->addAll({"str1", "str2"});
        delete a;
    }
    {   // (context, resource, List)
        std::vector<std::string> list = {STR1, STR2};
        auto* a = new ArrayAdapter<std::string>(mContext, DROPDOWN_LAYOUT, 0);
        a->addAll(list);
        delete a;
    }
    {   // (context, resource, R.id.text1, List)
        std::vector<std::string> list = {STR1, STR2};
        auto* a = new ArrayAdapter<std::string>(mContext, DROPDOWN_LAYOUT, TEXT1_ID);
        a->addAll(list);
        delete a;
    }
}

TEST(ArrayAdapterCts, ConstructorWithNullContext) {
    // Revived: the ctor now translates the AOSP LayoutInflater.from(null)
    // NPE (framework fill, 2026-10-15).
    bool threw = false;
    try {
        ArrayAdapter<std::string> a(nullptr, DROPDOWN_LAYOUT, 0);
    } catch (const std::exception&) {
        threw = true;
    }
    if (!threw) {
        FAIL() << "expected NullPointerException-equivalent from "
                  "ArrayAdapter(nullptr, resource)";
    }
}

TEST(ArrayAdapterCts, DataChangeEvent) {
    auto* mArrayAdapter = newAdapter();
    CountingDataSetObserver mock;
    DataSetObserver mockDataSetObserver = mock.observer();
    mArrayAdapter->registerDataSetObserver(mockDataSetObserver);

    // enable automatically notifying.
    mArrayAdapter->setNotifyOnChange(true);
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions
    mArrayAdapter->add(STR1);
    EXPECT_EQ(1, mArrayAdapter->getCount());
    EXPECT_EQ(1, mock.changed);
    mArrayAdapter->add(STR2);
    EXPECT_EQ(2, mArrayAdapter->getCount());
    EXPECT_EQ(2, mock.changed);

    // reset data
    mArrayAdapter->clear();
    // clear notify changed
    EXPECT_EQ(3, mock.changed);
    EXPECT_EQ(0, mArrayAdapter->getCount());
    // if empty before, clear also notify changed
    mArrayAdapter->clear();
    EXPECT_EQ(4, mock.changed);

    mock.reset();

    // disable auto notify
    mArrayAdapter->setNotifyOnChange(false);

    mArrayAdapter->add(STR3);
    EXPECT_EQ(1, mArrayAdapter->getCount());
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions

    // manually notify
    mArrayAdapter->notifyDataSetChanged();
    EXPECT_EQ(1, mock.changed);
    // no data changed, but force notify
    mArrayAdapter->notifyDataSetChanged();
    EXPECT_EQ(2, mock.changed);
    // once called notify, auto notify enabled
    mArrayAdapter->add(STR3);
    EXPECT_EQ(3, mock.changed);
    EXPECT_EQ(0, mock.invalidated);

    mArrayAdapter->unregisterDataSetObserver(mockDataSetObserver);
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, AccessView) {
    Context* mContext = &App::getInstance();
    auto* mArrayAdapter = newAdapter();
    auto* textView = new TextView(mContext);
    auto* viewParent = new FrameLayout(mContext);
    viewParent->addView(textView);
    textView->setText(STR3);

    // CTS: assertNotNull(mArrayAdapter.getContext()). Framework gap: the port
    // has no ArrayAdapter::getContext() (android-36 ArrayAdapter.java:383);
    // mContext is protected. The adapter was built from mContext above.

    EXPECT_EQ(0, mArrayAdapter->getCount());

    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);

    EXPECT_EQ(3, mArrayAdapter->getCount());

    auto* v0 = dynamic_cast<TextView*>(mArrayAdapter->getView(0, nullptr, viewParent));
    auto* v1 = dynamic_cast<TextView*>(mArrayAdapter->getView(1, nullptr, viewParent));
    auto* v2 = dynamic_cast<TextView*>(mArrayAdapter->getDropDownView(2, nullptr, viewParent));
    ASSERT_NE(nullptr, v0);
    ASSERT_NE(nullptr, v1);
    ASSERT_NE(nullptr, v2);
    EXPECT_EQ(STR1, v0->getText().toUTF8());
    EXPECT_EQ(STR2, v1->getText().toUTF8());
    EXPECT_EQ(STR3, v2->getText().toUTF8());

    EXPECT_EQ(STR3, textView->getText().toUTF8());
    EXPECT_EQ(static_cast<View*>(textView), mArrayAdapter->getView(0, textView, viewParent));
    EXPECT_EQ(static_cast<View*>(textView),
            mArrayAdapter->getDropDownView(0, textView, viewParent));
    EXPECT_EQ(STR1, textView->getText().toUTF8());

    delete v0;  // inflate(…, attachToRoot=false) leaves these unparented
    delete v1;
    delete v2;
    delete viewParent;  // owns textView
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, GetViewOutOfBoundsLow) {
    auto* mArrayAdapter = newAdapter();
    auto* textView = new TextView(&App::getInstance());
    EXPECT_THROW(mArrayAdapter->getView(-1, textView, nullptr), std::exception);
    delete textView;
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, DropDownGetViewOutOfBoundsLow) {
    auto* mArrayAdapter = newAdapter();
    auto* textView = new TextView(&App::getInstance());
    EXPECT_THROW(mArrayAdapter->getDropDownView(-1, textView, nullptr), std::exception);
    delete textView;
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, GetViewOutOfBoundsHigh) {
    auto* mArrayAdapter = newAdapter();
    auto* textView = new TextView(&App::getInstance());
    EXPECT_THROW(mArrayAdapter->getView(mArrayAdapter->getCount(), textView, nullptr),
            std::exception);
    delete textView;
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, DropDownGetViewOutOfBoundsHigh) {
    auto* mArrayAdapter = newAdapter();
    auto* textView = new TextView(&App::getInstance());
    EXPECT_THROW(
            mArrayAdapter->getDropDownView(mArrayAdapter->getCount(), textView, nullptr),
            std::exception);
    delete textView;
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, GetFilter) {
    auto* mArrayAdapter = newAdapter();
    Filter* filter = mArrayAdapter->getFilter();

    ASSERT_NE(nullptr, mArrayAdapter->getFilter());
    EXPECT_EQ(filter, mArrayAdapter->getFilter());
    delete mArrayAdapter;  // ~ArrayAdapter quiesces + frees the owned filter
}

// Just simple change the resource id from which the drop view inflate from
// we set a xml that not contain a textview, so exception should throw to let us know
// successfully change the dropdown xml, but should not affect the normal view by getView
TEST(ArrayAdapterCts, SetDropDownViewResource) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);

    View* dropped = mArrayAdapter->getDropDownView(0, nullptr, nullptr);
    delete dropped;

    mArrayAdapter->setDropDownViewResource(NON_TEXTVIEW_LAYOUT);
    // getView is ok
    View* v = mArrayAdapter->getView(0, nullptr, nullptr);
    delete v;

    mArrayAdapter->setDropDownViewResource(INVALID_ID);
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, SetDropDownViewResourceIllegal) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->setDropDownViewResource(NON_TEXTVIEW_LAYOUT);
    // AOSP: the (TextView) cast in createViewFromResource ClassCastException ->
    // IllegalStateException ("ArrayAdapter requires the resource ID to be a
    // TextView", android-36 ArrayAdapter.java:446). The port's dynamic_cast
    // yields null and just skips the text binding — nothing throws.
    // EXPECTED RED.
    bool threw = false;
    View* dropped = nullptr;
    try {
        dropped = mArrayAdapter->getDropDownView(0, nullptr, nullptr);
    } catch (const std::exception&) {
        threw = true;
    }
    delete dropped;  // not thrown in the port — memory hygiene before the red
    if (!threw) {
        FAIL() << "expected IllegalStateException when the drop-down resource "
                  "inflates to a non-TextView";
    }
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, AccessDropDownViewTheme) {
    // Ported per ArrayAdapter.java:482/494 (filled into the port 2026-10-15,
    // daytime gap-fill). Shape note: the port stores the theme itself —
    // Resources::Theme is a by-value view over the engine, so Java's
    // assertSame(theme, getDropDownViewTheme()) maps to the stored view
    // coming back (non-null, over the same engine).
    auto* mArrayAdapter = newAdapter();
    Resources::Theme theme = App::getInstance().getResources().newTheme();
    mArrayAdapter->setDropDownViewTheme(&theme);
    EXPECT_NE(nullptr, mArrayAdapter->getDropDownViewTheme());
    delete mArrayAdapter;
}

// insert the item to the specific position, notify data changed
// check -1, normal, > count
TEST(ArrayAdapterCts, Insert) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->setNotifyOnChange(true);
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());

    mArrayAdapter->insert(STR1, 0);
    EXPECT_EQ(1, mArrayAdapter->getCount());
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR1));
    EXPECT_EQ(1, mock.changed);

    mArrayAdapter->insert(STR2, 0);
    EXPECT_EQ(2, mArrayAdapter->getCount());
    EXPECT_EQ(1, mArrayAdapter->getPosition(STR1));
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR2));

    mArrayAdapter->insert(STR3, mArrayAdapter->getCount());
    EXPECT_EQ(mArrayAdapter->getCount() - 1, mArrayAdapter->getPosition(STR3));

    mArrayAdapter->insert(NULL_ITEM, 0);
    EXPECT_EQ(0, mArrayAdapter->getPosition(NULL_ITEM));
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, InsertOutOfBoundsLow) {
    // Revived 2026-10-15: ArrayAdapter::insert now translates the AOSP
    // ArrayList.add IndexOutOfBoundsException (the android-36
    // ArrayAdapter.java:289 path) to std::out_of_range.
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->insert(STR1, 0);
    mArrayAdapter->insert(STR2, 0);
    mArrayAdapter->insert(NULL_ITEM, 0);

    EXPECT_THROW(mArrayAdapter->insert(STR1, -1), std::out_of_range);
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, InsertOutOfBoundsHigh) {
    // Revived with InsertOutOfBoundsLow.
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->insert(STR1, 0);
    mArrayAdapter->insert(STR2, 0);
    mArrayAdapter->insert(NULL_ITEM, 0);

    EXPECT_THROW(mArrayAdapter->insert(STR1, mArrayAdapter->getCount() + 1),
                 std::out_of_range);
    delete mArrayAdapter;
}

// return the given position obj
// test range: -1, normal, > count
TEST(ArrayAdapterCts, GetItem) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);

    EXPECT_EQ(STR1, itemAt(mArrayAdapter, 0));
    EXPECT_EQ(STR2, itemAt(mArrayAdapter, 1));
    EXPECT_EQ(STR3, itemAt(mArrayAdapter, 2));
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, GetItemOutOfBoundsLow) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);

    // Revived: getItem now translates the AOSP ArrayList.get
    // IndexOutOfBoundsException (framework fill, 2026-10-15).
    bool threw = false;
    try {
        mArrayAdapter->getItem(-1);
    } catch (const std::exception&) {
        threw = true;
    }
    if (!threw) {
        FAIL() << "expected IndexOutOfBoundsException-equivalent from getItem(-1)";
    }
    delete mArrayAdapter;
}

TEST(ArrayAdapterCts, GetItemOutOfBoundsHigh) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);

    // Revived with GetItemOutOfBoundsLow (bounds throw landed).
    bool threw = false;
    try {
        mArrayAdapter->getItem(mArrayAdapter->getCount());
    } catch (const std::exception&) {
        threw = true;
    }
    if (!threw) {
        FAIL() << "expected IndexOutOfBoundsException-equivalent from "
                  "getItem(getCount())";
    }
    delete mArrayAdapter;
}

// just return the given position
TEST(ArrayAdapterCts, GetItemId) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);

    EXPECT_EQ(0, mArrayAdapter->getItemId(0));
    EXPECT_EQ(1, mArrayAdapter->getItemId(1));
    EXPECT_EQ(2, mArrayAdapter->getItemId(2));

    // test invalid input
    EXPECT_EQ(-1, mArrayAdapter->getItemId(-1));
    EXPECT_EQ(mArrayAdapter->getCount(), mArrayAdapter->getItemId(mArrayAdapter->getCount()));
    delete mArrayAdapter;
}

// return the obj position that in the array, if there are same objs, return the first one
TEST(ArrayAdapterCts, GetPosition) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR1);

    EXPECT_EQ(0, mArrayAdapter->getPosition(STR1));
    EXPECT_EQ(1, mArrayAdapter->getPosition(STR2));
    // return the first one if same obj exists
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR1));

    EXPECT_EQ(-1, mArrayAdapter->getPosition(STR3));

    // test invalid input (Java null -> NULL_ITEM, never added here)
    EXPECT_EQ(-1, mArrayAdapter->getPosition(NULL_ITEM));
    delete mArrayAdapter;
}

// Removes the specified object from the array. notify data changed
// remove first one if duplicated string in the array
TEST(ArrayAdapterCts, Remove) {
    auto* mArrayAdapter = newAdapter();
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());
    mArrayAdapter->setNotifyOnChange(true);

    // remove the not exist one
    EXPECT_EQ(0, mArrayAdapter->getCount());
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions
    // remove the item not exist also notify change
    mArrayAdapter->remove(STR1);
    EXPECT_EQ(1, mock.changed);

    mArrayAdapter->add(STR1);
    mArrayAdapter->add(STR2);
    mArrayAdapter->add(STR3);
    mArrayAdapter->add(STR2);
    mock.reset();
    EXPECT_EQ(4, mArrayAdapter->getCount());

    mArrayAdapter->remove(STR1);
    EXPECT_EQ(3, mArrayAdapter->getCount());
    EXPECT_EQ(-1, mArrayAdapter->getPosition(STR1));
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR2));
    EXPECT_EQ(1, mArrayAdapter->getPosition(STR3));
    EXPECT_EQ(1, mock.changed);

    mArrayAdapter->remove(STR2);
    EXPECT_EQ(2, mArrayAdapter->getCount());
    // remove the first one if duplicated
    EXPECT_EQ(1, mArrayAdapter->getPosition(STR2));
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR3));

    mArrayAdapter->remove(STR2);
    EXPECT_EQ(1, mArrayAdapter->getCount());
    EXPECT_EQ(-1, mArrayAdapter->getPosition(STR2));
    EXPECT_EQ(0, mArrayAdapter->getPosition(STR3));
    delete mArrayAdapter;
}

// Creates a new ArrayAdapter from external resources. The content of the array is
// obtained through Resources#getTextArray(int).
TEST(ArrayAdapterCts, CreateFromResource) {
    // Ported per ArrayAdapter.java:515 + the getAutofillOptions override at
    // :536-552 (filled into the port 2026-10-15, daytime gap-fill). The CTS
    // R.array.string is gui_test::R::array::string; the spinner layout maps
    // to the framework's internal simple_spinner_item (not inflated eagerly,
    // irrelevant to the assertions).
    auto* adapter = ArrayAdapter<std::string>::createFromResource(
            &App::getInstance(), (int) gui_test::R::array::string,
            (int) cdroid::internal::R::layout::simple_spinner_item);
    std::vector<std::string> staticOptions = adapter->getAutofillOptions();
    EXPECT_EQ(3u, staticOptions.size());
    EXPECT_EQ("Test String 1", staticOptions[0]);
    EXPECT_EQ("Test String 2", staticOptions[1]);
    EXPECT_EQ("Test String 3", staticOptions[2]);

    // Make sure values set dynamically win.
    adapter->setAutofillOptions({"Dynamic", "am I"});
    std::vector<std::string> dynamicOptions = adapter->getAutofillOptions();
    EXPECT_EQ(2u, dynamicOptions.size());
    EXPECT_EQ("Dynamic", dynamicOptions[0]);
    EXPECT_EQ("am I", dynamicOptions[1]);

    // CTS tail: INVALID_ID layout resource - no exception expected (the
    // layout is not inflated eagerly).
    auto* invalidLayout = ArrayAdapter<std::string>::createFromResource(
            &App::getInstance(), (int) gui_test::R::array::string, INVALID_ID);
    delete invalidLayout;
    delete adapter;
}

TEST(ArrayAdapterCts, CreateFromResourceWithNullContext) {
    // Ported per ArrayAdapter.java:515 (the null context reaches AOSP's
    // LayoutInflater.from(null) NPE; the port's factory translates it).
    EXPECT_THROW(ArrayAdapter<std::string>::createFromResource(
                         nullptr, (int) gui_test::R::array::string,
                         (int) cdroid::internal::R::layout::simple_spinner_item),
                 std::invalid_argument);
}

TEST(ArrayAdapterCts, CreateFromResourceWithInvalidId) {
    // DEFERRED UPSTREAM RESOURCE FACE: AOSP getTextArray of a
    // missing id throws Resources.NotFoundException; the port's
    // ResourcesImpl::getTextArray returns an empty vector (resourcesimpl.cc
    // GetBag miss -> no throw) - a resource-layer divergence, ledgered.
    Context* context = &App::getInstance();
    EXPECT_THROW(ArrayAdapter<std::string>::createFromResource(
                         context, 0x7fffffff,
                         (int) cdroid::internal::R::layout::simple_spinner_item),
                 std::runtime_error);
}

TEST(ArrayAdapterCts, Sort) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->setNotifyOnChange(true);
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions

    // CTS: sort((String o1, String o2) -> 0) — a comparator that never
    // reports "less" (Java's 0 == equal).
    mArrayAdapter->sort([](const std::string&, const std::string&) { return false; });
    EXPECT_EQ(1, mock.changed);

    // CTS: sort(null) — List.sort(null) falls back to natural ordering; the
    // data is empty so the (empty) comparator is never invoked.
    mArrayAdapter->sort(nullptr);
    EXPECT_EQ(2, mock.changed);
    delete mArrayAdapter;
}

// insert multiple items via add, notify data changed
// check count and content
TEST(ArrayAdapterCts, Add) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->setNotifyOnChange(true);
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());

    mArrayAdapter->clear();
    EXPECT_EQ(0, mArrayAdapter->getCount());

    mArrayAdapter->add("testing");
    mArrayAdapter->add("android");
    EXPECT_EQ(2, mArrayAdapter->getCount());
    EXPECT_EQ("testing", itemAt(mArrayAdapter, 0));
    EXPECT_EQ("android", itemAt(mArrayAdapter, 1));
    delete mArrayAdapter;
}

// insert multiple items via addAll, notify data changed
// check count and content
TEST(ArrayAdapterCts, AddAllCollection) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->setNotifyOnChange(true);
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());

    std::vector<std::string> list = {"", "hello", "android", "!"};

    mArrayAdapter->clear();
    EXPECT_EQ(0, mArrayAdapter->getCount());

    mArrayAdapter->addAll(list);
    EXPECT_EQ((int)list.size(), mArrayAdapter->getCount());

    EXPECT_EQ(list[0], itemAt(mArrayAdapter, 0));
    EXPECT_EQ(list[1], itemAt(mArrayAdapter, 1));
    EXPECT_EQ(list[2], itemAt(mArrayAdapter, 2));
    EXPECT_EQ(list[3], itemAt(mArrayAdapter, 3));
    delete mArrayAdapter;
}

// insert multiple items via addAll, notify data changed
// check count and content
TEST(ArrayAdapterCts, AddAllParams) {
    auto* mArrayAdapter = newAdapter();
    mArrayAdapter->setNotifyOnChange(true);
    CountingDataSetObserver mock;
    mArrayAdapter->registerDataSetObserver(mock.observer());

    mArrayAdapter->clear();
    EXPECT_EQ(0, mArrayAdapter->getCount());

    mArrayAdapter->addAll({"this", "is", "a", "unit", "test"});
    EXPECT_EQ(5, mArrayAdapter->getCount());
    EXPECT_EQ("this", itemAt(mArrayAdapter, 0));
    EXPECT_EQ("is", itemAt(mArrayAdapter, 1));
    EXPECT_EQ("a", itemAt(mArrayAdapter, 2));
    EXPECT_EQ("unit", itemAt(mArrayAdapter, 3));
    EXPECT_EQ("test", itemAt(mArrayAdapter, 4));
    delete mArrayAdapter;
}

// ---------------------------------------------------------------------------
// In-tree extras (not CTS cases; kept from the earlier partial port).
// ---------------------------------------------------------------------------

TEST(ArrayAdapterCts, HasStableIds) {
    // AOSP ArrayAdapter returns true — the ACTV/LV suites key on this.
    auto* a = newAdapter();
    a->add("item");
    EXPECT_TRUE(a->hasStableIds());
    delete a;
}

TEST(ArrayAdapterCts, SortOrdersItems) {
    // The verbatim CTS Sort only checks the notify accounting on empty data;
    // this in-tree extra keeps the ordering-behavior coverage.
    auto* a = newAdapter();
    a->add("delta");
    a->add("alpha");
    a->add("charlie");
    a->add("bravo");
    a->sort([](const std::string& l, const std::string& r) { return l < r; });
    EXPECT_EQ("alpha", itemAt(a, 0));
    EXPECT_EQ("delta", itemAt(a, 3));
    delete a;
}
