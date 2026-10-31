/* AutoCompleteTextView sample — AOSP javadoc's countries example, on both
 * build paths: the upper field comes from XML (auto_complete_list.xml,
 * android:completionThreshold="1" proves attribute parsing) and the lower
 * one is code-constructed (default threshold 2) with a Validator that fixes
 * focus-loss garbage. ESC plays BACK in the X11 backend (drop-down close). */
#include <cdroid.h>
#include <cdlog.h>
#include <widget/autocompletetextview.h>
#include <widget/adapter.h>
#include <widget/internal_R.h>
using namespace cdroid;

class CountryValidator : public AutoCompleteTextView::Validator {
public:
    bool isValid(const std::string& text) const override {
        for (const char* c : COUNTRIES) {
            if (text == c) return true;
        }
        return false;
    }
    std::string fixText(const std::string&) const override {
        return std::string(); // wipe invalid input
    }
    static const char* COUNTRIES[5];
};
const char* CountryValidator::COUNTRIES[5] = {"Belgium", "France", "Italy", "Germany", "Spain"};

int main(int argc, const char* argv[]) {
    App app(argc, argv);
    /* The javadoc layout (auto_complete_list.xml) backgrounds its container
     * with @android:drawable/edit_text — the SDK-1.0 light-gray edit box,
     * light in ANY theme. Under the dark default theme the white primary
     * text lands on that light box and reads as "text == background".
     * Present the sample in the light context the layout was drawn for. */
    app.setTheme(cdroid::internal::R::style::Theme_Material_Light);
    Window* w = new Window(0, 0, -1,-1);

    LinearLayout* root = new LinearLayout(&app);
    root->setOrientation(LinearLayout::VERTICAL);
    w->addView(root);

    TextView* caption1 = new TextView(&app);
    caption1->setText("XML path (completionThreshold=1)");
    root->addView(caption1);

    /* --- XML path: framework layout with <AutoCompleteTextView> tag ------- */
    View* xml = LayoutInflater::from(&app)->inflate(cdroid::internal::R::layout::auto_complete_list, nullptr);
    root->addView(xml);
    AutoCompleteTextView* fromXml = dynamic_cast<AutoCompleteTextView*>(xml->findViewById(cdroid::internal::R::id::edit));
    LOGD("XML field threshold=%d (expect 1)", fromXml ? fromXml->getThreshold() : -1);

    auto* adapter1 = new ArrayAdapter<std::string>(&app, cdroid::internal::R::layout::simple_dropdown_item_1line, 0);
    for (const char* c : CountryValidator::COUNTRIES) adapter1->add(c);
    fromXml->setAdapter(adapter1);
    fromXml->setOnItemClickListener([](AdapterView&, View&, int position, long) {
        LOGD("XML field completed item %d", position);
    });

    TextView* caption2 = new TextView(&app);
    caption2->setText("Code path (default threshold=2, validator wipes garbage)");
    root->addView(caption2);

    /* --- code path: default style, threshold 2, validator on focus loss --- */
    auto* fromCode = new AutoCompleteTextView(&app);
    root->addView(fromCode, new LinearLayout::LayoutParams(LayoutParams::MATCH_PARENT, LayoutParams::WRAP_CONTENT));
    auto* adapter2 = new ArrayAdapter<std::string>(&app, cdroid::internal::R::layout::simple_dropdown_item_1line, 0);
    for (const char* c : CountryValidator::COUNTRIES) adapter2->add(c);
    fromCode->setAdapter(adapter2);
    fromCode->setCompletionHint("pick a country");
    fromCode->setValidator(new CountryValidator()); // borrowed, lives for the process
    fromCode->setOnDismissListener([]() { LOGD("code field drop-down dismissed"); });

    /* Seed both fields so the text color is visible the moment the sample
     * opens (no typing needed). setText(text, false) = AOSP's no-filter
     * variant: no completion round, no drop-down on launch. "Bel" invites
     * continuing to "Belgium" through the dropdown; "Belgium" is validator-
     * clean for the focus-loss wipe demo. */
    fromXml->setText("Bel", false);
    fromCode->setText("Belgium", false);

    app.exec();
}
