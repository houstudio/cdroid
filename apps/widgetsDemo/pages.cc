#include <core/app.h>
#include "pages.h"
#include <R.h>
#include <widget/R.h>
#include <core/systemclock.h>
#include <core/handler.h>   // the adapter page's save/restore showcase
#include <text/String.h>
#include <text/html.h>
#include <text/spannablestringbuilder.h>
#include <text/style/characterstyles.h>
#include <text/style/metricaffectingspan.h>
#include <widget/internal_R.h>
#include <widget/ratingbar.h>
#include <widget/chronometer.h>
#include <widget/timepicker.h>
#include <widget/datepicker.h>
#include <widget/textclock.h>
#include <widget/calendarview.h>
#include <widget/spinner.h>
#include <widget/abslistview.h>
#include <widget/listview.h>
#include <widget/gridview.h>
#include <widget/stackview.h>
#include <widget/adapterviewflipper.h>
#include <drawable/gradientdrawable.h>
#include <drawable/colordrawable.h>
#include <widget/edittext.h>
#include <widget/imageview.h>
#include <drawable/vectordrawable.h>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/linearlayoutmanager.h>
#include <widgetEx/recyclerview/itemtouchhelper.h>
#include <widgetEx/constraintlayout/helpers/carousel.h>
#include <widget/numberpicker.h>
#include <widget/framelayout.h>
#include <widgetEx/qrcodeview.h>
#include <widget/achart/chartfactory.h>
#include <widget/achart/model/xymultipleseriesdataset.h>
#include <widget/achart/model/xyseries.h>
#include <widget/achart/renderer/xymultipleseriesrenderer.h>
#include <widget/achart/renderer/xyseriesrenderer.h>
#include <app/alertdialog.h>
#include <widget/toast.h>
#include <memory>
#include <string>
#include <widgetEx/constraintlayout/constraintlayout.h>
#include <widgetEx/constraintlayout/constraintset.h>
#include <widgetEx/constraintlayout/helpers/barrier.h>
#include <widgetEx/constraintlayout/helpers/flow.h>
#include <widgetEx/constraintlayout/helpers/circularflow.h>
#include <animation/valueanimator.h>
#include <animation/animationutils.h>
#include <animation/interpolators.h>
#include <widget/viewflipper.h>
#include <widget/textswitcher.h>
#include <widget/imageswitcher.h>
#include <widget/viewanimator.h>
#include <algorithm>
#include <cmath>
#include <widgetEx/constraintlayout/motion/motionlayout.h>
#include <widgetEx/constraintlayout/core/motion/motionkeyattributes.h>
#include <widgetEx/constraintlayout/core/motion/motionkeyposition.h>

using namespace cdroid;

namespace {
void setResult(TextView* tv, const std::string& msg) {
    if (tv) tv->setText(msg);
}

// Minimal Spinner adapter: one styled TextView row per string. The CLOSED
// row (what the spinner shows) carries the affordance — label (single line,
// end-ellipsized so overflow reads "...") plus a "▼" chevron on the right,
// the classic spinner chrome; the dropdown rows stay plain text.
class StringSpinnerAdapter : public ArrayAdapter<std::string> {
private:
    // Trailing closed-row indicator: dialog-mode spinners advertise the
    // choice list with "...", dropdown-mode with the chevron.
    const bool mDotsIndicator;
public:
    explicit StringSpinnerAdapter(bool dotsIndicator = false)
        : mDotsIndicator(dotsIndicator) {}
private:
    static TextView* styledLabel(Context* ctx) {
        TextView* tv = new TextView(ctx);
        tv->setTextColor(0xFFECEFF2);
        tv->setTextSize(18);
        tv->setGravity(Gravity::CENTER_VERTICAL);
        tv->setSingleLine(true);
        tv->setEllipsize(TextUtils::TruncateAt::END);
        return tv;
    }
public:
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        LinearLayout* row = dynamic_cast<LinearLayout*>(convertView);
        if (row == nullptr) {
            Context* ctx = parent->getContext();
            row = new LinearLayout(ctx);
            row->setOrientation(LinearLayout::HORIZONTAL);
            row->setGravity(Gravity::CENTER_VERTICAL);
            /* Spinner::setUpChild measures the closed row with the row's OWN
             * layout params: wrap_content collapses it to content width and
             * the weight-1 label never stretches (the chevron parks right
             * after the text). Match the spinner box so the label fills and
             * the arrow lands on the right edge. */
            row->setLayoutParams(new ViewGroup::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT,
                    ViewGroup::LayoutParams::MATCH_PARENT));
            TextView* label = styledLabel(ctx);
            label->setPadding(16, 0, 0, 0);
            row->addView(label, new LinearLayout::LayoutParams(
                    0, ViewGroup::LayoutParams::WRAP_CONTENT, 1));
            if (mDotsIndicator) {
                ImageView* dots = new ImageView(ctx);
                dots->setImageDrawable(ctx->getDrawable(
                        widgetsDemo::R::drawable::ic_dots));
                LinearLayout::LayoutParams* dotsLp =
                        new LinearLayout::LayoutParams(16, 4);
                dotsLp->rightMargin = 12;
                dotsLp->gravity = Gravity::CENTER_VERTICAL;
                row->addView(dots, dotsLp);
            } else {
                TextView* arrow = new TextView(ctx);
                arrow->setText("▼");
                arrow->setTextColor(0xFF9AA4B2);
                arrow->setTextSize(12);
                arrow->setGravity(Gravity::CENTER);
                arrow->setPadding(4, 0, 12, 0);
                row->addView(arrow, new LinearLayout::LayoutParams(
                        ViewGroup::LayoutParams::WRAP_CONTENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
            }
        }
        ((TextView*)row->getChildAt(0))->setText(getItemAt(position));
        return row;
    }
    View* getDropDownView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = (TextView*)convertView;
        if (tv == nullptr) {
            tv = styledLabel(parent->getContext());
            tv->setPadding(16, 0, 16, 0);
            tv->setFocusable(false);
        }
        tv->setText(getItemAt(position));
        return tv;
    }
};

// RecyclerView adapter backed by a mutable string list. Each row is a rounded
// card with an accent bar and a label; supports remove/move for ItemTouchHelper.
class DemoListAdapter : public RecyclerView::Adapter {
private:
    std::vector<std::string> mItems;
    static constexpr int kColors[4] = {(int)0xFF4EA1FF, (int)0xFF7C5CFF, (int)0xFF22C1A6, (int)0xFFF5A623};
public:
    class VH : public RecyclerView::ViewHolder {
    public:
        View* bar;
        TextView* label;
        VH(View* row, View* bar, TextView* label)
            : RecyclerView::ViewHolder(row), bar(bar), label(label) {}
    };
    void add(const std::string& s) { mItems.push_back(s); }
    void remove(int idx) {
        if (idx < 0 || idx >= (int)mItems.size()) return;
        mItems.erase(mItems.begin() + idx);
        notifyItemRemoved(idx);
    }
    void move(int from, int to) {
        if (from < 0 || to < 0 || from >= (int)mItems.size() || to >= (int)mItems.size()) return;
        std::swap(mItems[from], mItems[to]);
        notifyItemMoved(from, to);
    }
    int getItemCount() override { return (int)mItems.size(); }
    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup* parent, int viewType) override {
        LinearLayout* row = new LinearLayout(parent->getContext());
        row->setOrientation(LinearLayout::HORIZONTAL);
        row->setLayoutParams(new RecyclerView::LayoutParams(RecyclerView::LayoutParams::MATCH_PARENT, 56));
        row->setGravity(Gravity::CENTER_VERTICAL);
        row->setBackgroundColor(0xFF1E2634);
        row->setPadding(0, 0, 12, 0);
        View* bar = new View(parent->getContext());
        bar->setLayoutParams(new LinearLayout::LayoutParams(6, LinearLayout::LayoutParams::MATCH_PARENT));
        row->addView(bar);
        TextView* label = new TextView(parent->getContext());
        LinearLayout::LayoutParams* lp = new LinearLayout::LayoutParams(0, LinearLayout::LayoutParams::MATCH_PARENT);
        lp->weight = 1;
        lp->setMarginsRelative(14, 0, 0, 0);
        label->setLayoutParams(lp);
        label->setGravity(Gravity::CENTER_VERTICAL);
        label->setTextColor(0xFFECEFF2);
        label->setTextSize(16);
        row->addView(label);
        return new VH(row, bar, label);
    }
    void onBindViewHolder(RecyclerView::ViewHolder& holder, int position) override {
        VH& vh = (VH&)holder;
        vh.bar->setBackgroundColor(kColors[position % 4]);
        vh.label->setText(mItems.at(position));
    }
};
constexpr int DemoListAdapter::kColors[4];

