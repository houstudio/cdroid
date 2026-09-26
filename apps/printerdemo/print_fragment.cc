/*********************************************************************************
 * PrintFragment — local-file print page: browse the filesystem from $HOME,
 * enter directories, pick a PDF, confirm, and send it through the gated
 * PrinterPortal (PrintManager->bips->IPP, PDF-direct). Rows are built in
 * code on the app's card/row idiom (same as the wifi page's scan list).
 *********************************************************************************/
#include <cdroid.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <transition/slide.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/imageview.h>
#include <app/alertdialog.h>
#include <widget/R.h>
#include "printerportal.h"
#include "R.h"

namespace {

/* Theme-aware text colors: resolve ?android:attr/textColor[Primary|Secondary]
 * against the live theme (AOSP Resources.Theme.obtainStyledAttributes) so the
 * dark theme (AppTheme_Dark) stays readable — hardcoded palette values would
 * vanish on the dark card background. recreate() rebuilds every fragment, so
 * resolving once per onViewCreated tracks theme switches. */
uint32_t themedColor(cdroid::Context& ctx, uint32_t attrId, uint32_t fallback) {
    const uint32_t attrs[2] = {attrId, 0};   // sentinel-terminated
    auto ta = ctx.obtainStyledAttributes(attrs);
    return ta ? ta->getColor(0, fallback) : fallback;
}


std::string parentOf(const std::string& dir) {
    const size_t slash = dir.rfind('/');
    if (slash == std::string::npos) return "/";
    return slash == 0 ? "/" : dir.substr(0, slash);
}

bool isPdfName(const std::string& name) {
    if (name.size() < 4) return false;
    return strcasecmp(name.c_str() + name.size() - 4, ".pdf") == 0;
}

/* Printable set mirrors PrinterPortal::printFile's kindOf(): PDF byte-exact,
 * images and text rendered onto A4 PDF pages before submission. */
bool hasExt(const std::string& name, const char* ext) {
    const size_t n = strlen(ext);
    return name.size() > n && strcasecmp(name.c_str() + name.size() - n, ext) == 0;
}

bool isPrintableName(const std::string& name) {
    if (isPdfName(name)) return true;
    static const char* kExts[] = {
        ".png", ".jpg", ".jpeg", ".bmp", ".webp", ".gif",
        ".txt", ".log", ".md", ".c", ".h", ".hpp", ".cc", ".cpp", ".hxx",
        ".java", ".py", ".xml", ".json", ".ini", ".conf", ".sh", ".cmake", ".mk",
    };
    for (const char* ext : kExts) {
        if (hasExt(name, ext)) return true;
    }
    return false;
}

/* Row detail tag: which pipeline the file takes. */
const char* typeLabelOf(const std::string& name) {
    if (isPdfName(name)) return "PDF";
    static const char* kImages[] = {".png", ".jpg", ".jpeg", ".bmp", ".webp", ".gif"};
    for (const char* ext : kImages) {
        if (hasExt(name, ext)) return "图片";
    }
    return "文本";
}

std::string humanSize(off_t bytes) {
    char buf[32];
    if (bytes >= 1024 * 1024) {
        snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
    } else if (bytes >= 1024) {
        snprintf(buf, sizeof(buf), "%.1f KB", bytes / 1024.0);
    } else {
        snprintf(buf, sizeof(buf), "%lld B", (long long)bytes);
    }
    return buf;
}

}  // namespace

// ---------------------------------------------------------------------------
class PrintFragment : public cdroid::Fragment{
    std::string mDir;
    cdroid::LinearLayout* mList = nullptr;
    cdroid::TextView* mPath = nullptr;
    uint32_t mColorPrimary = 0xFF28303A;    // light-theme fallbacks; re-resolved
    uint32_t mColorSecondary = 0xFF8A929C;  // from the live theme on view-created
    // Dialog outlives the fragment: every posted callback re-checks this
    // before touching members (wifi_fragment's belt-and-suspenders pattern).
    std::shared_ptr<std::atomic<bool>> mAlive = std::make_shared<std::atomic<bool>>(false);

public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::START));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::START));
    }

    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(printerdemo::R::layout::fragment_print, container, false);
    }

    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        mAlive->store(true);
        if (cdroid::Context* ctx = getContext()) {
            mColorPrimary = themedColor(*ctx, cdroid::R::attr::textColorPrimary, mColorPrimary);
            mColorSecondary = themedColor(*ctx, cdroid::R::attr::textColorSecondary, mColorSecondary);
        }
        mPath = (cdroid::TextView*)view->findViewById(printerdemo::R::id::print_path);
        mList = (cdroid::LinearLayout*)view->findViewById(printerdemo::R::id::list_files);
        const char* home = getenv("HOME");
        mDir = (home != nullptr && *home) ? home : "/";
        reload();
    }

    void onDestroyView() override{
        mAlive->store(false);
        cdroid::Fragment::onDestroyView();
    }

