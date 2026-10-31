// One-shot hyphenation end-to-end check: a narrow TextView with
// hyphenationFrequency=full must break long English words across lines with a
// visible trailing hyphen. Prints each layout line, then quits.
#include <cdroid.h>
#include <cdlog.h>
#include <widget/textview.h>
using namespace cdroid;

static void dumpLayout(TextView* tv, const char* tag) {
    Layout* layout = tv->getLayout();
    if (layout == nullptr) {
        LOGD("HYPHTEST %s: no layout", tag);
        return;
    }
    CharSequence& text = tv->getText();
    LOGD("HYPHTEST %s: width=%d lines=%d", tag, layout->getWidth(), layout->getLineCount());
    for (int i = 0; i < layout->getLineCount(); i++) {
        const int start = layout->getLineStart(i);
        const int end = layout->getLineVisibleEnd(i);
        std::u16string line = text.subSequence(start, end)->toString()->toUTF16();
        LOGD("HYPHTEST %s line%d: [%s] endHyphenEdit=0x%x", tag, i,
             TextUtils::utf16_utf8(line).c_str(), layout->getEndHyphenEdit(i));
    }
}

int main(int argc, const char* argv[]) {
    App app(argc, argv);

    Window* w = new Window(0, 0, 400, 400);
    TextView* tv = new TextView(&app);  // App is-a Context
    tv->setText(std::string("extraordinary investigation manifestations beautifully demonstrated"));
    tv->setHyphenationFrequency(Layout::HYPHENATION_FREQUENCY_FULL);
    tv->setBreakStrategy(Layout::BREAK_STRATEGY_HIGH_QUALITY);
    tv->setTextLocale(Locale("en", "US"));  // pick the en-US patterns
    tv->setLayoutParams(new ViewGroup::LayoutParams(140, LayoutParams::WRAP_CONTENT));  // narrow: long words must hyphenate
    w->addView(tv);

    // Layout happens on the first traversal; dump after it, then exit.
    tv->post([tv] {
        dumpLayout(tv, "main");
        App::getInstance().exit(0);
    });
    return app.exec();
}