class ListTouchCallback : public ItemTouchHelper::SimpleCallback {
private:
    DemoListAdapter* mAdapter;
public:
    ListTouchCallback(DemoListAdapter* a)
        : ItemTouchHelper::SimpleCallback(ItemTouchHelper::UP | ItemTouchHelper::DOWN,
                                          ItemTouchHelper::LEFT | ItemTouchHelper::RIGHT),
          mAdapter(a) {}
    bool onMove(RecyclerView& rv, RecyclerView::ViewHolder& vh, RecyclerView::ViewHolder& target) override {
        mAdapter->move(vh.getAbsoluteAdapterPosition(), target.getAbsoluteAdapterPosition());
        return true;
    }
    void onSwiped(RecyclerView::ViewHolder& vh, int direction) override {
        mAdapter->remove(vh.getAbsoluteAdapterPosition());
    }
};

// The classic-AdapterView page's ListView rows: one styled TextView per
// string (the pre-RecyclerView ArrayAdapter idiom, like StringSpinnerAdapter).
class ClassicListAdapter : public ArrayAdapter<std::string> {
public:
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = (TextView*)convertView;
        if (tv == nullptr) {
            tv = new TextView(parent->getContext());
            tv->setLayoutParams(new AbsListView::LayoutParams(
                    AbsListView::LayoutParams::MATCH_PARENT, 48));
            tv->setTextColor(0xFFECEFF2);
            tv->setTextSize(16);
            tv->setGravity(Gravity::CENTER_VERTICAL);
            tv->setPadding(28, 0, 28, 0);
        }
        tv->setText(getItemAt(position));
        return tv;
    }
};

// GridView cells: rounded gradient-less GradientDrawable tile per position,
// color cycling the demo palette. setBackground owns the drawable, so the
// recycled cell's previous tile is freed on rebind.
constexpr int kTileColors[4] = {(int)0xFF4EA1FF, (int)0xFF7C5CFF, (int)0xFF22C1A6, (int)0xFFF5A623};
class ClassicGridAdapter : public ArrayAdapter<std::string> {
public:
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = (TextView*)convertView;
        if (tv == nullptr) {
            tv = new TextView(parent->getContext());
            tv->setLayoutParams(new AbsListView::LayoutParams(
                    AbsListView::LayoutParams::MATCH_PARENT, 75));
            tv->setGravity(Gravity::CENTER);
            tv->setTextColor(0xFF10151F);
            tv->setTextSize(20);
        }
        GradientDrawable* tile = new GradientDrawable();
        tile->setCornerRadius(12);
        tile->setColor(kTileColors[position % 4]);
        tv->setBackground(tile);
        tv->setText(getItemAt(position));
        return tv;
    }
};
} // namespace

void setupButtons(View* page) {
    TextView* result = (TextView*)page->findViewById(widgetsDemo::R::id::result_tv);
    Context* ctx = page->getContext();

    Button* btn = (Button*)page->findViewById(widgetsDemo::R::id::btn_default);
    if (btn) btn->setOnClickListener([result, ctx](View&) {
        setResult(result, ctx->getString(widgetsDemo::R::string::fb_primary));
    });

    btn = (Button*)page->findViewById(widgetsDemo::R::id::btn_outline);
    if (btn) btn->setOnClickListener([result, ctx](View&) {
        setResult(result, ctx->getString(widgetsDemo::R::string::fb_outline));
    });

    btn = (Button*)page->findViewById(widgetsDemo::R::id::btn_ripple);
    if (btn) btn->setOnClickListener([result, ctx](View&) {
        setResult(result, ctx->getString(widgetsDemo::R::string::fb_ripple));
    });

    ToggleButton* toggle = (ToggleButton*)page->findViewById(widgetsDemo::R::id::toggle);
    if (toggle) toggle->setOnCheckedChangeListener([result, ctx](CompoundButton&, bool c) {
        setResult(result, ctx->getString(c ? widgetsDemo::R::string::fb_toggle_on
                                           : widgetsDemo::R::string::fb_toggle_off));
    });

    Switch* sw = (Switch*)page->findViewById(widgetsDemo::R::id::switch1);
    if (sw) sw->setOnCheckedChangeListener([result, ctx](CompoundButton&, bool c) {
        setResult(result, ctx->getString(c ? widgetsDemo::R::string::fb_switch_on
                                           : widgetsDemo::R::string::fb_switch_off));
    });

    CheckBox* chk = (CheckBox*)page->findViewById(widgetsDemo::R::id::checkbox);
    if (chk) chk->setOnCheckedChangeListener([result, ctx](CompoundButton&, bool c) {
        setResult(result, ctx->getString(c ? widgetsDemo::R::string::fb_check_on
                                           : widgetsDemo::R::string::fb_check_off));
    });

    RadioGroup* rg = (RadioGroup*)page->findViewById(widgetsDemo::R::id::radiogroup);
    if (rg) rg->setOnCheckedChangeListener([result, ctx](RadioGroup& group, int checkedId) {
        if (checkedId != View::NO_ID) {
            RadioButton* rb = (RadioButton*)group.findViewById(checkedId);
            if (rb) setResult(result, ctx->getString(widgetsDemo::R::string::fb_radio_fmt,
                                                     rb->getText().toUTF8()));
        }
    });

    RatingBar* rating = (RatingBar*)page->findViewById(widgetsDemo::R::id::rating);
    if (rating) rating->setOnRatingBarChangeListener([result, ctx](RatingBar&, float r, bool) {
        setResult(result, ctx->getString(widgetsDemo::R::string::fb_rating_fmt, (int)r));
    });
}

void setupProgress(View* page) {
    ProgressBar* ph = (ProgressBar*)page->findViewById(widgetsDemo::R::id::progress_h);
    if (ph) {
        ph->setMax(100);
        ph->setProgress(40);
        ph->setSecondaryProgress(60);
    }

    SeekBar* sb = (SeekBar*)page->findViewById(widgetsDemo::R::id::seekbar);
    ProgressBar* ring = (ProgressBar*)page->findViewById(widgetsDemo::R::id::ring_determinate);
    if (sb) {
        sb->setMax(100);
        sb->setProgress(40);
        if (ring) ring->setProgress(sb->getProgress());
        SeekBar::OnSeekBarChangeListener l;
        l.onProgressChanged = [ph, ring](SeekBar&, int progress, bool) {
            if (ph) ph->setProgress(progress);
            if (ring) ring->setProgress(progress);
        };
        sb->setOnSeekBarChangeListener(l);
    }

    // Everything on this page is style-driven: the barberpole tiling comes
    // from needsTileify descending into animation-list frames, and Material
    // AVD spinners are started by ProgressBar through the normal Animatable
    // path — no manual wiring needed.
}

