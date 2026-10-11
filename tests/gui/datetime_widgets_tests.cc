#include <gtest/gtest.h>
#include "./guienvironment.h"   // pumpFor
#include <cdroid.h>
#include <widget/timepicker.h>
#include <widget/datepicker.h>
#include <widget/calendarview.h>
#include <view/layoutinflater.h>
#include <content/dateformatsymbols.h>
#include <core/timezone.h>
#include <core/broadcastreceiver.h>
#include <core/intentfilter.h>
#include <widget/textclock.h>
#include <widget/cdwindow.h>
#include <content/LocaleList.h>
#include <text/inputtype.h>
#include <text/method/keylistener.h>
#include <text/method/digitskeylistener.h>
#include <widget/edittext.h>
#include <core/app.h>
#include "R.h"

// Date/time widget regressions: locale symbol resolution, construction/
// destruction (a dtor double-free once lived in RadialTimePickerView and
// SimpleMonthView), and full-page inflation (a ctor that throws would make
// the picker silently disappear from the inflated tree).
class DATETIME_WIDGETS:public testing::Test{
   public:
    void SetUp(){}
    void TearDown(){}
};

TEST_F(DATETIME_WIDGETS, zh_symbol_resolution){
    // The zh tag family resolves real CLDR data regardless of the runtime env.
    for (const char* tag : {"zh", "zh-CN", "zh-Hans", "zh-Hans-CN"}) {
        const cdroid::Locale loc = cdroid::Locale::forLanguageTag(tag);
        const cdroid::DateFormatSymbols dfs(loc);
        const auto& amPm = dfs.getAmPmStrings();
        ASSERT_EQ(2u, amPm.size()) << tag;
        EXPECT_EQ(u8"上午", amPm[0]) << tag;
        EXPECT_EQ(u8"下午", amPm[1]) << tag;
        ASSERT_GT(dfs.getWeekdays().size(), 1u) << tag;
        EXPECT_EQ(u8"星期日", dfs.getWeekdays()[1]) << tag;
    }
    // Underscore ids are not BCP-47; the parser keeps them out and the
    // English fallback applies (graceful degradation, documented).
    const cdroid::DateFormatSymbols dfsUnderscore(
            cdroid::Locale::forLanguageTag("zh_CN"));
    EXPECT_EQ("AM", dfsUnderscore.getAmPmStrings()[0]);
    EXPECT_EQ("Sunday", dfsUnderscore.getWeekdays()[1]);
}

TEST_F(DATETIME_WIDGETS, configuration_locale_seed_is_stable){
    // An untouched Configuration is lazily seeded from LocaleList::getDefault()
    // (env-derived). The seed must be sticky: it once alternated und/<locale>
    // across getLocales() calls because the deprecated `locale` field was not
    // written along with the list, so the AOSP reconcile cleared it again.
    cdroid::Context* ctx = &cdroid::App::getInstance();
    const std::string first = ctx->getResources().getConfiguration()
            .getLocales().get(0).toLanguageTag();
    ASSERT_FALSE(first.empty());
    ASSERT_NE("und", first);
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(first, ctx->getResources().getConfiguration()
                .getLocales().get(0).toLanguageTag()) << "read #" << i;
    }
}

TEST_F(DATETIME_WIDGETS, construct_and_destroy){
    // Stack construct + destruct each picker host; dtors must not double-free
    // (the accessibility delegate is owned by ~View, not the subclasses).
    cdroid::Context* ctx = &cdroid::App::getInstance();
    const char* names[] = {"TimePicker", "DatePicker", "CalendarView"};
    try { cdroid::TimePicker v(ctx);   SUCCEED(); } catch (const std::exception& e) { ADD_FAILURE() << names[0] << " threw: " << e.what(); }
    try { cdroid::DatePicker v(ctx);   SUCCEED(); } catch (const std::exception& e) { ADD_FAILURE() << names[1] << " threw: " << e.what(); }
    try { cdroid::CalendarView v(ctx); SUCCEED(); } catch (const std::exception& e) { ADD_FAILURE() << names[2] << " threw: " << e.what(); }
}

TEST_F(DATETIME_WIDGETS, inflate_datetime_page){
    cdroid::Context* ctx = &cdroid::App::getInstance();
    try {
        cdroid::View* page = cdroid::LayoutInflater::from(ctx)->inflate(
                gui_test::R::layout::dt_probe, nullptr, false);
        ASSERT_NE(nullptr, page);
        // A ctor that throws makes that picker silently disappear from the
        // tree; a healthy page carries all 5 pickers.
        EXPECT_EQ(5, ((cdroid::ViewGroup*)page)->getChildCount())
            << "some pickers failed to inflate";
        delete page;
    } catch (const std::exception& e) {
        ADD_FAILURE() << "inflate threw: " << e.what();
    }
}