private:
    /* One list row: icon + name (+ right-aligned detail). */
    cdroid::View* addRow(int iconId, const std::string& name, const std::string& detail) {
        namespace R = printerdemo::R;
        cdroid::Context* ctx = getContext();
        cdroid::LinearLayout* row = new cdroid::LinearLayout(ctx);
        row->setOrientation(cdroid::LinearLayout::HORIZONTAL);
        row->setGravity(cdroid::Gravity::CENTER_VERTICAL);
        row->setPadding(0, 8, 0, 8);
        cdroid::ImageView* icon = new cdroid::ImageView(ctx);
        icon->setImageDrawable(ctx->getDrawable(iconId));
        row->addView(icon, new cdroid::LinearLayout::LayoutParams(26, 26));
        cdroid::TextView* title = new cdroid::TextView(ctx);
        title->setText(name);
        title->setTextSize(14);
        title->setTextColor(mColorPrimary);
        title->setSingleLine(true);
        cdroid::LinearLayout::LayoutParams* titleLp =
                new cdroid::LinearLayout::LayoutParams(0, cdroid::ViewGroup::LayoutParams::WRAP_CONTENT, 1);
        titleLp->leftMargin = 12;
        titleLp->rightMargin = 8;
        row->addView(title, titleLp);
        if (!detail.empty()) {
            cdroid::TextView* size = new cdroid::TextView(ctx);
            size->setText(detail);
            size->setTextSize(12);
            size->setTextColor(mColorSecondary);
            row->addView(size, new cdroid::LinearLayout::LayoutParams(
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT,
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        mList->addView(row, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        row->setClickable(true);   // XML cards carry android:clickable; match it
        row->setFocusable(true);   // explicitly for code-built rows
        return row;
    }

    void addHint(const std::string& text) {
        namespace R = printerdemo::R;
        cdroid::TextView* tv = new cdroid::TextView(getContext());
        tv->setText(text);
        tv->setTextSize(13);
        tv->setTextColor(mColorSecondary);
        tv->setPadding(12, 10, 12, 10);
        mList->addView(tv, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
    }

    void reload() {
        namespace R = printerdemo::R;
        if (mPath != nullptr) mPath->setText(mDir);
        if (mList == nullptr) return;
        mList->removeAllViews();

        if (mDir != "/") {
            cdroid::View* up = addRow(R::drawable::ic_home, "..", "上一级");
            up->setOnClickListener([this](cdroid::View&) {
                mDir = parentOf(mDir);
                reload();
            });
        }

        DIR* dir = opendir(mDir.c_str());
        if (dir == nullptr) {
            addHint("无法打开目录: " + mDir);
            return;
        }
        std::vector<std::string> dirs;
        std::vector<std::pair<std::string, off_t>> pdfs;
        const struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            const std::string name = entry->d_name;
            if (name == "." || name == "..") continue;
            struct stat st;
            const std::string full = mDir == "/" ? "/" + name : mDir + "/" + name;
            if (stat(full.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) {
                dirs.push_back(name);
            } else if (S_ISREG(st.st_mode) && isPrintableName(name)) {
                pdfs.emplace_back(name, st.st_size);
            }
        }
        closedir(dir);
        std::sort(dirs.begin(), dirs.end());
        std::sort(pdfs.begin(), pdfs.end(),
                [](const std::pair<std::string, off_t>& a, const std::pair<std::string, off_t>& b) {
                    return a.first < b.first;
                });

        for (const std::string& name : dirs) {
            const std::string child = mDir == "/" ? "/" + name : mDir + "/" + name;
            cdroid::View* row = addRow(R::drawable::ic_chevron, name + "/", "");
            row->setOnClickListener([this, child](cdroid::View&) {
                mDir = child;
                reload();
            });
        }
        for (const auto& pdf : pdfs) {
            cdroid::View* row = addRow(R::drawable::ic_doc_green, pdf.first,
                std::string(humanSize(pdf.second)) + " · " + typeLabelOf(pdf.first));
            const std::string full = mDir == "/" ? "/" + pdf.first : mDir + "/" + pdf.first;
            const off_t size = pdf.second;
            row->setOnClickListener([this, alive = mAlive, full, name = pdf.first, size](cdroid::View&) {
                if (alive->load()) confirmPrint(full, name, size);
            });
        }
        if (dirs.empty() && pdfs.empty()) addHint("当前目录没有可打印的文件（PDF / 图片 / 文本）");
    }

    void confirmPrint(const std::string& path, const std::string& name, off_t size) {
        cdroid::Context* ctx = getContext();
        if (ctx == nullptr) return;
        cdroid::AlertDialog::Builder(ctx)
                .setTitle("打印 " + name)
                .setMessage(humanSize(size) + "\n将通过默认打印机 (IPP) 直接打印")
                .setPositiveButton("打印", [this, alive = mAlive, path](cdroid::DialogInterface&, int) {
                    /* The dialog outlives the fragment: re-check aliveness. */
                    if (!alive->load() || getContext() == nullptr) return;
                    if (printerdemo::PrinterPortal::printFile(*getContext(), path)) {
                        cdroid::Toast::makeText(getContext(), "已提交打印")->show();
                    } else {
                        cdroid::Toast::makeText(getContext(),
                                "未发现可用打印机（mDNS 无应答）")->show();
                    }
                })
                .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {})
                .show();
    }
};
REGISTER_FRAGMENT(PrintFragment);