// Rich spans, marquee, EditText input types and a Spinner.
void setupText(View* page) {
    TextView* span = (TextView*)page->findViewById(widgetsDemo::R::id::span_tv);
    if (span) {
        // ImageGetter for Html.fromHtml's <img>: serves the framework material
        // settings gear as a fresh drawable scaled to one text line. ImageSpan
        // borrows drawables (never deletes them), so cache them for app lifetime.
        static std::vector<std::unique_ptr<Drawable>> sInlineImages;
        Html::ImageGetter imageGetter = [span](const std::string&) -> Drawable* {
            if (!sInlineImages.empty()) return sInlineImages.front().get();
            // getDrawable returns a caller-owned instance (shares only the
            // resource's ConstantState), so delete the prototype after copying.
            Drawable* proto = span->getContext()
                    ->getDrawable(cdroid::internal::R::drawable::ic_settings_24dp);
            Drawable* d = proto->getConstantState()->newDrawable();
            delete proto;
            // The vector's paths are #FF000000; tint it to the text color so the
            // icon stays visible on both light and dark themes.
            d->setTint(span->getCurrentTextColor());
            const Paint::FontMetricsInt fm = span->getPaint().getFontMetricsInt();
            const int size = fm.bottom - fm.top;
            d->setBounds(0, 0, size, size);
            sInlineImages.emplace_back(d);
            return d;
        };
        const std::string html =
                "<img src=\"settings\" align=\"center\"/> <b>Bold</b> "
                "<font color=\"#4EA1FF\">colored</font> <u>underline</u> "
                "<s>strike</s> <big>big</big> x<sup>2</sup> "
                "<span style=\"background-color:#7C5CFF\">highlight</span>";
        span->setText(Html::fromHtml(html, 0, imageGetter, nullptr));
    }

    // Marquee only animates on a selected/focused view.
    TextView* marquee = (TextView*)page->findViewById(widgetsDemo::R::id::marquee_tv);
    if (marquee) marquee->setSelected(true);

    Spinner* spinner = (Spinner*)page->findViewById(widgetsDemo::R::id::spinner1);
    if (spinner && spinner->getAdapter() == nullptr) {
        StringSpinnerAdapter* adapter = new StringSpinnerAdapter();
        adapter->add("Low");
        adapter->add("Medium");
        adapter->add("High");
        adapter->add("Turbo");
        spinner->setAdapter(adapter);
        // Creator-owns rule: anchor the demo adapter's deletion to the spinner.
        spinner->setTag(View::generateViewId(), adapter,
                        [](void* p) { delete static_cast<StringSpinnerAdapter*>(p); });
        spinner->setSelection(1);
    }
}
// ImageView scale types, gradient drawables and a tap-to-animate vector.
void setupImages(View* page) {
    ImageView* avd = (ImageView*)page->findViewById(widgetsDemo::R::id::avd_img);
    if (avd) {
        Drawable* d = avd->getDrawable();
        // Kick off the initial animation, then toggle state on each tap.
        if (dynamic_cast<AnimatedVectorDrawable*>(d)) {
            ((AnimatedVectorDrawable*)d)->start();
        }
        auto checked = std::make_shared<bool>(false);
        avd->setOnClickListener([checked](View& v) {
            Drawable* dr = ((ImageView&)v).getDrawable();
            if (!dr) return;
            *checked = !*checked;
            dr->setState(*checked ? StateSet::CHECKED_STATE_SET : StateSet::NOTHING);
            if (dynamic_cast<AnimatedVectorDrawable*>(dr)) {
                ((AnimatedVectorDrawable*)dr)->start();
            }
        });
    }
}
void setupAnimation(View* page) {
    View* target = page->findViewById(widgetsDemo::R::id::anim_target);
    if (!target) return;

    Button* b = (Button*)page->findViewById(widgetsDemo::R::id::anim_rotate);
    if (b) b->setOnClickListener([target](View&) {
        target->animate().setDuration(600).rotationBy(360).start();
    });

    b = (Button*)page->findViewById(widgetsDemo::R::id::anim_scale);
    if (b) b->setOnClickListener([target](View&) {
        target->setScaleX(1.f); target->setScaleY(1.f);
        target->animate().setDuration(300).scaleX(1.6f).scaleY(1.6f)
            .withEndAction([target] {
                target->animate().setDuration(300).scaleX(1.f).scaleY(1.f).start();
            }).start();
    });

    b = (Button*)page->findViewById(widgetsDemo::R::id::anim_move);
    if (b) b->setOnClickListener([target](View&) {
        target->animate().setDuration(400).translationXBy(120).start();
    });

    b = (Button*)page->findViewById(widgetsDemo::R::id::anim_fade);
    if (b) b->setOnClickListener([target](View&) {
        target->animate().setDuration(300).alpha(0.15f)
            .withEndAction([target] {
                target->animate().setDuration(300).alpha(1.f).start();
            }).start();
    });

    b = (Button*)page->findViewById(widgetsDemo::R::id::anim_combo);
    if (b) b->setOnClickListener([target](View&) {
        target->animate().setDuration(700).rotationBy(360)
            .scaleX(1.4f).scaleY(1.4f).alpha(0.5f)
            .withEndAction([target] {
                target->animate().setDuration(400).scaleX(1.f).scaleY(1.f).alpha(1.f).start();
            }).start();
    });

    b = (Button*)page->findViewById(widgetsDemo::R::id::anim_reset);
    if (b) b->setOnClickListener([target](View&) {
        target->animate().setDuration(300)
            .translationX(0).rotation(0).scaleX(1.f).scaleY(1.f).alpha(1.f).start();
    });

    // AnimatedStateListDrawable star: toggling the activated state plays the
    // matching <transition> AVD (spin + pop) from asld_star.xml.
    ImageView* star = (ImageView*)page->findViewById(widgetsDemo::R::id::asld_star);
    if (star) star->setOnClickListener([star](View&) {
        star->setActivated(!star->isActivated());
    });

    // Single-label selection grow: one TextView per tab, ColorStateList for
    // the checked color and a stateListAnimator for the 1.2x scale — the
    // material small/large label pair replaced by view-property animation.
    TextView* slaTabs[] = {
        (TextView*)page->findViewById(widgetsDemo::R::id::sla_tab1),
        (TextView*)page->findViewById(widgetsDemo::R::id::sla_tab2),
        (TextView*)page->findViewById(widgetsDemo::R::id::sla_tab3),
    };
    if (slaTabs[0]) slaTabs[0]->setActivated(true);  // android:activated not in this tree's attrs
    for (TextView* tab : slaTabs) {
        if (!tab) continue;
        tab->setOnClickListener([slaTabs, tab](View&) {
            for (TextView* other : slaTabs) {
                if (other) other->setActivated(other == tab);
            }
        });
    }
}
// Classic AdapterView family page: ListView, GridView and both Spinner
// spinnerModes, each fed by an ArrayAdapter — the widget generation
// RecyclerView (the next tab) replaced. Item clicks and selections mirror
// into the header's feedback line.
void setupAdapter(View* page) {
    TextView* feedback = (TextView*)page->findViewById(widgetsDemo::R::id::ad_feedback_tv);

    ListView* lv = (ListView*)page->findViewById(widgetsDemo::R::id::ad_lv);
    if (lv && lv->getAdapter() == nullptr) {
        auto* adapter = new ClassicListAdapter();
        static const char* planets[] = {
            "Mercury", "Venus", "Earth", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune"
        };
        for (const char* p : planets) adapter->add(p);
        lv->setAdapter(adapter);
        lv->setDivider(new ColorDrawable(0x1FFFFFFF));
        lv->setDividerHeight(1);
        // Creator-owns rule: anchor the demo adapter's deletion to the list.
        lv->setTag(View::generateViewId(), adapter,
                   [](void* p) { delete static_cast<ClassicListAdapter*>(p); });
        lv->setOnItemClickListener([feedback](AdapterView&, View& v, int position, long) {
            if (feedback) feedback->setText(feedback->getContext()->getString(
                    widgetsDemo::R::string::ad_fb_lv_fmt,
                    ((TextView&)v).getText().toUTF8(), position));
        });
    }

    // Save/restore showcase: the classic-list ListView's AbsListView
    // .SavedState round trip — pick a row, save the state, move back to
    // the top, restore; the selection rides the SavedState back (the same
    // round trip an AOSP activity recreation takes). Self-driven a beat
    // after the page opens; the verdict lands in the log.
    if (lv && lv->getCount() > 3) {
        static cdroid::Handler sSaverDemoDriver(cdroid::Looper::getMainLooper());
        sSaverDemoDriver.postDelayed([lv](){
            lv->setSelection(5);
            cdroid::Parcelable* state = lv->onSaveInstanceState();
            const int savedSel = lv->getSelectedItemPosition();
            lv->setSelection(0);
            lv->onRestoreInstanceState(*state);
            delete state;
            // Restore arms the sync (mNeedSync); the next traversal consumes
            // it — a fragment-pager page gets no layout pass until asked, so
            // drive one (the CTS ListView case pumps the same way). Zero-size
            // UNSPECIFIED specs leave fillSpecific with no rows to sync
            // through, so a real page-sized pass it is.
            lv->requestLayout();
            const int w = lv->getMeasuredWidth() > 0 ? lv->getMeasuredWidth() : 320;
            const int h = lv->getMeasuredHeight() > 0 ? lv->getMeasuredHeight() : 240;
            lv->measure(View::MeasureSpec::makeMeasureSpec(w, View::MeasureSpec::EXACTLY),
                        View::MeasureSpec::makeMeasureSpec(h, View::MeasureSpec::EXACTLY));
            lv->layout(0, 0, w, h);
            sSaverDemoDriver.post([lv, savedSel](){
                LOGD("saved-state round trip: list selection %d -> %d (expect %d)",
                        0, lv->getSelectedItemPosition(), savedSel);
            });
        }, 1200);
    }

    GridView* gv = (GridView*)page->findViewById(widgetsDemo::R::id::ad_gv);
    if (gv && gv->getAdapter() == nullptr) {
        auto* adapter = new ClassicGridAdapter();
        static const char* branches[] = {
            "子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥"
        };
        for (const char* b : branches) adapter->add(b);
        gv->setAdapter(adapter);
        gv->setTag(View::generateViewId(), adapter,
                   [](void* p) { delete static_cast<ClassicGridAdapter*>(p); });
        gv->setOnItemClickListener([feedback](AdapterView&, View& v, int position, long) {
            if (feedback) feedback->setText(feedback->getContext()->getString(
                    widgetsDemo::R::string::ad_fb_gv_fmt,
                    ((TextView&)v).getText().toUTF8(), position));
        });
    }

    // The two spinnerModes on one data pattern: dialog wraps the choice list
    // in an AlertDialog (prompt = its title), dropdown anchors a
    // ListPopupWindow at the spinner.
    Spinner* spDialog = (Spinner*)page->findViewById(widgetsDemo::R::id::ad_spinner_dialog);
    if (spDialog && spDialog->getAdapter() == nullptr) {
        auto* adapter = new StringSpinnerAdapter(true /* dots indicator */);
        adapter->add("静音");
        adapter->add("振动");
        adapter->add("铃声");
        adapter->add("铃声 + 振动");
        spDialog->setAdapter(adapter);
        spDialog->setTag(View::generateViewId(), adapter,
                         [](void* p) { delete static_cast<StringSpinnerAdapter*>(p); });
        spDialog->setSelection(2);
        AdapterView::OnItemSelectedListener listener;
        listener.onItemSelected = [feedback](AdapterView& parent, View&, int position, long) {
            // The closed row is a LinearLayout now; take the value from the adapter.
            if (feedback) feedback->setText(feedback->getContext()->getString(
                    widgetsDemo::R::string::ad_fb_spinner_dialog_fmt,
                    *(std::string*)parent.getItemAtPosition(position)));
        };
        spDialog->setOnItemSelectedListener(listener);
    }

    Spinner* spDropdown = (Spinner*)page->findViewById(widgetsDemo::R::id::ad_spinner_dropdown);
    if (spDropdown && spDropdown->getAdapter() == nullptr) {
        auto* adapter = new StringSpinnerAdapter();
        adapter->add("小");
        adapter->add("标准");
        adapter->add("大");
        adapter->add("特大");
        spDropdown->setAdapter(adapter);
        spDropdown->setTag(View::generateViewId(), adapter,
                           [](void* p) { delete static_cast<StringSpinnerAdapter*>(p); });
        spDropdown->setSelection(1);
        AdapterView::OnItemSelectedListener listener;
        listener.onItemSelected = [feedback](AdapterView& parent, View&, int position, long) {
            if (feedback) feedback->setText(feedback->getContext()->getString(
                    widgetsDemo::R::string::ad_fb_spinner_dropdown_fmt,
                    *(std::string*)parent.getItemAtPosition(position)));
        };
        spDropdown->setOnItemSelectedListener(listener);
    }
}
void setupLists(View* page) {
    RecyclerView* rv = (RecyclerView*)page->findViewById(widgetsDemo::R::id::list_rv);
    if (!rv || rv->getAdapter() != nullptr) return;

    rv->setLayoutManager(new LinearLayoutManager(page->getContext()));

    DemoListAdapter* adapter = new DemoListAdapter();
    static const char* names[] = {
        "Espresso", "Cappuccino", "Latte", "Americano", "Mocha",
        "Macchiato", "Flat White", "Cortado", "Ristretto", "Affogato"
    };
    for (const char* n : names) adapter->add(n);
    rv->setAdapter(adapter);

    ListTouchCallback* cb = new ListTouchCallback(adapter);
    ItemTouchHelper* helper = new ItemTouchHelper(cb);
    helper->attachToRecyclerView(rv);
    // Creator-owns rule: the adapter and the touch callback are ours (RecyclerView
    // deletes neither). The ItemTouchHelper itself is NOT anchored — RecyclerView
    // owns every attached ItemDecoration (helper included) and deletes it in its
    // own dtor; a second delete here would double-free.
    rv->setTag(View::generateViewId(), adapter,
               [](void* p) { delete static_cast<DemoListAdapter*>(p); });
    rv->setTag(View::generateViewId(), cb,
               [](void* p) { delete static_cast<ListTouchCallback*>(p); });
}
void setupMisc(View* page) {
    // NumberPickers: temperature (16..30) and fan speed (0..5).
    NumberPicker* npTemp = (NumberPicker*)page->findViewById(widgetsDemo::R::id::np_temp);
    NumberPicker* npSpeed = (NumberPicker*)page->findViewById(widgetsDemo::R::id::np_speed);
    TextView* valueTv = (TextView*)page->findViewById(widgetsDemo::R::id::np_value_tv);
    if (npTemp) {
        npTemp->setMinValue(16); npTemp->setMaxValue(30); npTemp->setValue(22);
    }
    if (npSpeed) {
        npSpeed->setMinValue(0); npSpeed->setMaxValue(5); npSpeed->setValue(2);
    }
    auto refresh = [npTemp, npSpeed, valueTv]() {
        if (!valueTv) return;
        int t = npTemp ? npTemp->getValue() : 22;
        int s = npSpeed ? npSpeed->getValue() : 2;
        valueTv->setText(valueTv->getContext()->getString(
                widgetsDemo::R::string::np_value_fmt, t, s));
    };
    if (npTemp) {
        npTemp->setOnValueChangedListener([refresh](NumberPicker&, int, int) { refresh(); });
    }
    if (npSpeed) {
        npSpeed->setOnValueChangedListener([refresh](NumberPicker&, int, int) { refresh(); });
    }

    // AChart line chart — two sine/cosine series rendered into a FrameLayout.
    FrameLayout* container = (FrameLayout*)page->findViewById(widgetsDemo::R::id::chart_container);
    if (container && container->getChildCount() == 0) {
        auto dataset = std::make_shared<XYMultipleSeriesDataset>();
        auto sinSeries = std::make_shared<XYSeries>("sin");
        auto cosSeries = std::make_shared<XYSeries>("cos");
        for (float t = 0.0f; t <= 6.3f; t += 0.1f) {
            sinSeries->add(t, std::sin(t));
            cosSeries->add(t, std::cos(t));
        }
        dataset->addSeries(sinSeries); dataset->addSeries(cosSeries);

        auto renderer = std::make_shared<XYMultipleSeriesRenderer>();
        renderer->setChartTitle("sin & cos");
        renderer->setChartTitleTextSize(14);
        renderer->setXTitle("x"); renderer->setYTitle("y");
        renderer->setAxisTitleTextSize(11);
        renderer->setLabelsTextSize(10);
        renderer->setLegendTextSize(11);
        renderer->setXAxisMin(0); renderer->setXAxisMax(6.3);
        renderer->setYAxisMin(-1.2); renderer->setYAxisMax(1.2);
        renderer->setShowGrid(true);
        renderer->setGridColor(0x33FFFFFF);
        renderer->setAxesColor(0x88FFFFFF);
        renderer->setLabelsColor(0xFFECEFF2);
        renderer->setBackgroundColor(0xFF1E4E7A);
        renderer->setApplyBackgroundColor(true);
        renderer->setShowLegend(true);
        renderer->setPointSize(4);
        renderer->setMargins(std::vector<int>{12, 28, 12, 12});
        renderer->setAntialiasing(true);

        auto r1 = std::make_shared<XYSeriesRenderer>();
        r1->setColor(0xFF4EA1FF); r1->setLineWidth(3.f); r1->setPointSize(5);
        auto r2 = std::make_shared<XYSeriesRenderer>();
        r2->setColor(0xFFF5A623); r2->setLineWidth(3.f); r2->setPointSize(5);
        renderer->addSeriesRenderer(r1); renderer->addSeriesRenderer(r2);

        GraphicalView* chart = ChartFactory::getLineChartView(
            &App::getInstance(), dataset, renderer);
        if (chart) {
            ViewGroup* vg = (ViewGroup*)container;
            // The container may generate its own copy (params conversion
            // contract) — free the caller-owned original in that case.
            LinearLayout::LayoutParams* lp = new LinearLayout::LayoutParams(
                LinearLayout::LayoutParams::MATCH_PARENT,
                LinearLayout::LayoutParams::MATCH_PARENT);
            vg->addView(chart, lp);
            if (chart->getLayoutParams() != lp) delete lp;
        }
    }

    // QR code.
    QRCodeView* qr = (QRCodeView*)page->findViewById(widgetsDemo::R::id::qr);
    if (qr) qr->setText("https://github.com/cdroid/cdroid");

    // Feedback buttons.
    Button* toastBtn = (Button*)page->findViewById(widgetsDemo::R::id::btn_toast);
    if (toastBtn) toastBtn->setOnClickListener([](View&) {
        App& app = App::getInstance();
        Toast::makeText(&app, app.getString(widgetsDemo::R::string::misc_toast_msg), 2000)->show();
    });
    Button* dialogBtn = (Button*)page->findViewById(widgetsDemo::R::id::btn_dialog);
    if (dialogBtn) dialogBtn->setOnClickListener([](View&) {
        auto f = [](DialogInterface&, int) {};
        // CDROID port tax: Dialog is owner-managed (dismiss does not free);
        // auto-free on the dismiss edge (preferencedemo showAutoDelete shape).
        // OK/Cancel come from the framework's own string resources.
        AlertDialog* dialog = AlertDialog::Builder(&App::getInstance())
            .setTitle("cdroid")
            .setMessage(App::getInstance().getString(widgetsDemo::R::string::misc_dialog_msg))
            .setPositiveButton(cdroid::internal::R::string::ok, f)
            .setNegativeButton(cdroid::internal::R::string::cancel, f)
            .create();
        dialog->setOnDismissListener([dialog](Dialog&) {
            Handler* h = new Handler();
            h->post([h, dialog]() { delete dialog; delete h; });
        });
        dialog->show();
    });
}

