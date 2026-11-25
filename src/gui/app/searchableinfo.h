#ifndef __SEARCHABLEINFO_H__
#define __SEARCHABLEINFO_H__
#include <core/cdroidefs.h>
#include <string>
/* Minimal port of android.app.SearchableInfo: ONLY the surface SearchView
 * consumes (searchable metadata accessors). The real class (android-36
 * SearchableInfo.java, ~1000 lines) parses the searchable.xml metadata of an
 * activity through PackageManager/ActivityInfo — none of that infrastructure
 * is ported. Every accessor here returns its AOSP default (no metadata), so
 * the voice-search / suggestion-provider / action-key paths through SearchView
 * stay structured and inert until the metadata layer exists. Grow this stub
 * toward the real class as consumers appear; do not treat the defaults as
 * fidelity gaps.
 *
 * Java String null seams: nullable String accessors return the empty string
 * (AOSP checks != null on these — the port checks !empty()). */
namespace cdroid{

class ComponentName;

class CDROID_PUBLIC_API SearchableInfo{
public:
    /* AOSP SearchableInfo.ActionKeyInfo: an action key declared in the
     * searchable's metadata. Nullable members use the empty-string seam. */
    class CDROID_PUBLIC_API ActionKeyInfo{
    public:
        std::string getQueryActionMsg()const{ return {}; }        /* "" == null */
        std::string getSuggestActionMsg()const{ return {}; }      /* "" == null */
        std::string getSuggestActionMsgColumn()const{ return {}; }/* "" == null */
    };

    explicit SearchableInfo(ComponentName* searchActivity);
    ~SearchableInfo();

    int  getSuggestThreshold()const{ return 0; }   /* AOSP default */
    int  getImeOptions()const{ return 0; }         /* AOSP default (IME_NULL) */
    int  getInputType()const{ return 0; }          /* AOSP default */
    std::string getSuggestAuthority()const{ return {}; }  /* "" == null */
    std::string getSuggestSelection()const{ return {}; }  /* "" == null */
    std::string getSuggestPath()const{ return {}; }       /* "" == null */
    int  getHintId()const{ return 0; }             /* 0 == null resource */
    bool getVoiceSearchEnabled()const{ return false; }
    bool getVoiceSearchLaunchWebSearch()const{ return false; }
    bool getVoiceSearchLaunchRecognizer()const{ return false; }
    /* nullptr == no action key declared for this keyCode. */
    const ActionKeyInfo* findActionKey(int keyCode)const;
    ComponentName* getSearchActivity()const;      /* nullable, as declared */
    std::string getSuggestIntentAction()const{ return {}; }  /* "" == null */
    std::string getSuggestIntentData()const{ return {}; }    /* "" == null */
    int  getVoiceLanguageModeId()const{ return 0; }
    int  getVoicePromptTextId()const{ return 0; }
    int  getVoiceLanguageId()const{ return 0; }
    int  getVoiceMaxResults()const{ return 0; }
private:
    ComponentName* mSearchActivity;   /* as declared by the caller (borrowed) */
};

}/*endof namespace*/
#endif/*__SEARCHABLEINFO_H__*/
