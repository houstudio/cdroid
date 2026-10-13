// Port of AOSP CTS ArrayAdapterTest
// (cts/tests/tests/widget/src/android/widget/cts/ArrayAdapterTest.java, android-12).
// Headless: plain adapters, no view attachment needed for the data-face cases.
//
// Not ported: createFromResource family (needs a res array with the exact
// CTS strings), null-context ctor (pointer UB, not NPE), theme-faced
// dropDown view variants (theme wrapper seam).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include "R.h"

using namespace cdroid;

namespace {

ArrayAdapter<std::string>* newAdapter(Context* ctx, int count) {
    auto* a = new ArrayAdapter<std::string>(ctx,
            cdroid::internal::R::layout::simple_list_item_1, 0);
    for (int i = 0; i < count; i++) a->add("item " + std::to_string(i));
    return a;
}

TEST(ArrayAdapterCts, AccessView) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 4);
    //getView at each position returns a distinct-or-recycled view, non-null
    ViewGroup* parent = nullptr;
    View* v0 = a->getView(0, nullptr, parent);
    View* v2 = a->getView(2, nullptr, parent);
    ASSERT_NE(nullptr, v0);
    ASSERT_NE(nullptr, v2);
    delete v0;
    delete v2;
    delete a;
}

TEST(ArrayAdapterCts, GetViewOutOfBounds) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 2);
    ViewGroup* parent = nullptr;
    EXPECT_THROW(a->getView(-1, nullptr, parent), std::exception);
    EXPECT_THROW(a->getView(2, nullptr, parent), std::exception);
    delete a;
}

TEST(ArrayAdapterCts, GetItem) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 3);
    ASSERT_EQ("item 0", *static_cast<std::string*>(a->getItem(0)));
    ASSERT_EQ("item 2", *static_cast<std::string*>(a->getItem(2)));
    delete a;
}

TEST(ArrayAdapterCts, GetItemId) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 3);
    for (int i = 0; i < 3; i++) ASSERT_EQ(i, a->getItemId(i));
    delete a;
}

TEST(ArrayAdapterCts, GetPosition) {
    Context* ctx = &App::getInstance();
    auto* a = new ArrayAdapter<std::string>(ctx,
            cdroid::internal::R::layout::simple_list_item_1, 0);
    a->add("alpha"); a->add("beta"); a->add("gamma");
    ASSERT_EQ(0, a->getPosition("alpha"));
    ASSERT_EQ(2, a->getPosition("gamma"));
    ASSERT_EQ(-1, a->getPosition("delta"));
    delete a;
}

TEST(ArrayAdapterCts, Insert) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 1);
    a->insert("first", 0);
    ASSERT_EQ(0, a->getPosition("first"));
    ASSERT_EQ(2, a->getCount());
    a->insert("middle", 1);
    ASSERT_EQ(1, a->getPosition("middle"));
    ASSERT_EQ(3, a->getCount());
    delete a;
}

TEST(ArrayAdapterCts, Remove) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 3);
    a->remove("item 1");
    ASSERT_EQ(2, a->getCount());
    ASSERT_EQ(-1, a->getPosition("item 1"));
    delete a;
}

TEST(ArrayAdapterCts, AddAndClear) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 0);
    a->add("solo");
    ASSERT_EQ(1, a->getCount());
    a->clear();
    ASSERT_EQ(0, a->getCount());
    delete a;
}

TEST(ArrayAdapterCts, Sort) {
    Context* ctx = &App::getInstance();
    auto* a = new ArrayAdapter<std::string>(ctx,
            cdroid::internal::R::layout::simple_list_item_1, 0);
    a->add("delta"); a->add("alpha"); a->add("charlie"); a->add("bravo");
    a->sort([](const std::string& l, const std::string& r) { return l < r; });
    ASSERT_EQ("alpha", *static_cast<std::string*>(a->getItem(0)));
    ASSERT_EQ("delta", *static_cast<std::string*>(a->getItem(3)));
    delete a;
}

TEST(ArrayAdapterCts, HasStableIds) {
    // AOSP ArrayAdapter returns true — the ACTV/LV suites key on this.
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 1);
    ASSERT_TRUE(a->hasStableIds());
    delete a;
}

TEST(ArrayAdapterCts, DataChangeEvent) {
    Context* ctx = &App::getInstance();
    auto* a = newAdapter(ctx, 1);
    int changes = 0;
    DataSetObserver obs;
    obs.onChanged = [&changes]() { changes++; };
    a->registerDataSetObserver(obs);
    a->add("another");
    ASSERT_GE(changes, 1);
    a->unregisterDataSetObserver(obs);
    delete a;
}

}  // namespace