void setupDateTime(View* page) {
    // Chronometer (moved here from the progress page — timer, not progress).
    Chronometer* chrono = (Chronometer*)page->findViewById(widgetsDemo::R::id::chrono);
    Button* ctoggle = (Button*)page->findViewById(widgetsDemo::R::id::chrono_toggle);
    if (chrono && ctoggle) {
        chrono->setFormat(chrono->getContext()->getString(widgetsDemo::R::string::chrono_format));
        auto running = std::make_shared<bool>(false);
        ctoggle->setOnClickListener([chrono, ctoggle, running](View&) {
            if (*running) {
                chrono->stop();
                ctoggle->setText(ctoggle->getContext()->getString(
                        widgetsDemo::R::string::chrono_start));
            } else {
                chrono->setBase(SystemClock::uptimeMillis());
                chrono->start();
                ctoggle->setText(ctoggle->getContext()->getString(
                        widgetsDemo::R::string::chrono_stop));
            }
            *running = !*running;
        });
    }

    TimePicker*   tpClock = (TimePicker*)page->findViewById(widgetsDemo::R::id::dt_tp_clock);
    TimePicker*   tpSpin  = (TimePicker*)page->findViewById(widgetsDemo::R::id::dt_tp_spinner);
    DatePicker*   dp      = (DatePicker*)page->findViewById(widgetsDemo::R::id::dt_dp);
    DatePicker*   dpCal   = (DatePicker*)page->findViewById(widgetsDemo::R::id::dt_dp_cal);
    CalendarView* calView = (CalendarView*)page->findViewById(widgetsDemo::R::id::dt_calview);
    CalendarView* calViewMat = (CalendarView*)page->findViewById(widgetsDemo::R::id::dt_calview_mat);
    // Full-width calendars: show wide weekday names in the header.
    calView->setWeekDayNameLength(CalendarView::WEEK_DAY_NAME_LONG);
    calViewMat->setWeekDayNameLength(CalendarView::WEEK_DAY_NAME_LONG);
    // Each picker mirrors its live value into the TextView that shares its row.
    TextView*     tvClock = (TextView*)page->findViewById(widgetsDemo::R::id::dt_tp_clock_val);
    TextView*     tvSpin  = (TextView*)page->findViewById(widgetsDemo::R::id::dt_tp_spinner_val);
    TextView*     tvDp    = (TextView*)page->findViewById(widgetsDemo::R::id::dt_dp_val);
    TextView*     tvDpCal = (TextView*)page->findViewById(widgetsDemo::R::id::dt_dp_cal_val);
    TextView*     tvCal   = (TextView*)page->findViewById(widgetsDemo::R::id::dt_calview_val);
    TextView*     tvCalMat= (TextView*)page->findViewById(widgetsDemo::R::id::dt_calview_mat_val);

    auto two = [](int v) {
        std::string s = std::to_string(v < 0 ? 0 : v);
        while (s.length() < 2) s = "0" + s;
        return s;
    };
    auto fmtDate = [two](DatePicker* d) -> std::string {
        if (!d) return "";
        return std::to_string(d->getYear()) + "-" + two(d->getMonth() + 1) + "-" + two(d->getDayOfMonth());
    };

    if (tpClock) {
        auto update = [tpClock, tvClock, two]() {
            if (tvClock) tvClock->setText(two(tpClock->getHour()) + ":" + two(tpClock->getMinute()));
        };
        update();
        tpClock->setOnTimeChangedListener([update](TimePicker&, int, int) { update(); });
    }
    if (tpSpin) {
        auto update = [tpSpin, tvSpin, two]() {
            if (tvSpin) tvSpin->setText(two(tpSpin->getHour()) + ":" + two(tpSpin->getMinute()));
        };
        update();
        tpSpin->setOnTimeChangedListener([update](TimePicker&, int, int) { update(); });
    }
    if (dp) {
        auto update = [dp, tvDp, fmtDate]() { if (tvDp) tvDp->setText(fmtDate(dp)); };
        update();
        dp->setOnDateChangedListener([update](DatePicker&, int, int, int) { update(); });
    }
    if (dpCal) {
        auto update = [dpCal, tvDpCal, fmtDate]() { if (tvDpCal) tvDpCal->setText(fmtDate(dpCal)); };
        update();
        dpCal->setOnDateChangedListener([update](DatePicker&, int, int, int) { update(); });
    }
    if (calView) {
        auto setCalVal = [tvCal, two](int y, int m, int d) {
            if (tvCal) tvCal->setText(std::to_string(y) + "-" + two(m + 1) + "-" + two(d));
        };
        calView->setOnDateChangeListener([setCalVal](CalendarView&, int y, int m, int d) {
            setCalVal(y, m, d);
        });
        // Show the current selection immediately (matches the other pickers).
        Calendar c;
        c.setTimeInMillis(calView->getDate());
        setCalVal(c.get(Calendar::YEAR), c.get(Calendar::MONTH), c.get(Calendar::DAY_OF_MONTH));
    }
    if (calViewMat) {
        auto setMatVal = [tvCalMat, two](int y, int m, int d) {
            if (tvCalMat) tvCalMat->setText(std::to_string(y) + "-" + two(m + 1) + "-" + two(d));
        };
        calViewMat->setOnDateChangeListener([setMatVal](CalendarView&, int y, int m, int d) {
            setMatVal(y, m, d);
        });
        // Show the current selection immediately — and observe whether a tap
        // reports the tapped date or jumps to 1900 like HOLO does.
        Calendar c;
        c.setTimeInMillis(calViewMat->getDate());
        setMatVal(c.get(Calendar::YEAR), c.get(Calendar::MONTH), c.get(Calendar::DAY_OF_MONTH));
    }
}

