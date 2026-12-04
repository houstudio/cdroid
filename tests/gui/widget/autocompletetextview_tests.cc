/* AutoCompleteTextView end-to-end tests (pure logic + popup machinery on the
   shared stage). Exercises the revived Filter worker, ArrayAdapter's
   ArrayFilter, the drop-down show/selection/completion chain, validator and
   teardown — the valgrind leg for the whole new stack (clean process exit,
   so the leak summary is trustworthy). */
#include <gtest/gtest.h>
#include <guienvironment.h>
#include <widget/autocompletetextview.h>
#include <widget/adapter.h>
#include <widget/framelayout.h>   // content() host: the accepted LP type
#include <widget/internal_R.h>
#include <cdlog.h>

using namespace cdroid;

namespace {

const std::vector<std::string> COUNTRIES =
    {"Belgium", "France", "Italy", "Germany", "Spain"};

ArrayAdapter<std::string>* newCountryAdapter(Context* ctx){
    auto* a = new ArrayAdapter<std::string>(ctx, cdroid::internal::R::layout::simple_dropdown_item_1line, 0);
    for (const std::string& c : COUNTRIES) a->add(c);
    return a;
}

class CountryValidator : public AutoCompleteTextView::Validator {
public:
    bool isValid(const std::string& text) const override {
        for (const std::string& c : COUNTRIES) if (c == text) return true;
        return false;
    }
    std::string fixText(const std::string&) const override { return std::string(); }
};

AutoCompleteTextView* addToStage(AutoCompleteTextView* v){
    // The content host is a FrameLayout: a bare ViewGroup::LayoutParams gets
    // copy-converted on add and the caller-owned source is stranded (the
    // 24B definite pair this suite carried). Construct the accepted type.
    GUIEnvironment::content()->addView(v,
        new FrameLayout::LayoutParams(FrameLayout::LayoutParams::MATCH_PARENT,
                                      FrameLayout::LayoutParams::WRAP_CONTENT));
    v->requestFocus();
    pumpFor(30);
    return v;
}

} // namespace

/* threshold clamping (AOSP setThreshold: <=0 becomes 1) */
TEST(ACTV,ThresholdClampsToOne){
    AutoCompleteTextView v(&App::getInstance());
    v.setThreshold(0);   EXPECT_EQ(v.getThreshold(), 1);
    v.setThreshold(-3);  EXPECT_EQ(v.getThreshold(), 1);
    v.setThreshold(2);   EXPECT_EQ(v.getThreshold(), 2);
}

/* enoughToFilter counts CHARACTERS against the threshold */
TEST(ACTV,EnoughToFilterBoundary){
    AutoCompleteTextView v(&App::getInstance());
    v.setThreshold(2);
    v.setText("b");
    EXPECT_FALSE(v.enoughToFilter());
    v.setText("be");
    EXPECT_TRUE(v.enoughToFilter());
    v.setText("\xe4\xbd\xa0");               // one CJK char = 3 UTF-8 bytes
    EXPECT_FALSE(v.enoughToFilter());          // ...but ONE character < 2
}

/* ArrayAdapter is Filterable through the ported ArrayFilter */
TEST(ACTV,AdapterExposesFilter){
    auto* ad = newCountryAdapter(&App::getInstance());
    Filterable* f = dynamic_cast<Filterable*>(ad);
    ASSERT_NE(f, nullptr);
    EXPECT_NE(f->getFilter(), nullptr);
    EXPECT_EQ(ad->getFilter(), f->getFilter());   // lazily created, stable
    delete ad;   // quiesces any in-flight round via ~ArrayAdapter
}

/* typing filters the adapter through the worker thread and restores on empty */
TEST(ACTV,FilterRoundTripOnAdapter){
    auto* ad = newCountryAdapter(&App::getInstance());
    Filter* filter = ad->getFilter();
    std::atomic<int> got{-1};
    filter->filter("be", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() >= 0; }, 2000);
    EXPECT_EQ(got.load(), 1);                 // Belgium
    pumpUntil([&]{ return ad->getCount() == 1; }, 1000);   // publishResults landed
    filter->filter(std::string());            // AOSP null: restore originals
    pumpUntil([&]{ return ad->getCount() == (int)COUNTRIES.size(); }, 2000);
    delete ad;
}

/* the full drop-down chain: text -> popup -> selection -> completion */
TEST(ACTV,DropDownCompletionReplacesText){
    AutoCompleteTextView* v = addToStage(new AutoCompleteTextView(&App::getInstance()));
    v->setThreshold(1);
    auto* ad = newCountryAdapter(&App::getInstance());
    v->setAdapter(ad);
    v->setText("be");                          // watcher -> filter round
    pumpUntil([&]{ return ad->getCount() == 1; }, 2000);
    pumpUntil([&]{ return v->isPopupShowing(); }, 2000);
    v->setListSelection(0);
    v->performCompletion();
    EXPECT_EQ(v->getText().toUTF8(), std::string("Belgium"));
    EXPECT_FALSE(v->isPopupShowing());         // dismissed on completion
    GUIEnvironment::content()->removeAllViews();
}

/* setText(text, false) must not trigger a filter round (mBlockCompletion) */
TEST(ACTV,SetTextWithoutFilterKeepsAdapterWhole){
    auto* ad = newCountryAdapter(&App::getInstance());
    AutoCompleteTextView* v = addToStage(new AutoCompleteTextView(&App::getInstance()));
    v->setThreshold(1);
    v->setAdapter(ad);
    v->setText("zz", false);                   // no match, but no filtering either
    pumpFor(120);
    EXPECT_EQ(ad->getCount(), (int)COUNTRIES.size());
    GUIEnvironment::content()->removeAllViews();
}

/* validator fixes invalid text on demand */
TEST(ACTV,ValidatorFixesInvalidText){
    AutoCompleteTextView v(&App::getInstance());
    CountryValidator validator;
    v.setValidator(&validator);
    EXPECT_EQ(v.getValidator(), &validator);
    v.setText("Nowhere");
    v.performValidation();                      // -> fixText -> ""
    EXPECT_TRUE(v.getText().toUTF8().empty());
    v.setText("Spain");
    v.performValidation();                      // valid: untouched
    EXPECT_EQ(v.getText().toUTF8(), std::string("Spain"));
}

/* detach + destroy while idle-retired and with adapter alive */
TEST(ACTV,DestroyWithAttachedAdapter){
    auto* ad = newCountryAdapter(&App::getInstance());
    {
        AutoCompleteTextView* v = addToStage(new AutoCompleteTextView(&App::getInstance()));
        v->setAdapter(ad);
        v->setAdapter(nullptr);                 // detach path (AOSP setAdapter(null))
        GUIEnvironment::content()->removeAllViews();
    }
    EXPECT_EQ(ad->getCount(), (int)COUNTRIES.size());  // adapter intact
    delete ad;
}