TEST_F(DATETIME_WIDGETS, number_branch_resolves_locale_digits){
    // setInputType's NUMBER branch must honor the IME hint locale (AOSP
    // TextView.java:7964-7982): with an ar hint set first, the resolved
    // DigitsKeyListener accepts the Arabic-Indic digits and — because they
    // go beyond the compat set — overrides the editor type to plain text.
    cdroid::Context* ctx = &cdroid::App::getInstance();
    cdroid::EditText et(ctx);
    et.setImeHintLocales(cdroid::LocaleList::forLanguageTags("ar"));
    et.setInputType(cdroid::InputType::TYPE_CLASS_NUMBER
                    | cdroid::InputType::TYPE_NUMBER_FLAG_SIGNED
                    | cdroid::InputType::TYPE_NUMBER_FLAG_DECIMAL);
    cdroid::KeyListener* listener = et.getKeyListener();
    ASSERT_NE(nullptr, listener);
    auto* digits = dynamic_cast<cdroid::DigitsKeyListener*>(listener);
    ASSERT_NE(nullptr, digits);
    const std::u16string accepted = digits->getAcceptedChars();
    EXPECT_NE(std::u16string::npos, accepted.find(u'٠'))   // U+0660 ar zero
        << "accepted set is still the ASCII compat digits";
    EXPECT_EQ(cdroid::InputType::TYPE_CLASS_TEXT,
              et.getInputType() & cdroid::InputType::TYPE_MASK_CLASS)
        << "advanced input should have overridden the number class";
}

namespace {
// AOSP TextClockTests.RecordingClockEventDelegate shape.
class RecordingDelegate : public cdroid::TextClock::ClockEventDelegate {
public:
    // Counts into caller-owned ints: the delegate dies with the clock (the
    // clock owns its delegate), so the test must not read it after teardown.
    RecordingDelegate(cdroid::Context* ctx, int* reg, int* unreg)
        : cdroid::TextClock::ClockEventDelegate(ctx), registered(reg), unregistered(unreg) {}
    void registerTimeChangeReceiver(cdroid::BroadcastReceiver*, cdroid::Handler*) override {
        (*registered)++;
    }
    void unregisterTimeChangeReceiver(cdroid::BroadcastReceiver*) override {
        (*unregistered)++;
    }
    int* registered;
    int* unregistered;
};
} // namespace

TEST_F(DATETIME_WIDGETS, context_broadcast_delivers_zone_change){
    // Context.sendBroadcast (inline delivery without a scheduler): the
    // intent carries ACTION + EXTRA_TIMEZONE and reaches registered,
    // filter-matching receivers; unregister stops delivery.
    cdroid::Context* ctx = &cdroid::App::getInstance();
    struct ZoneReceiver : public cdroid::BroadcastReceiver {
        std::string* extra = nullptr; int* count = nullptr;
        ZoneReceiver(std::string* e, int* c) : extra(e), count(c) {}
        void onReceive(cdroid::Context*, cdroid::Intent& intent) override {
            (*count)++;
            *extra = intent.getStringExtra(cdroid::Intent::EXTRA_TIMEZONE);
        }
    };
    std::string gotExtra;
    int gotCount = 0;
    const std::string savedZone = cdroid::TimeZone::getDefault()->getID();
    ZoneReceiver receiver(&gotExtra, &gotCount);
    cdroid::IntentFilter filter(cdroid::Intent::ACTION_TIMEZONE_CHANGED);
    ctx->registerReceiver(&receiver, filter);   // no scheduler: inline
    cdroid::TimeZone::setDefault("Asia/Tokyo");
    cdroid::Intent broadcast;
    broadcast.setAction(cdroid::Intent::ACTION_TIMEZONE_CHANGED);
    broadcast.putExtra(cdroid::Intent::EXTRA_TIMEZONE, "Asia/Tokyo");
    ctx->sendBroadcast(broadcast);
    EXPECT_EQ(1, gotCount);
    EXPECT_EQ("Asia/Tokyo", gotExtra);
    ctx->unregisterReceiver(&receiver);
    ctx->sendBroadcast(broadcast);
    EXPECT_EQ(1, gotCount) << "receiver delivered after unregister";
    cdroid::TimeZone::setDefault(savedZone);   // restore the process default
}

namespace {
// Static, not stack: GuiTestListener's post-test window teardown runs the
// clock's unregister through the recording delegate AFTER the test body
// returned — stack ints would be a use-after-scope write.
int gAttachRegistered = 0;
int gAttachUnregistered = 0;
}

TEST_F(DATETIME_WIDGETS, textclock_registers_time_receiver_on_attach){
    cdroid::Context* ctx = &cdroid::App::getInstance();
    gAttachRegistered = 0;
    gAttachUnregistered = 0;
    int& registered = gAttachRegistered;
    int& unregistered = gAttachUnregistered;
    // Heap window, listener-owned teardown (GuiTestListener removes every
    // window after each test — a scoped stack window would die under it).
    // cdroid::Window owns the view tree; the clock owns the injected
    // delegate. No manual deletes.
    auto* w = new cdroid::Window(&cdroid::App::getInstance(), 0, 0, 128, 64,
                                 cdroid::Window::TYPE_APPLICATION);
    auto* clock = new cdroid::TextClock(ctx);
    clock->setClockEventDelegate(
            new RecordingDelegate(ctx, &registered, &unregistered));
    w->addView(clock);
    EXPECT_EQ(1, registered) << "attach must register the time receiver";
    EXPECT_EQ(0, unregistered) << "still attached";
    // In-body teardown: remove + pump the deferred view-tree delete + free
    // the window ourselves — GuiTestListener only removeWindow()s strays
    // without deleting (its long-standing pattern leaks them; we don't).
    cdroid::WindowManager::getInstance().removeWindow(w);
    pumpFor(5);
    delete w;
    EXPECT_EQ(1, unregistered) << "teardown must unregister the receiver";
}