// ============================================================================
// ConstraintLayout page — XML inflation + Grid/CircularFlow helper showcases
// ============================================================================
namespace {
constexpr uint32_t kCarouselColors[] = {0xFFEF5350, 0xFF66BB6A, 0xFF42A5F5, 0xFFFFCA28, 0xFFAB47BC};
class DemoCarouselAdapter : public Carousel::Adapter {
  public:
    int count() override { return 10; }
    void populate(View* view, int index) override {
        auto* tv = dynamic_cast<TextView*>(view);
        if (tv == nullptr) return;
        tv->setText(std::to_string(index));
        tv->setBackgroundColor(kCarouselColors[index % (sizeof(kCarouselColors) / sizeof(kCarouselColors[0]))]);
    }
};
} // namespace

void setupConstraint(View* page) {
    // Fully XML-driven:
    //  - ConstraintLayout solves from the layout_constraint* attributes in page_constraint.xml.
    //  - Flow/Barrier/Grid/CircularFlow resolve their constraint_referenced_ids (bare names) at
    //    inflate time via ConstraintHelper → Context::getId (Android's getIdentifier(name,"id",pkg)
    //    equivalent); CircularFlow writes circle angle/radius onto each referenced view.
    // Nothing left to wire here.
    (void) page;
}

// ============================================================================
// Motion page — Carousel (supply an Adapter) + MotionLayout showcase
// (arc/easing scene via app:layoutDescription="@xml/scene_constraint").
// Everything except the adapter is XML-driven.
// ============================================================================

// ============================================================================
// Rotary dial — CircularFlow ring dragged by touch; on release a constant-speed
// "governor" return (linear ValueAnimator) spins the ring back to rest, dialing
// the digit that reached the finger stop. Classic rotary telephone behavior:
// clockwise only, hard stop at max rotation, digits accumulate in the center.
// ============================================================================
namespace {
struct RotaryDialState {
    CircularFlow* flow = nullptr;
    ConstraintLayout* box = nullptr;
    TextView* center = nullptr;
    std::vector<float> base;               // rest angle of each referenced digit
    std::vector<std::string> digits;       // label per referenced digit
    std::shared_ptr<ValueAnimator> anim;   // governor return
    float rot = 0;                         // current clockwise rotation [0..240]
    float lastAngle = 0;                   // finger angle at the previous event
    std::string dialed;                    // accumulated digits shown in the center

    // Finger angle around the box center; 0° = right, clockwise (screen y is
    // down), matching CircularFlow's convention.
    float angleAt(const MotionEvent& e) const {
        float dx = e.getX() - box->getWidth() / 2.f;
        float dy = e.getY() - box->getHeight() / 2.f;
        return std::atan2(dy, dx) * 180.f / 3.14159265f;
    }

    void apply() {
        std::vector<float> angles(base.size());
        for (size_t i = 0; i < base.size(); i++) angles[i] = base[i] + rot;
        flow->setAngles(angles);
        box->requestLayout();  // next layout pass re-anchors via updatePreLayout
    }

    // Referenced digit whose current angle is nearest the stop (top, 270°).
    int indexAtStop() const {
        int best = -1;
        float bestDelta = 1e9f;
        for (size_t i = 0; i < base.size(); i++) {
            float d = std::fmod(base[i] + rot - 270.f + 540.f, 360.f) - 180.f;
            if (std::fabs(d) < bestDelta) { bestDelta = std::fabs(d); best = (int) i; }
        }
        return best;
    }
};
} // namespace

void setupMotion(View* page) {
    Carousel* carousel = (Carousel*)page->findViewById(widgetsDemo::R::id::carousel);
    if (carousel != nullptr) {
        // RecyclerView does not own its adapter (androidx semantics): anchor the
        // demo adapter's lifetime to the view itself via an owned keyed tag.
        auto* adapter = new DemoCarouselAdapter();
        carousel->setAdapter(adapter);
        carousel->setTag(View::generateViewId(), adapter,
                         [](void* p) { delete static_cast<DemoCarouselAdapter*>(p); });
    }

    auto* dialBox = dynamic_cast<ConstraintLayout*>(page->findViewById(widgetsDemo::R::id::dial_box));
    auto* dialFlow = dynamic_cast<CircularFlow*>(page->findViewById(widgetsDemo::R::id::dial_flow));
    auto* dialCenter = dynamic_cast<TextView*>(page->findViewById(widgetsDemo::R::id::dial_center));
    if (dialBox != nullptr && dialFlow != nullptr && dialCenter != nullptr) {
        auto st = std::make_shared<RotaryDialState>();
        st->flow = dialFlow;
        st->box = dialBox;
        st->center = dialCenter;
        // Must mirror the XML rest angles / referenced order (dial_1..dial_9, dial_0).
        st->base = {300, 330, 0, 30, 60, 90, 120, 150, 180, 210};
        st->digits = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};

        // The animator's update listener holds a weak ref so state ownership
        // flows the other way (state owns the animator) — no refcount cycle.
        st->anim = std::make_shared<ValueAnimator>();
        // ValueAnimator does not own the interpolator — pass the shared singleton
        // (same as ValueAnimator's own default) instead of leaking a new one.
        st->anim->setInterpolator(LinearInterpolator::Instance);
        std::weak_ptr<RotaryDialState> weak(st);
        st->anim->addUpdateListener(ValueAnimator::AnimatorUpdateListener([weak](ValueAnimator& va) {
            auto s = weak.lock();
            if (!s) return;
            s->rot = va.getAnimatedValue().get<float>();
            s->apply();
        }));

        dialBox->setOnTouchListener([st](View& v, MotionEvent& e) {
            switch (e.getActionMasked()) {
            case MotionEvent::ACTION_DOWN:
                // Keep the gesture away from the ViewPager/ScrollView.
                if (v.getParent() != nullptr) v.getParent()->requestDisallowInterceptTouchEvent(true);
                if (st->anim->isRunning()) st->anim->cancel();
                st->lastAngle = st->angleAt(e);
                return true;
            case MotionEvent::ACTION_MOVE: {
                float cur = st->angleAt(e);
                float d = cur - st->lastAngle;
                if (d > 180.f) d -= 360.f; else if (d < -180.f) d += 360.f;
                st->lastAngle = cur;
                // Clockwise only, mechanical stop at 240°.
                st->rot = std::min(std::max(st->rot + d, 0.f), 240.f);
                st->apply();
                return true;
            }
            case MotionEvent::ACTION_UP:
            case MotionEvent::ACTION_CANCEL:
                if (v.getParent() != nullptr) v.getParent()->requestDisallowInterceptTouchEvent(false);
                if (e.getActionMasked() == MotionEvent::ACTION_UP && st->rot >= 25.f) {
                    st->dialed += st->digits[st->indexAtStop()];
                    if (st->dialed.size() > 6) st->dialed = st->dialed.substr(st->dialed.size() - 6);
                    st->center->setText(st->dialed);
                }
                // Governor return: constant angular speed, ~2.4 ms per degree.
                st->anim->setFloatValues({st->rot, 0.f});
                st->anim->setDuration((int64_t)(st->rot * 2.4f));
                st->anim->start();
                return true;
            }
            return false;
        });
    }
}

// ViewFlipper / TextSwitcher / ImageSwitcher page: auto-flipping stage with
// manual controls, a cycling text ticker and an alternating image.
void setupFlipper(View* page) {
    Context* ctx = page->getContext();

    // StackView demo tiles/cards — stack_tile_* are ~70% translucent so the
    // overlapping layers of the stack read through each other. Six cards:
    // StackView's first-show path only lights the view whose relative index
    // == getNumActiveViews()-1 (AOSP StackView.java:241); with fewer cards
    // than NUM_ACTIVE_VIEWS the display slot never fills.
    static const int kStackTiles[] = {
        widgetsDemo::R::drawable::stack_tile_blue, widgetsDemo::R::drawable::stack_tile_violet,
        widgetsDemo::R::drawable::stack_tile_teal, widgetsDemo::R::drawable::stack_tile_blue,
        widgetsDemo::R::drawable::stack_tile_violet, widgetsDemo::R::drawable::stack_tile_teal,
    };
    static const int kStackCards[] = {
        widgetsDemo::R::string::stack_card1, widgetsDemo::R::string::stack_card2,
        widgetsDemo::R::string::stack_card3, widgetsDemo::R::string::stack_card4,
        widgetsDemo::R::string::stack_card5, widgetsDemo::R::string::stack_card6,
    };

    ViewFlipper* vf = (ViewFlipper*)page->findViewById(widgetsDemo::R::id::flipper);
    TextView* status = (TextView*)page->findViewById(widgetsDemo::R::id::flip_status);
    auto updateStatus = [vf, status, ctx](View& v) {
        (void)v;
        if (vf && status) {
            status->setText(ctx->getString(widgetsDemo::R::string::flip_status_fmt,
                    vf->getDisplayedChild() + 1, vf->getChildCount(),
                    ctx->getString(vf->isFlipping() ? widgetsDemo::R::string::flip_state_auto
                                                    : widgetsDemo::R::string::flip_state_paused)));
        }
    };
    if (vf) {
        // flipInterval/autoStart come from XML; attach → onWindowVisibilityChanged
        // → updateRunning kicks the 5 s auto-flip loop.
        vf->setInAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_in_right));
        vf->setOutAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_out_left));
        updateStatus(*vf);
    }

    Button* b = (Button*)page->findViewById(widgetsDemo::R::id::flip_prev);
    if (b) b->setOnClickListener([vf, updateStatus](View& v) {
        if (vf) vf->showPrevious();
        updateStatus(v);
    });
    b = (Button*)page->findViewById(widgetsDemo::R::id::flip_next);
    if (b) b->setOnClickListener([vf, updateStatus](View& v) {
        if (vf) vf->showNext();
        updateStatus(v);
    });
    b = (Button*)page->findViewById(widgetsDemo::R::id::flip_auto);
    if (b) b->setOnClickListener([vf, updateStatus, b](View& v) {
        if (!vf) return;
        if (vf->isFlipping()) {
            vf->stopFlipping();
            b->setText(b->getContext()->getString(widgetsDemo::R::string::flip_auto_start));
        } else {
            vf->startFlipping();
            b->setText(b->getContext()->getString(widgetsDemo::R::string::flip_auto_stop));
        }
        updateStatus(v);
    });

    // TextSwitcher: 5 s auto ticker + manual advance, same interaction as the
    // ViewFlipper card. ViewSwitcher has no built-in timer, so drive it with a
    // self-reposting View::postDelayed loop.
    TextSwitcher* ts = (TextSwitcher*)page->findViewById(widgetsDemo::R::id::ts_switcher);
    TextView* tsStatus = (TextView*)page->findViewById(widgetsDemo::R::id::ts_status);
    if (ts) {
        // The animator/listener callbacks outlive this setup call, so the
        // ticker list rides a shared_ptr they all hold (the old static vector
        // had process lifetime instead — fine for literals, wrong for
        // per-build resource reads).
        auto kTicker = std::make_shared<std::vector<std::string>>(std::vector<std::string>{
            ctx->getString(widgetsDemo::R::string::flip_ts_item1),
            ctx->getString(widgetsDemo::R::string::flip_ts_item2),
            ctx->getString(widgetsDemo::R::string::flip_ts_item3),
            ctx->getString(widgetsDemo::R::string::flip_ts_item4),
        });
        auto idx = std::make_shared<size_t>(0);
        auto tsAuto = std::make_shared<bool>(true);
        auto updateTsStatus = [tsStatus, idx, tsAuto, ctx, kTicker]() {
            if (!tsStatus) return;
            tsStatus->setText(ctx->getString(widgetsDemo::R::string::ts_status_fmt,
                    *idx + 1, kTicker->size(),
                    ctx->getString(*tsAuto ? widgetsDemo::R::string::flip_state_auto
                                           : widgetsDemo::R::string::flip_state_paused)));
        };
        // 5 s auto ticker driven by an infinitely RESTARTing ValueAnimator — the AOSP
        // loop primitive. A self-reposting Runnable cannot be written without a heap
        // self-reference (a local cannot capture itself, a make_shared<Runnable>
        // self-capture is an ownership cycle that leaked on every page build); the
        // animator has no such cycle. The view owns it via the detach listener:
        // page leaves the window -> cancel, which also retires the running animator.
        auto tsAnim = std::shared_ptr<ValueAnimator>(ValueAnimator::ofFloat({0.f, 1.f}));
        tsAnim->setDuration(5000);
        tsAnim->setRepeatCount(ValueAnimator::INFINITE);
        Animator::AnimatorListener tsTick;
        tsTick.onAnimationRepeat = [ts, idx, kTicker, updateTsStatus](Animator&) {
            *idx = (*idx + 1) % kTicker->size();
            ts->setCurrentText((*kTicker)[*idx]);
            updateTsStatus();
        };
        tsAnim->addListener(tsTick);
        View::OnAttachStateChangeListener tsTickerStop;
        tsTickerStop.onViewDetachedFromWindow = [tsAnim](View&) { tsAnim->cancel(); };
        ts->addOnAttachStateChangeListener(tsTickerStop);
        ts->setInAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_in_right));
        ts->setOutAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_out_left));
        ts->setCurrentText((*kTicker)[0]);
        updateTsStatus();
        tsAnim->start();
        Button* tb = (Button*)page->findViewById(widgetsDemo::R::id::ts_next);
        if (tb) tb->setOnClickListener([ts, idx, kTicker, tsAuto, tsAnim](View&) {
            *idx = (*idx + 1) % kTicker->size();
            ts->setCurrentText((*kTicker)[*idx]);
            if (*tsAuto) {  // restart the auto window from the manual step
                tsAnim->cancel();
                tsAnim->start();
            }
        });
        tb = (Button*)page->findViewById(widgetsDemo::R::id::ts_auto);
        if (tb) tb->setOnClickListener([ts, tsAuto, tsAnim, tb, updateTsStatus](View&) {
            *tsAuto = !*tsAuto;
            tb->setText(tb->getContext()->getString(*tsAuto
                    ? widgetsDemo::R::string::flip_auto_stop
                    : widgetsDemo::R::string::flip_auto_start));
            if (*tsAuto) tsAnim->start();
            else tsAnim->cancel();
            updateTsStatus();
        });
    }

    // ImageSwitcher: 5 s auto cycle + manual next over the demo photos
    // (res/drawable/demo_photo*.jpg, all 640x360; drawable, not mipmap -
    // mipmap is for launcher icons that the system picks per density).
    // getDrawable() returns a caller-owned instance (only the ConstantState is
    // shared per resource), and the switcher's drawable setter owns/deletes
    // what it holds — so hand it a fresh ConstantState copy and delete proto.
    ImageSwitcher* isw = (ImageSwitcher*)page->findViewById(widgetsDemo::R::id::isw_switcher);
    TextView* iswStatus = (TextView*)page->findViewById(widgetsDemo::R::id::isw_status);
    if (isw) {
        static const int kPhotos[] = {
            widgetsDemo::R::drawable::demo_photo2, widgetsDemo::R::drawable::demo_photo3,
            widgetsDemo::R::drawable::demo_photo4, widgetsDemo::R::drawable::demo_photo5,
        };
        constexpr int kPhotoCount = (int)(sizeof(kPhotos) / sizeof(kPhotos[0]));
        auto which = std::make_shared<int>(0);
        auto iswAuto = std::make_shared<bool>(true);
        // Decode the five photos ONCE: the switcher repeats forever (5s
        // cycle) and a per-tick getDrawable() re-decoded the PNG and re-scanned
        // alpha every time — under valgrind each tick cost tens of seconds
        // (the Misc-page crawl). Cache the protos; hand the view newDrawable
        // copies from them.
        auto protos = std::make_shared<std::vector<Drawable*>>();
        for (int resId : kPhotos) protos->push_back(ctx->getDrawable(resId));
        auto showPhoto = [isw, which, iswStatus, protos, ctx](int step) {
            *which = (*which + step + kPhotoCount) % kPhotoCount;
            Drawable* proto = (*protos)[*which];
            isw->setImageDrawable(proto->getConstantState()->newDrawable());
            if (iswStatus) {
                iswStatus->setText(ctx->getString(widgetsDemo::R::string::isw_status_fmt,
                        *which + 1, (int)kPhotoCount));
            }
        };
        // Same ticker shape as the TextSwitcher above: RESTARTing ValueAnimator,
        // view-owned via the detach listener — no self-reposting Runnable.
        auto iswAnim = std::shared_ptr<ValueAnimator>(ValueAnimator::ofFloat({0.f, 1.f}));
        iswAnim->setDuration(5000);
        iswAnim->setRepeatCount(ValueAnimator::INFINITE);
        Animator::AnimatorListener iswTick;
        iswTick.onAnimationRepeat = [isw, showPhoto](Animator&) { showPhoto(1); };
        iswAnim->addListener(iswTick);
        View::OnAttachStateChangeListener iswTickerStop;
        // Free the cached protos with the page: the detach listener is the
        // view's own teardown hook and outlives the animator cancel ordering.
        iswTickerStop.onViewDetachedFromWindow = [iswAnim, protos](View&) {
            iswAnim->cancel();
            for (Drawable* d : *protos) delete d;
            protos->clear();
        };
        isw->addOnAttachStateChangeListener(iswTickerStop);
        isw->setInAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_in_right));
        isw->setOutAnimation(AnimationUtils::loadAnimation(
                ctx, cdroid::internal::R::anim::slide_out_left));
        showPhoto(0);
        iswAnim->start();
        Button* ib = (Button*)page->findViewById(widgetsDemo::R::id::isw_next);
        if (ib) ib->setOnClickListener([isw, iswAuto, iswAnim, showPhoto](View&) {
            showPhoto(1);
            if (*iswAuto) {
                iswAnim->cancel();
                iswAnim->start();
            }
        });
        ib = (Button*)page->findViewById(widgetsDemo::R::id::isw_auto);
        if (ib) ib->setOnClickListener([isw, iswAuto, iswAnim, ib](View&) {
            *iswAuto = !*iswAuto;
            ib->setText(ib->getContext()->getString(*iswAuto
                    ? widgetsDemo::R::string::flip_auto_stop
                    : widgetsDemo::R::string::flip_auto_start));
            if (*iswAuto) iswAnim->start();
            else iswAnim->cancel();
        });
    }

    // ViewAnimator: the non-adapter sibling of the AdapterViewAnimator
    // family. Its XML children display directly — displayedChild indexes the
    // real child list, unlike StackView/ViewFlipper where showOnly() walks
    // adapter windows. The in/out animations come from the XML attributes
    // (va_slide_in_right / va_slide_out_left exercise AnimationUtils through
    // the AdapterViewAnimator_inAnimation attr path).
    ViewAnimator* van = (ViewAnimator*)page->findViewById(widgetsDemo::R::id::van_switcher);
    TextView* vanStatus = (TextView*)page->findViewById(widgetsDemo::R::id::van_status);
    if (van) {
        const int vanCount = van->getChildCount();
        auto vanUpdate = [van, vanStatus, vanCount, ctx]() {
            if (vanStatus) {
                vanStatus->setText(ctx->getString(widgetsDemo::R::string::va_status_fmt,
                        van->getDisplayedChild() + 1, vanCount));
            }
        };
        vanUpdate();
        Button* vb = (Button*)page->findViewById(widgetsDemo::R::id::van_next);
        if (vb) vb->setOnClickListener([van, vanUpdate](View&) {
            van->showNext();
            vanUpdate();
        });
        vb = (Button*)page->findViewById(widgetsDemo::R::id::van_prev);
        if (vb) vb->setOnClickListener([van, vanUpdate](View&) {
            van->showPrevious();
            vanUpdate();
        });
    }

    // StackView: swipe-driven card stack. StackView is an AdapterViewAnimator:
    // XML children never display (showOnly early-returns without an adapter,
    // AOSP parity) — the cards come from an adapter, like every AOSP demo.
    // The slide-in/out transitions ride the YProgress/XProgress name-form
    // animators (StackView::sliderHolder's private resolver) — this page is
    // their first in-tree runtime exercise.
    StackView* sv = (StackView*)page->findViewById(widgetsDemo::R::id::stack_view);
    TextView* svStatus = (TextView*)page->findViewById(widgetsDemo::R::id::stack_status);
    auto svUpdate = [sv, svStatus, ctx]() {
        if (sv && svStatus) {
            svStatus->setText(ctx->getString(widgetsDemo::R::string::stack_status_fmt,
                    sv->getDisplayedChild() + 1, (int)sizeof(kStackTiles) / (int)sizeof(kStackTiles[0])));
        }
    };
    if (sv) {
        class StackCards : public Adapter {
            Context* mCtx;
        public:
            explicit StackCards(Context* ctx) : mCtx(ctx) {}
            int getCount() const override {
                return (int)(sizeof(kStackTiles) / sizeof(kStackTiles[0]));
            }
            void* getItem(int position) const override {
                return (void*)(long)position;
            }
            View* getView(int position, View* convertView, ViewGroup* parent) override {
                (void)parent;
                TextView* tv = (TextView*)convertView;
                if (tv == nullptr) {
                    tv = new TextView(mCtx);
                    /* StackView rewrites LayoutParams to 0x0 (AOSP parity —
                     * visuals ride the transforms) and measures children
                     * AT_MOST; a content-wrapping size gives that pass real
                     * dimensions to measure (0x0 collapses the perspective
                     * spread to the full surface width). */
                    tv->setLayoutParams(new ViewGroup::LayoutParams(
                            ViewGroup::LayoutParams::WRAP_CONTENT,
                            ViewGroup::LayoutParams::WRAP_CONTENT));
                    /* Full-surface cards like every AOSP StackView usage: the
                     * AT_MOST measure must come out close to childWidth so
                     * the perspective spread stays the default 10% instead
                     * of degenerating to (width - tinyCard). */
                    tv->setMinWidth(1120);
                    tv->setMinHeight(150);
                    tv->setGravity(Gravity::CENTER);
                    tv->setTextColor(0xFFFFFFFF);
                    tv->setTextSize(TypedValue::COMPLEX_UNIT_SP, 18.0f);
                }
                tv->setBackgroundResource(kStackTiles[position]);
                tv->setText(mCtx->getString(kStackCards[position]));
                return tv;
            }
        };
        StackCards* adapter = new StackCards(ctx);
        sv->setAdapter(adapter);
        sv->setTag(View::generateViewId(), adapter,
                   [](void* p) { delete static_cast<StackCards*>(p); });
        sv->updateClickFeedback();
        svUpdate();
        /* AOSP StackView consumes touches itself (tap = performItemClick on
         * the current card, swipe = stack slide), so a plain View click
         * listener never fires; the prev/next buttons drive showPrevious()/
         * showNext() through the AdapterViewAnimator animation path. */
        Button* sb = (Button*)page->findViewById(widgetsDemo::R::id::stack_prev);
        if (sb) sb->setOnClickListener([sv, svUpdate](View&) {
            sv->showPrevious();
            svUpdate();
        });
        sb = (Button*)page->findViewById(widgetsDemo::R::id::stack_next);
        if (sb) sb->setOnClickListener([sv, svUpdate](View&) {
            sv->showNext();
            svUpdate();
        });
    }

    // AdapterViewFlipper: the adapter-driven auto-flipper, and the second
    // runtime consumer of the AdapterViewAnimator window machinery after the
    // StackView cards above (same showOnly -> transformViewForTransition
    // pipeline, base alpha crossfade). autoStart + flipInterval come from the
    // XML attrs, so the flipper self-advances once attached; the buttons ride
    // showPrevious()/showNext() on top of the timer.
    AdapterViewFlipper* avf = (AdapterViewFlipper*)page->findViewById(
            widgetsDemo::R::id::avaflipper);
    TextView* avfStatus = (TextView*)page->findViewById(
            widgetsDemo::R::id::avaflipper_status);
    if (avf) {
        class AvafCards : public Adapter {
            Context* mCtx;
        public:
            explicit AvafCards(Context* ctx) : mCtx(ctx) {}
            int getCount() const override {
                return (int)(sizeof(kStackCards) / sizeof(kStackCards[0]));
            }
            void* getItem(int position) const override {
                return (void*)(long)position;
            }
            View* getView(int position, View* convertView, ViewGroup* parent) override {
                (void)parent;
                TextView* tv = (TextView*)convertView;
                if (tv == nullptr) {
                    tv = new TextView(mCtx);
                    tv->setLayoutParams(new ViewGroup::LayoutParams(
                            ViewGroup::LayoutParams::MATCH_PARENT,
                            ViewGroup::LayoutParams::MATCH_PARENT));
                    tv->setGravity(Gravity::CENTER);
                    tv->setTextColor(0xFFFFFFFF);
                    tv->setTextSize(TypedValue::COMPLEX_UNIT_SP, 18.0f);
                }
                tv->setBackgroundResource(kStackTiles[position]);
                tv->setText(mCtx->getString(kStackCards[position]));
                return tv;
            }
        };
        AvafCards* adapter = new AvafCards(ctx);
        avf->setAdapter(adapter);
        avf->setTag(View::generateViewId(), adapter,
                    [](void* p) { delete static_cast<AvafCards*>(p); });
        auto avfUpdate = [avf, avfStatus, ctx]() {
            if (avfStatus) {
                avfStatus->setText(ctx->getString(widgetsDemo::R::string::avaf_status_fmt,
                        avf->getDisplayedChild() + 1,
                        (int)(sizeof(kStackCards) / sizeof(kStackCards[0]))));
            }
        };
        avfUpdate();
        Button* ab = (Button*)page->findViewById(widgetsDemo::R::id::avaf_prev);
        if (ab) ab->setOnClickListener([avf, avfUpdate](View&) {
            avf->showPrevious();
            avfUpdate();
        });
        ab = (Button*)page->findViewById(widgetsDemo::R::id::avaf_next);
        if (ab) ab->setOnClickListener([avf, avfUpdate](View&) {
            avf->showNext();
            avfUpdate();
        });
    }
}
