#include <content/intent.h>
#include <core/context.h>
#include <core/uri.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <utility>
namespace cdroid{

Intent::Intent() {
    setParcelName("android.content.Intent");
    mData=nullptr;
}

Intent::Intent(const Intent& o):Intent(o,COPY_MODE_ALL){
}

Intent::Intent(const Intent& o, int copyMode) {
    setParcelName("android.content.Intent");
    mAction = o.mAction;
    // android-36 :7931: the identifier always copies (all copy modes).
    mIdentifier = o.mIdentifier;
    // DEEP copy: ~Intent deletes mData, so a shallow copy double-frees any
    // Uri-bearing Intent (copy, assign, cloneFilter's COPY_MODE_FILTER and
    // nested selector copies all alias). operator='s copy-and-swap relies on
    // this too. Uri is abstract with concrete-subclass state behind virtual
    // getters - rebuild via the string form (AOSP Uri is immutable, so
    // toString round-trips through Uri::parse losslessly for every concrete
    // subclass the port carries).
    mData = o.mData ? Uri::parse(o.mData->toString()) : nullptr;
    mType = o.mType;
    mPackage = o.mPackage;
    mComponent = o.mComponent;

    mCategories = o.mCategories;

    if(copyMode != COPY_MODE_FILTER){
        mFlags = o.mFlags;
        // android-36 :7948 carries mExtendedFlags on copy (the old comment
        // claimed otherwise and cited the identifier line — review 3c m4).
        mExtendedFlags = o.mExtendedFlags;
        mContentUserHint = o.mContentUserHint;
        mLaunchToken = o.mLaunchToken;
        mSourceBounds = o.mSourceBounds;
        if(o.mSelector) mSelector = new Intent(*o.mSelector);
        if(copyMode != COPY_MODE_HISTORY){
            if(o.mExtras) mExtras = new Bundle(*o.mExtras);
            if(o.mClipData) mClipData = o.mClipData;
        }
    }
}


Intent* Intent::cloneFilter() {
    return new Intent(*this, COPY_MODE_FILTER);
}

Intent::Intent(const std::string& action) {
    setParcelName("android.content.Intent");
    mData = nullptr;
    setAction(action);
}

Intent::Intent(const std::string& action, Uri* uri) {
    setParcelName("android.content.Intent");
    setAction(action);
    mData = uri;
}
 
/*Intent::Intent(Context* packageContext, Class<?> cls) {
    mComponent = new ComponentName(packageContext, cls);
}

Intent::Intent(std::string action, Uri uri,Context* packageContext, Class<?> cls) {
    setAction(action);
    mData = uri;
    mComponent = new ComponentName(packageContext, cls);
}

Intent* Intent::makeMainActivity(ComponentName mainActivity) {
    Intent* intent = new Intent(ACTION_MAIN);
    intent->setComponent(mainActivity);
    intent->addCategory(CATEGORY_LAUNCHER);
    return intent;
}*/

Intent::~Intent(){
    delete mData;
    delete mExtras;
    delete mSelector;
    // mClipData: forward-declared (incomplete type); rarely used + ownership ambiguous → not deleted
    // (stays nullptr unless setClipData is called; acceptable potential leak for an edge-case field).
}

Intent& Intent::operator=(const Intent& o){
    if(this != &o){
        Intent tmp(o);  // copy-and-swap: copy ctor handles deep copy, tmp dtor frees old
        std::swap(mAction, tmp.mAction);
        // the identifier and extended flags always copy, like the copy
        // ctor (android-36 :7931/:7948 — review 3c m4).
        std::swap(mIdentifier, tmp.mIdentifier);
        std::swap(mExtendedFlags, tmp.mExtendedFlags);
        std::swap(mData, tmp.mData);
        std::swap(mType, tmp.mType);
        std::swap(mPackage, tmp.mPackage);
        std::swap(mComponent, tmp.mComponent);
        std::swap(mCategories, tmp.mCategories);
        std::swap(mFlags, tmp.mFlags);
        std::swap(mExtras, tmp.mExtras);
        std::swap(mSourceBounds, tmp.mSourceBounds);
        std::swap(mSelector, tmp.mSelector);
        std::swap(mClipData, tmp.mClipData);
        std::swap(mContentUserHint, tmp.mContentUserHint);
        std::swap(mLaunchToken, tmp.mLaunchToken);
    }
    return *this;
}

Intent* Intent::makeMainSelectorActivity(const std::string& selectorAction,const std::string& selectorCategory) {
    Intent* intent = new Intent(ACTION_MAIN);
    intent->addCategory(CATEGORY_LAUNCHER);
    Intent* selector = new Intent();
    selector->setAction(selectorAction);
    selector->addCategory(selectorCategory);
    intent->setSelector(selector);
    return intent;
}

/*Intent* Intent::makeRestartActivityTask(ComponentName mainActivity) {
    Intent* intent = makeMainActivity(mainActivity);
    intent->addFlags(Intent::FLAG_ACTIVITY_NEW_TASK | Intent::FLAG_ACTIVITY_CLEAR_TASK);
    return intent;
}*/

/*android-36 Intent.decodeInteger — Integer.decode semantics: optional sign,
 * decimal / "0x"/"0X"/#-prefixed hex / leading-0 octal. A magnitude that
 * fits unsigned 32-bit narrows to int (parseInt wraps, e.g. 0x90000000);
 * anything wider throws (NumberFormatException ⇔ std::out_of_range).*/
static int decodeInteger(const std::string& valueString) {
    // android-36 Intent.decodeInteger = Integer.decode with ONE fallback:
    // a LOWERCASE "0x" magnitude beyond the signed int range wraps as
    // unsigned (toUriInner emits "0x"+toHexString, e.g. 0x90000000).
    // "0X"/"#"-prefixed over-range forms throw like decode; whitespace or
    // a misplaced sign throws; a leading sign is allowed.
    bool negative = false;
    size_t pos = 0;
    if (pos < valueString.size() && (valueString[pos] == '-' || valueString[pos] == '+')) {
        negative = valueString[pos] == '-';
        pos++;
    }
    int base = 10;
    std::string s = valueString.substr(pos);
    if (s.compare(0,2,"0x")==0 || s.compare(0,2,"0X")==0) {
        base = 16;
        s = s.substr(2);
    } else if (!s.empty() && s[0]=='#') {
        base = 16;
        s = s.substr(1);
    } else if (s.size() > 1 && s[0]=='0') {
        base = 8;
        s = s.substr(1);
    }
    if (s.empty() || s.find_first_of(" \t\v\f\r\n") != std::string::npos) {
        throw std::invalid_argument("decodeInteger: " + valueString);
    }
    size_t idx = 0;
    const unsigned long v = std::stoul(s, &idx, base);
    if (idx != s.size()) {
        throw std::invalid_argument("decodeInteger: " + valueString);
    }
    // Integer.decode's signed range first...
    if (!negative && v <= 0x7FFFFFFFUL) return static_cast<int>(v);
    if (negative && v <= 0x80000000UL) return static_cast<int>(0UL - v);
    // ...then the lowercase-0x unsigned wrap fallback (android-36 :8611).
    if (!negative && valueString.compare(0,2,"0x")==0 && v <= 0xFFFFFFFFUL) {
        return static_cast<int>(static_cast<unsigned int>(v));
    }
    throw std::out_of_range("decodeInteger: " + valueString);
}

Intent* Intent::parseUri(const std::string& uri,int flags) {
    int i = 0;
    // AOSP uri.startsWith("android-app:") — std::string::compare returns 0 on match.
    bool androidApp = uri.compare(0,12,"android-app:") == 0;

    // Validate intent scheme if requested.
    if ((flags&(URI_INTENT_SCHEME|URI_ANDROID_APP_SCHEME)) != 0) {
        // AOSP: !uri.startsWith("intent:") — fire only for foreign schemes
        // (compare != 0); a real intent:/android-app: URI falls through.
        if (uri.compare(0,7,"intent:") != 0 && !androidApp) {
            Intent* intent = new Intent(ACTION_VIEW);
            intent->setData(Uri::parse(uri));
            return intent;
        }
    }

    i = uri.find_last_of("#");
    // simple case
    if (i == std::string::npos) {
        if (!androidApp) {
            return new Intent(ACTION_VIEW, Uri::parse(uri));
        }

    // old format Intent URI
    } else if (uri.compare(i,8,"#Intent;")) {
        if (!androidApp) {
            return getIntentOld(uri, flags);
        } else {
            i = -1;
        }
    }

    // new format
    Intent* intent = new Intent(ACTION_VIEW);
    Intent* baseIntent = intent;
    bool parseArmed = true;
    // On a throwing leg (unknown EXTRA type / integer decode ⇔ Java
    // URISyntaxException) the half-built tree has no owner: free the base
    // and any not-yet-attached selector before the rethrow (AOSP: GC).
    struct ParseGuard {
        Intent* base; Intent*& cur; bool& armed;  // cur by reference: after
        // the SEL tail rebases `intent = baseIntent` (ownership of the
        // selector handed to the base), the guard must SEE the rebase or a
        // later throwing leg (android-app short data) double-frees the
        // attached selector (reviewer 3c).
        ~ParseGuard() {
            if (armed) {
                delete base;
                if (cur != base) delete cur;
            }
        }
    } parseGuard{baseIntent, intent, parseArmed};
    bool explicitAction = false;
    bool inSelector = false;

    // fetch data part, if present
    std::string scheme;
    std::string data;
    if (i >= 0) {
        data = uri.substr(0, i);
        i += 8; // length of "#Intent;"
    } else {
        data = uri;
    }

    // loop over contents of Intent, all name=value;
    while (i >= 0 && uri.compare(i,3,"end")) {
        int eq = uri.find('=', i);
        if (eq < 0) eq = i-1;
        int semi = uri.find(';', i);
        if (semi < 0) {
            // android-36: URISyntaxException "uri end not found" — without
            // the guard i = semi + 1 wraps back to 0 and the loop rescans
            // the URI forever (review 3c M1).
            throw std::logic_error("uri end not found");
        }
        std::string value = eq < semi ? Uri::decode(uri.substr(eq + 1, semi - (eq + 1))) : "";

        // action
        if (uri.compare(i,7,"action=")==0) {
            intent->setAction(value);
            if (!inSelector) {
                explicitAction = true;
            }
        }
        // categories
        else if (uri.compare(i,9,"category=")==0) {
            intent->addCategory(value);
        }
        // type
        else if (uri.compare(i,5,"type=")==0) {
            intent->mType = value;
        }
        // identifier
        else if (uri.compare(i,11,"identifier=")==0) {
            intent->mIdentifier = value;
        }
        // launch flags
        else if (uri.compare(i,12,"launchFlags=")==0) {
            intent->mFlags = decodeInteger(value);
            if ((flags& URI_ALLOW_UNSAFE) == 0) {
                intent->mFlags &= ~IMMUTABLE_FLAGS;
            }
        }
        // extended flags
        else if (uri.compare(i,20,"extendedLaunchFlags=")==0) {
            intent->mExtendedFlags = decodeInteger(value);
        }
        // package
        else if (uri.compare(i,8,"package=")==0) {
            intent->mPackage = value;
        }
        // component
        else if (uri.compare(i,10,"component=")==0) {
            intent->mComponent = ComponentName::unflattenFromString(value);
        }
        // scheme
        else if (uri.compare(i,7,"scheme=")==0) {
            if (inSelector) {
                intent->setDataInternal(Uri::parse(value + ":"));
            } else {
                scheme = value;
            }
        }
        // source bounds
        else if (uri.compare(i,13,"sourceBounds=")==0) {
            //intent.mSourceBounds = Rect.unflattenFromString(value);
        }
        // selector
        else if (semi == (i+3) && uri.compare(i,3,"SEL")==0) {
            intent = new Intent();
            inSelector = true;
        } else {//extra
            std::string key = Uri::decode(uri.substr(i + 2, eq - (i + 2)));
            // create Bundle if it doesn't already exist
            if (intent->mExtras == nullptr) intent->mExtras = new Bundle();
            Bundle* b = intent->mExtras;
            // add EXTRA
            if      (uri.compare(i,2,"S.")==0) b->putString(key, value);
            else if (uri.compare(i,2,"B.")==0) b->putBoolean(key, value.size()&&(value[0]=='t'||value[0]=='T'));//Boolean.parseBoolean(value));
            else if (uri.compare(i,2,"b.")==0) b->putByte(key, static_cast<char>(std::stoi(value)));//Byte.parseByte(value));
            else if (uri.compare(i,2,"c.")==0) b->putChar(key, value.at(0));
            else if (uri.compare(i,2,"d.")==0) b->putDouble(key, std::stod(value));//Double.parseDouble(value));
            else if (uri.compare(i,2,"f.")==0) b->putFloat(key, std::stof(value));//Float.parseFloat(value));
            else if (uri.compare(i,2,"i.")==0) b->putInt(key, std::stoi(value));//Integer.parseInt(value));
            else if (uri.compare(i,2,"l.")==0) b->putLong(key, std::stol(value));//Long.parseLong(value));
            else if (uri.compare(i,2,"s.")==0) b->putShort(key, std::stoi(value));//Short.parseShort(value));
            else throw std::logic_error("unknown EXTRA type");//URISyntaxException(uri, "unknown EXTRA type", i);
        }

        // move to the next item
        i = semi + 1;
    }

    if (inSelector) {
        // The Intent had a selector; fix it up.
        if (baseIntent->mPackage.empty()) {
            baseIntent->setSelector(intent);
        } else {
            // AOSP drops the selector when the base carries a package (GC
            // reclaims it); the port owns it - free it here or it leaks on
            // both the success path and a later throwing leg (reviewer 3c).
            delete intent;
        }
        intent = baseIntent;
    }

    if (!data.empty()) {
        if (data.compare(0,7,"intent:")==0) {
            data = data.substr(7);
            if (!scheme.empty()) {
                data = scheme + ':' + data;
            }
        } else if (data.compare(0,12,"android-app:")==0) {
            if (data.at(12) == '/' && data.at(13) == '/') {
                // Correctly formed android-app, first part is package name.
                int end = data.find('/', 14);
                if (end < 0) {
                    // All we have is a package name.
                    intent->mPackage = Uri::decodeIfNeeded(data.substr(14));
                    if (!explicitAction) {
                        intent->setAction(ACTION_MAIN);
                    }
                    data = "";
                } else {
                    // Target the Intent at the given package name always.
                    std::string authority;
                    intent->mPackage = Uri::decodeIfNeeded(data.substr(14, end-14));
                    int newEnd;
                    if ((end+1) < data.length()) {
                        if ((newEnd=data.find('/', end+1)) !=std::string::npos) {
                            // Found a scheme, remember it.
                            scheme = Uri::decodeIfNeeded(data.substr(end+1, newEnd-end-1));
                            end = newEnd;
                            if (end < data.length() && (newEnd=data.find('/', end+1)) >= 0) {
                                // Found a authority, remember it.
                                authority = Uri::decodeIfNeeded(data.substr(end+1, newEnd-end-1));
                                end = newEnd;
                            }
                        } else {
                            // All we have is a scheme.
                            scheme = Uri::decodeIfNeeded(data.substr(end+1));
                        }
                    }
                    if (scheme.empty()) {
                        // If there was no scheme, then this just targets the package.
                        if (!explicitAction) {
                            intent->setAction(ACTION_MAIN);
                        }
                        data = "";
                    } else if (authority.empty()) {
                        data = scheme + ":";
                    } else {
                        data = scheme + "://" + authority + data.substr(end);
                    }
                }
            } else {
                data = "";
            }
        }

        if (data.length() > 0) {
            intent->setDataInternal(Uri::parse(data));
        }
    }

    parseArmed = false;
    return intent;
}

Intent* Intent::getIntent(const std::string& uri) {
    // android-36 :8178 — deprecated parseUri(uri, 0) wrapper.
    return parseUri(uri, 0);
}

Intent* Intent::getIntentOld(const std::string& uri) {
    return getIntentOld(uri, 0);
}

Intent* Intent::getIntentOld(const std::string& uri, int flags) {
    Intent* intent = nullptr;
    bool armed = false;
    // On a throwing leg (stoi/logic_error ⇔ Java URISyntaxException) the
    // half-built intent has no owner; free it before the rethrow (AOSP
    // leaks nothing under GC).
    struct IntentGuard {
        Intent*& owned; bool& armed;
        ~IntentGuard() { if (armed) delete owned; }
    } intentGuard{intent, armed};

    // AOSP works in plain ints (lastIndexOf's -1 ⇔ npos here); the size_t
    // auto made the categories loop compare against int(-1) promoted to
    // SIZE_MAX and spin forever on a missing ')' (review 3c M2).
    int i = (int)uri.find_last_of('#');
    if (i >= 0) {
        std::string action;
        int intentFragmentStart = i;
        bool isIntentFragment = false;

        i++;

        if (uri.compare(i,7, "action(")==0) {
            isIntentFragment = true;
            i += 7;
            int j = uri.find(')', i);
            action = uri.substr(i, j-i);
            i = j + 1;
        }

        intent = new Intent(action);
        armed = true;

        if (uri.compare(i,11, "categories(")==0) {
            isIntentFragment = true;
            i += 11;
            int j = uri.find(')', i);
            while (i < j) {
                int sep = uri.find('!', i);
                if (sep < 0 || sep > j) sep = j;
                if (i < sep) {
                    intent->addCategory(uri.substr(i, sep-i));
                }
                i = sep + 1;
            }
            i = j + 1;
        }

        if (uri.compare(i,5,"type(")==0) {
            isIntentFragment = true;
            i += 5;
            int j = uri.find(')', i);
            intent->mType = uri.substr(i, j-i);
            i = j + 1;
        }

        if (uri.compare(i,12,"launchFlags(")==0) {
            isIntentFragment = true;
            i += 12;
            int j = uri.find(')', i);
            intent->mFlags = decodeInteger(uri.substr(i, j-i));//Integer.decode
            if ((flags& URI_ALLOW_UNSAFE) == 0) {
                intent->mFlags &= ~IMMUTABLE_FLAGS;
            }
            i = j + 1;
        }

        if (uri.compare(i,10, "component(")==0) {
            isIntentFragment = true;
            i += 10;
            int j = uri.find(')', i);
            int sep = uri.find('!', i);
            if (sep >= 0 && sep < j) {
                std::string pkg = uri.substr(i, sep-i);
                std::string cls = uri.substr(sep + 1, j-sep-1);
                intent->mComponent = ComponentName(pkg, cls);
            }
            i = j + 1;
        }

        if (uri.compare(i,7,"extras(")==0) {
            isIntentFragment = true;
            i += 7;

            const int closeParen = uri.find(')', i);
            if (closeParen == -1) throw std::logic_error("EXTRA missing trailing ')'");//new URISyntaxException(uri,"EXTRA missing trailing ')'", i);

            while (i < closeParen) {
                // fetch the key value
                int j = uri.find('=', i);
                if (j <= i + 1 || i >= closeParen) {
                    throw std::logic_error("EXTRA missing '='");//new URISyntaxException(uri, "EXTRA missing '='", i);
                }
                char type = uri.at(i);
                i++;
                std::string key = uri.substr(i, j-i);
                i = j + 1;

                // get type-value
                j = uri.find('!', i);
                if (j == -1 || j >= closeParen) j = closeParen;
                if (i >= j) throw std::logic_error("EXTRA missing '!'");//new URISyntaxException(uri, "EXTRA missing '!'", i);
                std::string value = uri.substr(i, j-i);
                i = j;

                // create Bundle if it doesn't already exist
                if (intent->mExtras == nullptr) intent->mExtras = new Bundle();

                // add item to bundle
                try {
                    switch (type) {
                        case 'S':
                            intent->mExtras->putString(key, Uri::decode(value));
                            break;
                        case 'B':
                            intent->mExtras->putBoolean(key, value.size()&&(value[0]=='T'||value[0]=='t'));//Boolean.parseBoolean(value));
                            break;
                        case 'b':
                            intent->mExtras->putByte(key, static_cast<int8_t>(std::stoi(value)));//Byte.parseByte(value));
                            break;
                        case 'c':
                            intent->mExtras->putChar(key, Uri::decode(value).at(0));
                            break;
                        case 'd':
                            intent->mExtras->putDouble(key, std::stod(value));//Double.parseDouble(value));
                            break;
                        case 'f':
                            intent->mExtras->putFloat(key, std::stof(value));//Float.parseFloat(value));
                            break;
                        case 'i':
                            intent->mExtras->putInt(key, std::stoi(value));//Integer.parseInt(value));
                            break;
                        case 'l':
                            intent->mExtras->putLong(key, std::stoll(value));//Long.parseLong(value));
                            break;
                        case 's':
                            intent->mExtras->putShort(key, static_cast<short>(std::stoi(value)));//Short.parseShort(value));
                            break;
                        default:
                            throw std::logic_error("EXTRA has unknown type");//new URISyntaxException(uri, "EXTRA has unknown type", i);
                    }
                } catch (std::invalid_argument& e) {
                    // AOSP Intent.java:8576: catch (NumberFormatException e)
                    //   -> throw new URISyntaxException(uri, "EXTRA value can't be parsed", i)
                    // std::sto* throws invalid_argument for a malformed value (the
                    // NumberFormatException analog); rethrow as the parse failure the
                    // caller expects, not a silent skip.
                    throw std::logic_error("EXTRA value can't be parsed");
                } catch (std::out_of_range& e) {
                    // std::stoll/stoi second failure mode (value out of range) —
                    // Java's parse overflows into NumberFormatException too.
                    throw std::logic_error("EXTRA value can't be parsed");
                }

                char ch = uri.at(i);
                if (ch == ')') break;
                if (ch != '!') throw std::logic_error("EXTRA missing '!'");//new URISyntaxException(uri, "EXTRA missing '!'", i);
                i++;
            }
        }

        if (isIntentFragment) {
            intent->setDataInternal(Uri::parse(uri.substr(0, intentFragmentStart)));
        } else {
            intent->setDataInternal(Uri::parse(uri));
        }

        if (intent->mAction.empty()) {
            // By default, if no action is specified, then use VIEW.
            intent->mAction = ACTION_VIEW;
        }

    } else {
        intent = new Intent(ACTION_VIEW, Uri::parse(uri));
    }

    armed = false;
    return intent;
}

// android-36 Intent.createChooser (Intent.java:1429-1486): the chooser
// wraps the target as EXTRA_INTENT with the optional EXTRA_TITLE. The
// IntentSender third arm (EXTRA_CHOSEN_COMPONENT_INTENT_SENDER) waits on
// the sender face; the CTS's PM line stays the honest gap.
Intent* Intent::createChooser(Intent* target, const std::string& title) {
    Intent* intent = new Intent(std::string(ACTION_CHOOSER));
    intent->putExtra(EXTRA_INTENT, (Parcelable*)target);
    if (!title.empty()) {
        intent->putExtra(EXTRA_TITLE, title);
    }
    return intent;
}

#if 0
interface CommandOptionHandler {
    bool handleOption(std::string opt, ShellCommand cmd);
}

Intent* Intent::parseCommandArgs(ShellCommand cmd, CommandOptionHandler optionHandler){
    Intent intent = new Intent();
    Intent baseIntent = intent;
    bool hasIntentInfo = false;

    Uri data = null;
    std::string type = null;

    std::string opt;
    while ((opt=cmd.getNextOption()) != nullptr) {
        switch (opt) {
            case "-a":
                intent.setAction(cmd.getNextArgRequired());
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
                break;
            case "-d":
                data = Uri.parse(cmd.getNextArgRequired());
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
                break;
            case "-t":
                type = cmd.getNextArgRequired();
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
                break;
            case "-c":
                intent.addCategory(cmd.getNextArgRequired());
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
                break;
            case "-e":
            case "--es": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                intent.putExtra(key, value);
            }
            break;
            case "--esn": {
                std::string key = cmd.getNextArgRequired();
                intent.putExtra(key, (std::string) nullptr);
            }
            break;
            case "--ei": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                intent.putExtra(key, Integer.decode(value));
            }
            break;
            case "--eu": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                intent.putExtra(key, Uri.parse(value));
            }
            break;
            case "--ecn": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                ComponentName cn = ComponentName.unflattenFromString(value);
                if (cn == nullptr)
                    throw new IllegalArgumentException("Bad component name: " + value);
                intent.putExtra(key, cn);
            }
            break;
            case "--eia": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                int[] list = new int[strings.length];
                for (int i = 0; i < strings.length; i++) {
                    list[i] = Integer.decode(strings[i]);
                }
                intent.putExtra(key, list);
            }
            break;
            case "--eial": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                ArrayList<Integer> list = new ArrayList<>(strings.length);
                for (int i = 0; i < strings.length; i++) {
                    list.add(Integer.decode(strings[i]));
                }
                intent.putExtra(key, list);
            }
            break;
            case "--el": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                intent.putExtra(key, Long.valueOf(value));
            }
            break;
            case "--ela": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                long[] list = new long[strings.length];
                for (int i = 0; i < strings.length; i++) {
                    list[i] = Long.valueOf(strings[i]);
                }
                intent.putExtra(key, list);
                hasIntentInfo = true;
            }
            break;
            case "--elal": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                ArrayList<Long> list = new ArrayList<>(strings.length);
                for (int i = 0; i < strings.length; i++) {
                    list.add(Long.valueOf(strings[i]));
                }
                intent.putExtra(key, list);
                hasIntentInfo = true;
            }
            break;
            case "--ef": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                intent.putExtra(key, Float.valueOf(value));
                hasIntentInfo = true;
            }
            break;
            case "--efa": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                float[] list = new float[strings.length];
                for (int i = 0; i < strings.length; i++) {
                    list[i] = Float.valueOf(strings[i]);
                }
                intent.putExtra(key, list);
                hasIntentInfo = true;
            }
            break;
            case "--efal": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                std::string[] strings = value.split(",");
                ArrayList<Float> list = new ArrayList<>(strings.length);
                for (int i = 0; i < strings.length; i++) {
                    list.add(Float.valueOf(strings[i]));
                }
                intent.putExtra(key, list);
                hasIntentInfo = true;
            }
            break;
            case "--esa": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                // Split on commas unless they are preceeded by an escape.
                // The escape character must be escaped for the string and
                // again for the regex, thus four escape characters become one.
                std::string[] strings = value.split("(?<!\\\\),");
                intent.putExtra(key, strings);
                hasIntentInfo = true;
            }
            break;
            case "--esal": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired();
                // Split on commas unless they are preceeded by an escape.
                // The escape character must be escaped for the string and
                // again for the regex, thus four escape characters become one.
                std::string[] strings = value.split("(?<!\\\\),");
                ArrayList<std::string> list = new ArrayList<>(strings.length);
                for (int i = 0; i < strings.length; i++) {
                    list.add(strings[i]);
                }
                intent.putExtra(key, list);
                hasIntentInfo = true;
            }
            break;
            case "--ez": {
                std::string key = cmd.getNextArgRequired();
                std::string value = cmd.getNextArgRequired().toLowerCase();
                // Boolean.valueOf() results in false for anything that is not "true", which is
                // error-prone in shell commands
                bool arg;
                if ("true".equals(value) || "t".equals(value)) {
                    arg = true;
                } else if ("false".equals(value) || "f".equals(value)) {
                    arg = false;
                } else {
                    try {
                        arg = Integer.decode(value) != 0;
                    } catch (NumberFormatException ex) {
                        throw new IllegalArgumentException("Invalid bool value: " + value);
                    }
                }

                intent.putExtra(key, arg);
            }
            break;
            case "-n": {
                std::string str = cmd.getNextArgRequired();
                ComponentName cn = ComponentName.unflattenFromString(str);
                if (cn == nullptr)
                    throw new IllegalArgumentException("Bad component name: " + str);
                intent.setComponent(cn);
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
            }
            break;
            case "-p": {
                std::string str = cmd.getNextArgRequired();
                intent.setPackage(str);
                if (intent == baseIntent) {
                    hasIntentInfo = true;
                }
            }
            break;
            case "-f":
                std::string str = cmd.getNextArgRequired();
                intent.setFlags(Integer.decode(str).intValue());
                break;
            case "--grant-read-uri-permission":
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                break;
            case "--grant-write-uri-permission":
                intent.addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                break;
            case "--grant-persistable-uri-permission":
                intent.addFlags(Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                break;
            case "--grant-prefix-uri-permission":
                intent.addFlags(Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
                break;
            case "--exclude-stopped-packages":
                intent.addFlags(Intent.FLAG_EXCLUDE_STOPPED_PACKAGES);
                break;
            case "--include-stopped-packages":
                intent.addFlags(Intent.FLAG_INCLUDE_STOPPED_PACKAGES);
                break;
            case "--debug-log-resolution":
                intent.addFlags(Intent.FLAG_DEBUG_LOG_RESOLUTION);
                break;
            case "--activity-brought-to-front":
                intent.addFlags(Intent.FLAG_ACTIVITY_BROUGHT_TO_FRONT);
                break;
            case "--activity-clear-top":
                intent.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP);
                break;
            case "--activity-clear-when-task-reset":
                intent.addFlags(Intent.FLAG_ACTIVITY_CLEAR_WHEN_TASK_RESET);
                break;
            case "--activity-exclude-from-recents":
                intent.addFlags(Intent.FLAG_ACTIVITY_EXCLUDE_FROM_RECENTS);
                break;
            case "--activity-launched-from-history":
                intent.addFlags(Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY);
                break;
            case "--activity-multiple-task":
                intent.addFlags(Intent.FLAG_ACTIVITY_MULTIPLE_TASK);
                break;
            case "--activity-no-animation":
                intent.addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION);
                break;
            case "--activity-no-history":
                intent.addFlags(Intent.FLAG_ACTIVITY_NO_HISTORY);
                break;
            case "--activity-no-user-action":
                intent.addFlags(Intent.FLAG_ACTIVITY_NO_USER_ACTION);
                break;
            case "--activity-previous-is-top":
                intent.addFlags(Intent.FLAG_ACTIVITY_PREVIOUS_IS_TOP);
                break;
            case "--activity-reorder-to-front":
                intent.addFlags(Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
                break;
            case "--activity-reset-task-if-needed":
                intent.addFlags(Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
                break;
            case "--activity-single-top":
                intent.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
                break;
            case "--activity-clear-task":
                intent.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TASK);
                break;
            case "--activity-task-on-home":
                intent.addFlags(Intent.FLAG_ACTIVITY_TASK_ON_HOME);
                break;
            case "--activity-match-external":
                intent.addFlags(Intent.FLAG_ACTIVITY_MATCH_EXTERNAL);
                break;
            case "--receiver-registered-only":
                intent.addFlags(Intent.FLAG_RECEIVER_REGISTERED_ONLY);
                break;
            case "--receiver-replace-pending":
                intent.addFlags(Intent.FLAG_RECEIVER_REPLACE_PENDING);
                break;
            case "--receiver-foreground":
                intent.addFlags(Intent.FLAG_RECEIVER_FOREGROUND);
                break;
            case "--receiver-no-abort":
                intent.addFlags(Intent.FLAG_RECEIVER_NO_ABORT);
                break;
            case "--receiver-include-background":
                intent.addFlags(Intent.FLAG_RECEIVER_INCLUDE_BACKGROUND);
                break;
            case "--selector":
                intent.setDataAndType(data, type);
                intent = new Intent();
                break;
            default:
                if (optionHandler != null && optionHandler.handleOption(opt, cmd)) {
                    // Okay, caller handled this option.
                } else {
                    throw new IllegalArgumentException("Unknown option: " + opt);
                }
                break;
        }
    }
    intent.setDataAndType(data, type);

    final bool hasSelector = intent != baseIntent;
    if (hasSelector) {
        // A selector was specified; fix up.
        baseIntent.setSelector(intent);
        intent = baseIntent;
    }

    std::string arg = cmd.getNextArg();
    baseIntent = null;
    if (arg == nullptr) {
        if (hasSelector) {
            // If a selector has been specified, and no arguments
            // have been supplied for the main Intent, then we can
            // assume it is ACTION_MAIN CATEGORY_LAUNCHER; we don't
            // need to have a component name specified yet, the
            // selector will take care of that.
            baseIntent = new Intent(Intent.ACTION_MAIN);
            baseIntent.addCategory(Intent.CATEGORY_LAUNCHER);
        }
    } else if (arg.indexOf(':') >= 0) {
        // The argument is a URI.  Fully parse it, and use that result
        // to fill in any data not specified so far.
        baseIntent = Intent.parseUri(arg, Intent.URI_INTENT_SCHEME
                | Intent.URI_ANDROID_APP_SCHEME | Intent.URI_ALLOW_UNSAFE);
    } else if (arg.indexOf('/') >= 0) {
        // The argument is a component name.  Build an Intent to launch
        // it.
        baseIntent = new Intent(Intent.ACTION_MAIN);
        baseIntent.addCategory(Intent.CATEGORY_LAUNCHER);
        baseIntent.setComponent(ComponentName.unflattenFromString(arg));
    } else {
        // Assume the argument is a package name.
        baseIntent = new Intent(Intent.ACTION_MAIN);
        baseIntent.addCategory(Intent.CATEGORY_LAUNCHER);
        baseIntent.setPackage(arg);
    }
    if (baseIntent != nullptr) {
        Bundle extras = intent.getExtras();
        intent.replaceExtras((Bundle)nullptr);
        Bundle uriExtras = baseIntent.getExtras();
        baseIntent.replaceExtras((Bundle)nullptr);
        if (intent.getAction() != null && baseIntent.getCategories() != nullptr) {
            HashSet<std::string> cats = new HashSet<std::string>(baseIntent.getCategories());
            for (std::string c : cats) {
                baseIntent.removeCategory(c);
            }
        }
        intent.fillIn(baseIntent, Intent.FILL_IN_COMPONENT | Intent.FILL_IN_SELECTOR);
        if (extras == nullptr) {
            extras = uriExtras;
        } else if (uriExtras != nullptr) {
            uriExtras.putAll(extras);
            extras = uriExtras;
        }
        intent.replaceExtras(extras);
        hasIntentInfo = true;
    }

    if (!hasIntentInfo) throw new IllegalArgumentException("No intent supplied");
    return intent;
}

void Intent::printIntentArgsHelp(PrintWriter pw, std::string prefix) {
    final std::string[] lines = new std::string[] {
            "<INTENT> specifications include these flags and arguments:",
            "    [-a <ACTION>] [-d <DATA_URI>] [-t <MIME_TYPE>]",
            "    [-c <CATEGORY> [-c <CATEGORY>] ...]",
            "    [-n <COMPONENT_NAME>]",
            "    [-e|--es <EXTRA_KEY> <EXTRA_STRING_VALUE> ...]",
            "    [--esn <EXTRA_KEY> ...]",
            "    [--ez <EXTRA_KEY> <EXTRA_BOOLEAN_VALUE> ...]",
            "    [--ei <EXTRA_KEY> <EXTRA_INT_VALUE> ...]",
            "    [--el <EXTRA_KEY> <EXTRA_LONG_VALUE> ...]",
            "    [--ef <EXTRA_KEY> <EXTRA_FLOAT_VALUE> ...]",
            "    [--eu <EXTRA_KEY> <EXTRA_URI_VALUE> ...]",
            "    [--ecn <EXTRA_KEY> <EXTRA_COMPONENT_NAME_VALUE>]",
            "    [--eia <EXTRA_KEY> <EXTRA_INT_VALUE>[,<EXTRA_INT_VALUE...]]",
            "        (mutiple extras passed as Integer[])",
            "    [--eial <EXTRA_KEY> <EXTRA_INT_VALUE>[,<EXTRA_INT_VALUE...]]",
            "        (mutiple extras passed as List<Integer>)",
            "    [--ela <EXTRA_KEY> <EXTRA_LONG_VALUE>[,<EXTRA_LONG_VALUE...]]",
            "        (mutiple extras passed as Long[])",
            "    [--elal <EXTRA_KEY> <EXTRA_LONG_VALUE>[,<EXTRA_LONG_VALUE...]]",
            "        (mutiple extras passed as List<Long>)",
            "    [--efa <EXTRA_KEY> <EXTRA_FLOAT_VALUE>[,<EXTRA_FLOAT_VALUE...]]",
            "        (mutiple extras passed as Float[])",
            "    [--efal <EXTRA_KEY> <EXTRA_FLOAT_VALUE>[,<EXTRA_FLOAT_VALUE...]]",
            "        (mutiple extras passed as List<Float>)",
            "    [--esa <EXTRA_KEY> <EXTRA_STRING_VALUE>[,<EXTRA_STRING_VALUE...]]",
            "        (mutiple extras passed as std::string[]; to embed a comma into a string,",
            "         escape it using \"\\,\")",
            "    [--esal <EXTRA_KEY> <EXTRA_STRING_VALUE>[,<EXTRA_STRING_VALUE...]]",
            "        (mutiple extras passed as List<std::string>; to embed a comma into a string,",
            "         escape it using \"\\,\")",
            "    [-f <FLAG>]",
            "    [--grant-read-uri-permission] [--grant-write-uri-permission]",
            "    [--grant-persistable-uri-permission] [--grant-prefix-uri-permission]",
            "    [--debug-log-resolution] [--exclude-stopped-packages]",
            "    [--include-stopped-packages]",
            "    [--activity-brought-to-front] [--activity-clear-top]",
            "    [--activity-clear-when-task-reset] [--activity-exclude-from-recents]",
            "    [--activity-launched-from-history] [--activity-multiple-task]",
            "    [--activity-no-animation] [--activity-no-history]",
            "    [--activity-no-user-action] [--activity-previous-is-top]",
            "    [--activity-reorder-to-front] [--activity-reset-task-if-needed]",
            "    [--activity-single-top] [--activity-clear-task]",
            "    [--activity-task-on-home] [--activity-match-external]",
            "    [--receiver-registered-only] [--receiver-replace-pending]",
            "    [--receiver-foreground] [--receiver-no-abort]",
            "    [--receiver-include-background]",
            "    [--selector]",
            "    [<URI> | <PACKAGE> | <COMPONENT>]"
    };
    for (std::string line : lines) {
        pw.print(prefix);
        pw.println(line);
    }
}
#endif

std::string Intent::getAction() const{
    return mAction;
}

Uri* Intent::getData() const{
    return mData;
}

std::string Intent::getDataString() const{
    return mData != nullptr ? mData->toString() : "";
}

std::string Intent::getScheme() const{
    return mData != nullptr ? mData->getScheme() : "";
}

std::string Intent::getType() const{
    return mType;
}

std::string Intent::resolveType(Context* context) {
    return "";//resolveType(context->getContentResolver());
}

/*std::string Intent::resolveType(ContentResolver resolver) {
    if (mType != nullptr) {
        return mType;
    }
    if (mData != nullptr) {
        if ("content".equals(mData->getScheme())) {
            return resolver.getType(mData);
        }
    }
    return null;
}

std::string Intent::resolveTypeIfNeeded(ContentResolver resolver) {
    if (mComponent != nullptr) {
        return mType;
    }
    return resolveType(resolver);
}*/

bool Intent::hasCategory(const std::string& category) {
    return /*mCategories != nullptr &&*/ mCategories.count(category);
}

std::set<std::string> Intent::getCategories() {
    return mCategories;
}

Intent* Intent::getSelector() {
    return mSelector;
}

ClipData* Intent::getClipData() {
    return mClipData;
}

int Intent::getContentUserHint() {
    return mContentUserHint;
}

std::string Intent::getLaunchToken() {
    return mLaunchToken;
}

void Intent::setLaunchToken(const std::string& launchToken) {
    mLaunchToken = launchToken;
}

/*void setExtrasClassLoader(ClassLoader loader) {
    if (mExtras != nullptr) {
        mExtras.setClassLoader(loader);
    }
}*/

bool Intent::hasExtra(const std::string& name) {
    return mExtras != nullptr && mExtras->containsKey(name);
}

bool Intent::hasFileDescriptors() {
    return mExtras != nullptr && false;//mExtras->hasFileDescriptors();
}

void Intent::setAllowFds(bool allowFds) {
    if (mExtras != nullptr) {
        //mExtras->setAllowFds(allowFds);
    }
}

void Intent::setDefusable(bool defusable) {
    if (mExtras != nullptr) {
        //mExtras->setDefusable(defusable);
    }
}

bool Intent::getBooleanExtra(const std::string& name, bool defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<bool>(name,defaultValue);
}

uint8_t Intent::getByteExtra(const std::string& name, uint8_t defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<uint8_t>(name,defaultValue);
}

short Intent::getShortExtra(const std::string& name, short defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<int16_t>(name, defaultValue);
}

char Intent::getCharExtra(const std::string& name, char defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<char>(name, defaultValue);
}

int Intent::getIntExtra(const std::string& name, int defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<int32_t>(name, defaultValue);
}

int64_t Intent::getLongExtra(const std::string& name, int64_t defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<int64_t>(name, defaultValue);
}

float Intent::getFloatExtra(const std::string& name, float defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<float>(name, defaultValue);
}

double Intent::getDoubleExtra(const std::string& name, double defaultValue) {
    return mExtras == nullptr ? defaultValue : mExtras->getValue<double>(name, defaultValue);
}

std::string Intent::getStringExtra(const std::string& name) {
    // AOSP returns null when absent; "" is CDROID's null for string payloads.
    // The two-arg getValue covers both the missing-extras and missing-key cases
    // (the single-arg form threw out_of_range, and the old nullptr literal
    // constructed a std::string from a null char* — UB on that path).
    return mExtras == nullptr ? std::string()
                              : mExtras->getValue<std::string>(name, std::string());
}

Parcelable* Intent::getParcelableExtra(const std::string& name) {
    return mExtras == nullptr ? nullptr : mExtras->getParcelable(name);
}

std::vector<Parcelable*> Intent::getParcelableArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<Parcelable*>()
                              : mExtras->getParcelableArray(name);
}

/*<T extends Parcelable> ArrayList<T> getParcelableArrayListExtra(const std::string&) {
    return mExtras == null ? null : mExtras.<T>getParcelableArrayList(name);
}

Serializable Intent::getSerializableExtra(const std::string&) {
    return mExtras == nullptr ? nullptr : mExtras->getSerializable(name);
}*/

std::vector<int32_t> Intent::getIntegerArrayListExtra(const std::string& name) {
    // AOSP null -> empty vector; putIntegerArrayListExtra stores vector<int>
    // (int32_t is the same instantiation on this platform).
    return mExtras == nullptr ? std::vector<int32_t>()
                              : mExtras->getValue<std::vector<int32_t>>(name, {});
}

std::vector<std::string> Intent::getStringArrayListExtra(const std::string& name) {
    // AOSP null -> empty vector; putStringArrayListExtra stores vector<string>.
    return mExtras == nullptr ? std::vector<std::string>()
                              : mExtras->getValue<std::vector<std::string>>(name, {});
}

std::vector<bool> Intent::getBooleanArrayExtra(const std::string& name) {
    // AOSP null -> empty vector; two-arg getValue tolerates a missing key
    return mExtras == nullptr ? std::vector<bool>()
                              : mExtras->getValue<std::vector<bool>>(name, {});
}

std::vector<int8_t> Intent::getByteArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<int8_t>()
                              : mExtras->getValue<std::vector<int8_t>>(name, {});
}

std::vector<int16_t> Intent::getShortArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<int16_t>()
                              : mExtras->getValue<std::vector<int16_t>>(name, {});
}

std::vector<char> Intent::getCharArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<char>()
                              : mExtras->getCharArray(name);
}

std::vector<int> Intent::getIntArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<int>()
                              : mExtras->getValue<std::vector<int>>(name, {});
}

std::vector<int64_t> Intent::getLongArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<int64_t>()
                              : mExtras->getValue<std::vector<int64_t>>(name, {});
}

std::vector<float> Intent::getFloatArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<float>()
                              : mExtras->getValue<std::vector<float>>(name, {});
}

std::vector<double> Intent::getDoubleArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<double>()
                              : mExtras->getValue<std::vector<double>>(name, {});
}

std::vector<std::string> Intent::getStringArrayExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<std::string>()
                              : mExtras->getValue<std::vector<std::string>>(name, {});
}

Bundle* Intent::getBundleExtra(const std::string& name) {
    return mExtras == nullptr ? nullptr : mExtras->getBundle(name);
}

Bundle* Intent::getExtras() {
    return (mExtras != nullptr) ? new Bundle(*mExtras) : nullptr;
}

void Intent::removeUnsafeExtras() {
    if (mExtras != nullptr) {
        mExtras = nullptr;//mExtras->filterValues();
    }
}

bool Intent::canStripForHistory() const{
    return false;//((mExtras != nullptr) && mExtras->isParcelled()) || (mClipData != nullptr);
}

Intent* Intent::maybeStripForHistory() {
    // TODO Scan and remove possibly heavy instances like Bitmaps from unparcelled extras?

    if (!canStripForHistory()) {
        return this;
    }
    return new Intent(*this, COPY_MODE_HISTORY);
}

int Intent::getFlags() const{
    return mFlags;
}

bool Intent::isExcludingStopped() const{
    return (mFlags&(FLAG_EXCLUDE_STOPPED_PACKAGES|FLAG_INCLUDE_STOPPED_PACKAGES))
            == FLAG_EXCLUDE_STOPPED_PACKAGES;
}

std::string Intent::getPackage() const{
    return mPackage;
}

ComponentName Intent::getComponent() const {
    return mComponent;
}
#if 0
ComponentName Intet::getComponent() {
    return mComponent;
}

Rect getSourceBounds() {
    return mSourceBounds;
}

ComponentName Intent::resolveActivity(PackageManager pm) {
    if (mComponent != nullptr) {
        return mComponent;
    }

    ResolveInfo info = pm.resolveActivity(
        this, PackageManager.MATCH_DEFAULT_ONLY);
    if (info != nullptr) {
        return new ComponentName(
                info.activityInfo.applicationInfo.packageName,
                info.activityInfo.name);
    }

    return null;
}

ActivityInfo Intent::resolveActivityInfo(PackageManager pm,int flags) {
    ActivityInfo ai = null;
    if (mComponent != nullptr) {
        try {
            ai = pm.getActivityInfo(mComponent, flags);
        } catch (PackageManager.NameNotFoundException e) {
            // ignore
        }
    } else {
        ResolveInfo info = pm.resolveActivity(
            this, PackageManager.MATCH_DEFAULT_ONLY | flags);
        if (info != nullptr) {
            ai = info.activityInfo;
        }
    }

    return ai;
}

ComponentName Intent::resolveSystemService(PackageManager pm,int flags) {
    if (mComponent != nullptr) {
        return mComponent;
    }

    List<ResolveInfo> results = pm.queryIntentServices(this, flags);
    if (results == nullptr) {
        return null;
    }
    ComponentName comp = null;
    for (int i=0; i<results.size(); i++) {
        ResolveInfo ri = results.get(i);
        if ((ri.serviceInfo.applicationInfo.flags&ApplicationInfo.FLAG_SYSTEM) == 0) {
            continue;
        }
        ComponentName foundComp = new ComponentName(ri.serviceInfo.applicationInfo.packageName,
                ri.serviceInfo.name);
        if (comp != nullptr) {
            throw new IllegalStateException("Multiple system services handle " + this
                    + ": " + comp + ", " + foundComp);
        }
        comp = foundComp;
    }
    return comp;
}
#endif

Intent& Intent::setAction(const std::string& action) {
    mAction = action;//action != null ? action.intern() : null;
    return *this;
}

void Intent::setDataInternal(Uri* data) {
    if (data != mData) delete mData;
    mData = data;
}

Intent& Intent::setData(Uri* data) {
    setDataInternal(data);
    mType.clear();
    return *this;
}

Intent& Intent::setDataAndNormalize(Uri& data) {
    return *this;//setData(data->normalizeScheme());
}

Intent& Intent::setType(const std::string& type) {
    // AOSP: mData = null — the port frees the Uri it owns (vg: 232B
    // definitely lost on the CTS setData->setType chain; no GC to absorb).
    setDataInternal(nullptr);
    mType = type;
    return *this;
}

Intent& Intent::setTypeAndNormalize(const std::string& type) {
    return setType(normalizeMimeType(type));
}

Intent& Intent::setDataAndType(Uri* data,const std::string& type) {
    mData = data;
    mType = type;
    return *this;
}

Intent& Intent::setDataAndTypeAndNormalize(Uri& data,const std::string& type) {
    return *this;//setDataAndType(data.normalizeScheme(), normalizeMimeType(type));
}

Intent& Intent::addCategory(const std::string& category) {
    mCategories.emplace(category);
    return *this;
}

void Intent::removeCategory(const std::string& category) {
    if (mCategories.size()) {
        auto it = mCategories.find(category);
        if(it!=mCategories.end()){
            mCategories.erase(it);
        }
    }
}

void Intent::setSelector(Intent* selector) {
    if (selector == this) {
        throw std::logic_error("Intent being set as a selector of itself");
    }
    if (selector != nullptr && mPackage.size()) {
        throw std::logic_error("Can't set selector when package name is already set");
    }
    mSelector = selector;
}

void Intent::setClipData(ClipData* clip) {
    mClipData = clip;
}

void Intent::prepareToLeaveUser(int userId) {
    // If mContentUserHint is not UserHandle.USER_CURRENT, the intent has already left a user.
    // We want mContentUserHint to refer to the original user, so don't do anything.
    /*if (mContentUserHint == UserHandle.USER_CURRENT) {
        mContentUserHint = userId;
    }*/
}

Intent& Intent::putExtra(const std::string& name, bool value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putBoolean(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, int8_t value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putByte(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, char value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putChar(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, int16_t value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putShort(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, int value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putInt(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, int64_t value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putLong(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, float value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putFloat(name, value);
    return *this;
}


Intent& Intent::putExtra(const std::string& name, double value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putDouble(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name,const std::string& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putString(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const char* value) {
    // see the header: keeps string literals out of the bool overload
    return putExtra(name, value == nullptr ? std::string() : std::string(value));
}

// android-36 Intent.putExtra(String, CharSequence) / getCharSequenceExtra:
// the borrowed CharSequence slot (Bundle stores it unowned).
Intent& Intent::putExtra(const std::string& name, CharSequence* value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putCharSequence(name, value);
    return *this;
}

CharSequence* Intent::getCharSequenceExtra(const std::string& name) {
    return mExtras == nullptr ? nullptr : mExtras->getCharSequence(name);
}

// android-36 putExtra(String, Serializable) / getSerializableExtra: the
// marker-cast slot (in-memory; the wire format is binder-domain).
Intent& Intent::putExtra(const std::string& name, Serializable* value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putSerializable(name, value);
    return *this;
}

Serializable* Intent::getSerializableExtra(const std::string& name) {
    return mExtras == nullptr ? nullptr : mExtras->getSerializable(name);
}

Intent& Intent::putCharSequenceArrayListExtra(const std::string& name,
        const std::vector<CharSequence*>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putCharSequenceArrayList(name, value);
    return *this;
}

std::vector<CharSequence*> Intent::getCharSequenceArrayListExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<CharSequence*>()
                              : mExtras->getCharSequenceArrayList(name);
}

// CharSequence[] rides the string-array slot (toString equivalence).
std::vector<std::string> Intent::getCharSequenceArrayExtra(const std::string& name) {
    return getStringArrayExtra(name);
}

Intent& Intent::putExtra(const std::string& name, Parcelable* value) {
    // android-36 putExtra(String, Parcelable): the borrowed parcelable slot
    // (Bundle stores it unowned, single-threaded).
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putParcelable(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<Parcelable*>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putParcelableArray(name, value);
    return *this;
}

std::vector<Parcelable*> Intent::getParcelableArrayListExtra(const std::string& name) {
    return mExtras == nullptr ? std::vector<Parcelable*>()
                              : mExtras->getParcelableArray(name);
}

Intent& Intent::putParcelableArrayListExtra(const std::string& name,
        const std::vector<Parcelable*>& value) {
    // android-36: bundle create-if-needed + the array slot (the port's
    // ArrayList analog is the vector).
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putParcelableArray(name, value);
    return *this;
}

Intent& Intent::putIntegerArrayListExtra(const std::string& name,const std::vector<int>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putIntArray(name, value);
    return *this;
}

Intent& Intent::putStringArrayListExtra(const std::string& name, const std::vector<std::string>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putStringArray(name, value);
    return *this;
}

/*Intent& Intent::putExtra(const std::string& name, Serializable value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putSerializable(name, value);
    return *this;
}*/

Intent& Intent::putExtra(const std::string& name, const std::vector<bool>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putBooleanArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name,const std::vector<int8_t>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putByteArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<int16_t>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putShortArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<char>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putCharArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<int32_t>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putIntArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<int64_t>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putLongArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name, const std::vector<float>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putFloatArray(name, value);
    return *this;
}

Intent& Intent::putExtra(const std::string& name,const std::vector<double>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putDoubleArray(name, value);
    return *this;
}


Intent& Intent::putExtra(const std::string& name, const std::vector<std::string>& value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putStringArray(name, value);
    return *this;
}

/*Intent& Intent::putExtra(const std::string& name, CharSequence[] value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putCharSequenceArray(name, value);
    return *this;
}*/


Intent& Intent::putExtra(const std::string& name, Bundle* value) {
    if (mExtras == nullptr) {
        mExtras = new Bundle();
    }
    mExtras->putBundle(name, value);
    return *this;
}

Intent& Intent::putExtras(const Intent& src) {
    if (src.mExtras != nullptr) {
        if (mExtras == nullptr) {
            mExtras = new Bundle(*src.mExtras);
        } else {
            mExtras->putAll(*src.mExtras);
        }
    }
    return *this;
}

Intent& Intent::putExtras(const Bundle* extras) {
    if (extras == nullptr) {
        return *this;
    }
    if (mExtras == nullptr) {
        mExtras = new Bundle(*extras);
    } else {
        mExtras->putAll(*extras);
    }
    return *this;
}

Intent& Intent::replaceExtras(const Intent& src) {
    // AOSP drops the old extras for GC; the port owns mExtras exclusively.
    delete mExtras;
    mExtras = src.mExtras != nullptr ? new Bundle(*src.mExtras) : nullptr;
    return *this;
}

Intent& Intent::replaceExtras(const Bundle* extras) {
    delete mExtras;
    mExtras = extras != nullptr ? new Bundle(*extras) : nullptr;
    return *this;
}

void Intent::removeExtra(const std::string& name) {
    if (mExtras != nullptr) {
        mExtras->remove(name);
        if (mExtras->size() == 0) {
            // android-36: mExtras = null (an empty extras bundle drops off).
            delete mExtras;
            mExtras = nullptr;
        }
    }
}

Intent& Intent::setFlags(int flags) {
    mFlags = flags;
    return *this;
}

Intent& Intent::addFlags(int flags) {
    mFlags |= flags;
    return *this;
}

void Intent::removeFlags(int flags) {
    mFlags &= ~flags;
}

Intent& Intent::setPackage(const std::string& packageName) {
    if (packageName.size() && mSelector != nullptr) {
        throw std::logic_error("Can't set package name when selector is already set");
    }
    mPackage = packageName;
    return *this;
}

Intent& Intent::setComponent(ComponentName component) {
    mComponent = component;
    return *this;
}

Intent& Intent::setClassName(Context* packageContext,const std::string& className) {
    mComponent = ComponentName(packageContext->getPackageName(), className);
    return *this;
}

// android-36 Intent.java:11500 — the body is exactly setClassName(packageContext,
// cls.getName()); the className string IS the Class stand-in (no reflection).
Intent& Intent::setClass(Context* packageContext, const std::string& className) {
    return setClassName(packageContext, className);
}

Intent& Intent::setClassName(const std::string& packageName, const std::string& className) {
    mComponent = ComponentName(packageName, className);
    return *this;
}

void Intent::setSourceBounds(const Rect* r) {
    if (r != nullptr) {
        mSourceBounds = *r;// = new Rect(r);
    } else {
        mSourceBounds.set(0,0,0,0);// = null;
    }
}

int Intent::fillIn(const Intent& other, int flags) {
    int changes = 0;
    bool mayHaveCopiedUris = false;
    if (other.mAction.size()
            && (mAction.empty() || (flags&FILL_IN_ACTION) != 0)) {
        mAction = other.mAction;
        changes |= FILL_IN_ACTION;
    }
    if ((other.mData!=nullptr || other.mType.size())
            && ((mData==nullptr && mType.empty())
                    || (flags&FILL_IN_DATA) != 0)) {
        // AOSP assigns the reference (GC keeps both alive); the port's
        // single-owner Uri model deep-copies instead (the copy ctor's
        // immutability argument) and releases the displaced owned Uri —
        // the raw alias both leaked the displaced Uri and left two dtors
        // owning one pointer (valgrind: testFillIn_dataOverride). Build
        // the replacement BEFORE freeing the old: a self-fillIn reads
        // through other.mData == mData (review 3c m8).
        Uri* replacement = other.mData != nullptr ? Uri::parse(other.mData->toString()) : nullptr;
        delete mData;
        mData = replacement;
        mType = other.mType;
        changes |= FILL_IN_DATA;
        mayHaveCopiedUris = true;
    }
    if (!other.mIdentifier.empty()
            && (mIdentifier.empty() || (flags&FILL_IN_IDENTIFIER) != 0)) {
        mIdentifier = other.mIdentifier;
        changes |= FILL_IN_IDENTIFIER;
    }
    if (other.mCategories.size()
            && (mCategories.empty() || (flags&FILL_IN_CATEGORIES) != 0)) {
        if (other.mCategories.size()) {
            mCategories=other.mCategories;
        }
        changes |= FILL_IN_CATEGORIES;
    }
    if (other.mPackage.size()
            && (mPackage.empty() || (flags&FILL_IN_PACKAGE) != 0)) {
        // Only do this if mSelector is not set.
        if (mSelector == nullptr) {
            mPackage = other.mPackage;
            changes |= FILL_IN_PACKAGE;
        }
    }
    // Selector is special: it can only be set if explicitly allowed,
    // for the same reason as the component name.
    if (other.mSelector != nullptr && (flags&FILL_IN_SELECTOR) != 0) {
        if (mPackage.empty()) {
            mSelector = new Intent(*other.mSelector);
            mPackage.clear();// = null;
            changes |= FILL_IN_SELECTOR;
        }
    }
    if (other.mClipData != nullptr
            && (mClipData == nullptr || (flags&FILL_IN_CLIP_DATA) != 0)) {
        mClipData = other.mClipData;
        changes |= FILL_IN_CLIP_DATA;
        mayHaveCopiedUris = true;
    }
    // Component is special: it can -only- be set if explicitly allowed,
    // since otherwise the sender could force the intent somewhere the
    // originator didn't intend.
    if (!other.mComponent.isEmpty() && (flags&FILL_IN_COMPONENT) != 0) {
        mComponent = other.mComponent;
        changes |= FILL_IN_COMPONENT;
    }
    mFlags |= other.mFlags;
    mExtendedFlags |= other.mExtendedFlags;
    if (!other.mSourceBounds.empty()
            && (mSourceBounds.empty() || (flags&FILL_IN_SOURCE_BOUNDS) != 0)) {
        mSourceBounds = other.mSourceBounds;
        changes |= FILL_IN_SOURCE_BOUNDS;
    }
    if (mExtras == nullptr) {
        if (other.mExtras != nullptr) {
            mExtras = new Bundle(*other.mExtras);
            mayHaveCopiedUris = true;
        }
    } else if (other.mExtras != nullptr) {
        // AOSP: new Bundle(other.mExtras) + putAll(this) — this intent's
        // extras win on key conflicts, delivered as a fresh Bundle.
        Bundle* newb = new Bundle(*other.mExtras);
        newb->putAll(*mExtras);
        delete mExtras;
        mExtras = newb;
        mayHaveCopiedUris = true;
    }
    // The mContentUserHint leg (AOSP: USER_CURRENT hand-off) needs
    // UserHandle sentinels the port does not carry — dropped.
    return changes;
}


/*static final class FilterComparison {
    private final Intent mIntent;
    private final int mHashCode;

    FilterComparison(Intent intent) {
        mIntent = intent;
        mHashCode = intent.filterHashCode();
    }

    Intent getIntent() {
        return mIntent;
    }

    @Override
    bool equals(Object obj) {
        if (obj instanceof FilterComparison) {
            Intent other = ((FilterComparison)obj).mIntent;
            return mIntent.filterEquals(other);
        }
        return false;
    }

    @Override
    int hashCode() {
        return mHashCode;
    }
}*/

Intent::FilterComparison::FilterComparison(Intent* intent)
    : mIntent(intent), mHashCode(intent->filterHashCode()) {
}

// android-36 FilterComparison.equals (Intent.java:11809-11816).
bool Intent::FilterComparison::equals(const FilterComparison& other) const {
    return mIntent->filterEquals(other.mIntent);
}

bool Intent::filterEquals(const Intent* other) {
    if (other == nullptr) {
        return false;
    }

    if (mAction!=other->mAction) return false;
    if (mData!=other->mData) {
        // AOSP Objects.equals -> Uri.equals value compare (review 3c m7);
        // the old pointer compare made a deep-copied intent unequal to
        // its own source.
        if (mData == nullptr || other->mData == nullptr) return false;
        if (!mData->equals(*other->mData)) return false;
    }
    if (mType!=other->mType) return false;
    if (mIdentifier!=other->mIdentifier) return false;
    if (mPackage!=other->mPackage) return false;
    if (mComponent!=other->mComponent) return false;
    if (mCategories!=other->mCategories) return false;

    return true;
}

int Intent::filterHashCode() {
    int code = 0;
    std::hash<std::string> hasher;
    if (!mAction.empty()) {
        code += hasher(mAction);
    }
    /*if (mData != nullptr) {
        code += mData.hashCode();
    }*/
    if (!mType.empty()) {
        code += hasher(mType);
    }
    if (!mIdentifier.empty()) {
        code += hasher(mIdentifier);
    }
    if (!mPackage.empty()) {
        code += hasher(mPackage);
    }
    /*if (mComponent != nullptr) {
        code += mComponent.hashCode();
    }
    if (mCategories != nullptr) {
        code += mCategories.hashCode();
    }*/
    return code;
}

std::string Intent::toString() {
    std::ostringstream b;

    b<<"Intent { ";
    toShortString(b, true, true, true, false);
    b<<" }";

    return b.str();
}

std::string Intent::toInsecureString() {
    std::ostringstream b;

    b<<"Intent { ";
    toShortString(b, false, true, true, false);
    b<<" }";

    return b.str();
}

std::string Intent::toInsecureStringWithClip() {
    std::ostringstream b;

    b<<"Intent { ";
    toShortString(b, false, true, true, true);
    b<<" }";

    return b.str();
}

std::string Intent::toShortString(bool secure, bool comp, bool extras, bool clip) {
    std::ostringstream b;
    toShortString(b, secure, comp, extras, clip);
    return b.str();
}

void Intent::toShortString(std::ostringstream& b, bool secure, bool comp, bool extras,bool clip) {
    bool first = true;
    if (!mAction.empty()) {
        b<<"act="<<mAction;
        first = false;
    }
    if (mCategories.size()) {
        if (!first) {
            b<<' ';
        }
        first = false;
        b<<"cat=[";
        for (auto it=mCategories.begin();it!=mCategories.end();it++){
            if (it !=mCategories.begin()) b<<',';
            b<<*it;
        }
        b<<"]";
    }
    if (mData != nullptr) {
        if (!first) {
            b<<' ';
        }
        first = false;
        b<<"dat=";
        if (secure) {
            //b<<mData->toSafeString();
        } else {
            //b.append(mData);
        }
    }
    if (!mType.empty()) {
        if (!first) {
            b<<' ';
        }
        first = false;
        b<<"typ="<<mType;
    }
    if (mFlags != 0) {
        if (!first) {
            b<<' ';
        }
        first = false;
        std::ios::fmtflags originalFlags = b.flags();
        b<<"flg=0x"<<std::hex<<mFlags;
        b.flags(originalFlags);
    }
    if (!mPackage.empty()) {
        if (!first) {
            b<<' ';
        }
        first = false;
        b<<"pkg="<<mPackage;
    }
#if 0
    if (comp && mComponent != nullptr) {
        if (!first) {
            b.append(' ');
        }
        first = false;
        b.append("cmp=").append(mComponent.flattenToShortString());
    }
    if (mSourceBounds != nullptr) {
        if (!first) {
            b.append(' ');
        }
        first = false;
        b.append("bnds=").append(mSourceBounds.toShortString());
    }
    if (mClipData != nullptr) {
        if (!first) {
            b.append(' ');
        }
        b.append("clip={");
        if (clip) {
            mClipData.toShortString(b);
        } else {
            if (mClipData.getDescription() != nullptr) {
                first = !mClipData.getDescription().toShortStringTypesOnly(b);
            } else {
                first = true;
            }
            mClipData.toShortStringShortItems(b, first);
        }
        first = false;
        b.append('}');
    }

    if (extras && mExtras != nullptr) {
        if (!first) {
            b.append(' ');
        }
        first = false;
        b.append("(has extras)");
    }
    if (mContentUserHint != UserHandle.USER_CURRENT) {
        if (!first) {
            b.append(' ');
        }
        first = false;
        b.append("u=").append(mContentUserHint);
    }
    if (mSelector != nullptr) {
        b.append(" sel=");
        mSelector.toShortString(b, secure, comp, extras, clip);
        b.append("}");
    }
#endif
}

/*void Intent::writeToProto(ProtoOutputStream proto, long fieldId) {
    // Same input parameters that toString() gives to toShortString().
    writeToProto(proto, fieldId, true, true, true, false);
}

void Intent::writeToProto(ProtoOutputStream proto, long fieldId, bool secure, bool comp,bool extras, bool clip) {
    long token = proto.start(fieldId);
    if (mAction != nullptr) {
        proto.write(IntentProto.ACTION, mAction);
    }
    if (mCategories != nullptr)  {
        for (String category : mCategories) {
            proto.write(IntentProto.CATEGORIES, category);
        }
    }
    if (mData != nullptr) {
        proto.write(IntentProto.DATA, secure ? mData.toSafeString() : mData.toString());
    }
    if (mType != nullptr) {
        proto.write(IntentProto.TYPE, mType);
    }
    if (mFlags != 0) {
        proto.write(IntentProto.FLAG, "0x" + Integer.toHexString(mFlags));
    }
    if (mPackage != nullptr) {
        proto.write(IntentProto.PACKAGE, mPackage);
    }
    if (comp && mComponent != nullptr) {
        mComponent.writeToProto(proto, IntentProto.COMPONENT);
    }
    if (mSourceBounds != nullptr) {
        proto.write(IntentProto.SOURCE_BOUNDS, mSourceBounds.toShortString());
    }
    if (mClipData != nullptr) {
        StringBuilder b = new StringBuilder();
        if (clip) {
            mClipData.toShortString(b);
        } else {
            mClipData.toShortStringShortItems(b, false);
        }
        proto.write(IntentProto.CLIP_DATA, b.toString());
    }
    if (extras && mExtras != nullptr) {
        proto.write(IntentProto.EXTRAS, mExtras.toShortString());
    }
    if (mContentUserHint != 0) {
        proto.write(IntentProto.CONTENT_USER_HINT, mContentUserHint);
    }
    if (mSelector != nullptr) {
        proto.write(IntentProto.SELECTOR, mSelector.toShortString(secure, comp, extras, clip));
    }
    proto.end(token);
}*/

std::string Intent::toURI() {
    return toUri(0);
}

std::string Intent::toUri(int flags) {
    std::ostringstream uri;
    if ((flags&URI_ANDROID_APP_SCHEME) != 0) {
        if (mPackage.empty()) {
            throw std::logic_error("Intent must include an explicit package name to build an android-app: ");
        }
        uri<<"android-app://";
        uri<<Uri::encode(mPackage);
        std::string scheme;
        if (mData != nullptr) {
            scheme = mData->getScheme();
            if (!scheme.empty()) {
                uri<<'/'<<scheme;
                std::string authority = mData->getEncodedAuthority();
                if (!authority.empty()) {
                    uri<<'/'<<authority;
                    std::string path = mData->getEncodedPath();
                    if (!path.empty()) {
                        uri<<path;
                    }
                    std::string queryParams = mData->getEncodedQuery();
                    if (!queryParams.empty()) {
                        uri<<'?'<<queryParams;
                    }
                    std::string fragment = mData->getEncodedFragment();
                    if (!fragment.empty()) {
                        uri<<'#'<<fragment;
                    }
                }
            }
        }
        toUriFragment(uri, "", scheme.empty() ? ACTION_MAIN : ACTION_VIEW, mPackage, flags);
        return uri.str();
    }
    std::string scheme;
    if (mData != nullptr) {
        std::string data = mData->toString();
        if ((flags&URI_INTENT_SCHEME) != 0) {
            size_t N = data.length();
            for (size_t i=0; i<N; i++) {
                char c = data.at(i);
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                        || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+') {
                    continue;
                }
                if (c == ':' && i > 0) {
                    // Valid scheme.
                    scheme = data.substr(0, i);
                    uri<<"intent:";
                    data = data.substr(i+1);
                    break;
                }
                // No scheme.
                break;
            }
        }
        uri<<data;

    } else if ((flags&URI_INTENT_SCHEME) != 0) {
        uri<<"intent:";
    }

    toUriFragment(uri, scheme, ACTION_VIEW, "", flags);

    return uri.str();
}

void Intent::toUriFragment(std::ostringstream& uri,const std::string& scheme,const std::string& defAction,const std::string& defPackage, int flags) {
    std::ostringstream frag;

    toUriInner(frag, scheme, defAction, defPackage, flags);
    if (mSelector != nullptr) {
        frag<<"SEL;";
        // Note that for now we are not going to try to handle the
        // data part; not clear how to represent this as a URI, and
        // not much utility in it.
        mSelector->toUriInner(frag, mSelector->mData != nullptr ? mSelector->mData->getScheme() : "",
                "","", flags);
    }

    if (frag.str().length() > 0) {
        uri<<"#Intent;";
        uri<<frag.str();
        uri<<"end";
    }
}

/*Java Double/Float.toString: the SHORTEST decimal that reads back
 * bit-identical, always carrying a fractional part ("1.0"). ostream's
 * default 6 significant digits is lossy (1.23456789 came out "1.23457"
 * and broke round-trips) — walk the precision up until the read-back
 * agrees, then re-attach ".0" for integral results (review 3c M3).*/
static std::string javaDoubleToString(double v) {
    char buf[40];
    for (int precision = 1; precision <= 17; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, v);
        if (strtod(buf, nullptr) == v) break;
    }
    std::string s = buf;
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos
            && s.find("inf") == std::string::npos && s.find("nan") == std::string::npos) {
        s += ".0";
    }
    return s;
}

static std::string javaFloatToString(float v) {
    // Shortest at FLOAT precision (read-back compares as float, 9 digits
    // max) — the double walk would spell 10.4f as 10.399999618530273.
    char buf[40];
    for (int precision = 1; precision <= 9; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, v);
        if (static_cast<float>(strtod(buf, nullptr)) == v) break;
    }
    std::string s = buf;
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos
            && s.find("inf") == std::string::npos && s.find("nan") == std::string::npos) {
        s += ".0";
    }
    return s;
}

void Intent::toUriInner(std::ostringstream& uri, const std::string& scheme,const std::string& defAction,const std::string& defPackage, int flags) {
    if (!scheme.empty()) {
        uri<<"scheme="<<Uri::encode(scheme)<<';';
    }
    if (mAction.size() && mAction.compare(defAction)) {
        uri<<"action="<<Uri::encode(mAction)<<';';
    }
    if (mCategories.size()) {
        for (const auto& category : mCategories) {
            uri<<"category="<<Uri::encode(category)<<';';
        }
    }
    if (!mType.empty()) {
        uri<<"type="<<Uri::encode(mType, "/")<<';';
    }
    if (!mIdentifier.empty()) {
        uri<<"identifier="<<Uri::encode(mIdentifier, "/")<<';';
    }
    if (mFlags != 0) {
        std::ios::fmtflags originalFlags =uri.flags();
        uri<<"launchFlags=0x"<<std::hex<<mFlags<<';';
        uri.flags(originalFlags);
    }
    if (mExtendedFlags != 0) {
        std::ios::fmtflags originalFlags =uri.flags();
        uri<<"extendedLaunchFlags=0x"<<std::hex<<mExtendedFlags<<';';
        uri.flags(originalFlags);
    }
    if (mPackage.size() && mPackage.compare(defPackage)) {
        uri<<"package="<<Uri::encode(mPackage)<<';';
    }
    if (!mComponent.isEmpty()) {
        uri<<"component="<<Uri::encode(mComponent.flattenToShortString(), "/")<<';';
    }
    if (!mSourceBounds.empty()) {
        //uri<<"sourceBounds="<<Uri::encode(mSourceBounds.flattenToString())<<';';
    }
    if (mExtras != nullptr) {
        for (const std::string& key : mExtras->keySet()) {
            const any* value = mExtras->find(key);
            if (value == nullptr) continue;
            char entryType =
                    any_cast<std::string>(value)   != nullptr ? 'S' :
                    any_cast<bool>(value)          != nullptr ? 'B' :
                    any_cast<uint8_t>(value)       != nullptr ? 'b' :
                    any_cast<char>(value)          != nullptr ? 'c' :
                    any_cast<double>(value)        != nullptr ? 'd' :
                    any_cast<float>(value)         != nullptr ? 'f' :
                    any_cast<int32_t>(value)       != nullptr ? 'i' :
                    any_cast<int64_t>(value)       != nullptr ? 'l' :
                    any_cast<int16_t>(value)       != nullptr ? 's' :
                    '\0';

            if (entryType != '\0') {
                std::string valueStr;
                switch (entryType) {
                    case 'S': valueStr = *any_cast<std::string>(value); break;
                    case 'B': valueStr = *any_cast<bool>(value) ? "true" : "false"; break;
                    case 'b': // Byte.toString is SIGNED decimal (a stored 200 reads -56)
                        valueStr = std::to_string(static_cast<int>(static_cast<int8_t>(*any_cast<uint8_t>(value)))); break;
                    case 'c': valueStr = std::string(1, *any_cast<char>(value)); break;
                    case 'd': valueStr = javaDoubleToString(*any_cast<double>(value)); break;
                    case 'f': valueStr = javaFloatToString(*any_cast<float>(value)); break;
                    case 'i': valueStr = std::to_string(*any_cast<int32_t>(value)); break;
                    case 'l': valueStr = std::to_string(*any_cast<int64_t>(value)); break;
                    case 's': valueStr = std::to_string(static_cast<int>(*any_cast<int16_t>(value))); break;
                }
                uri<<entryType<<'.'<<Uri::encode(key)<<'='<<Uri::encode(valueStr)<<';';
            }
        }
    }
}

int Intent::describeContents() {
    return 0;//(mExtras != nullptr) ? mExtras->describeContents() : 0;
}
// android-36 Intent.java:12654-12700 — field order: action, data, type,
// identifier, flags, extendedFlags, package, component, sourceBounds,
// categories, selector, clipData, contentUserHint, extras. (writeString8 is
// the port's writeString; Bundle carries a presence marker only — the
// binder-domain deferral; ClipData is unported, the arm writes null.)
void Intent::writeToParcel(Parcel& out, int flags) {
    out.writeString(mAction);
    Uri::writeToParcel(out, mData);
    out.writeString(mType);
    out.writeString(mIdentifier);
    out.writeInt(mFlags);
    out.writeInt(mExtendedFlags);
    out.writeString(mPackage);
    ComponentName::writeToParcel(mComponent, out);
    if (!mSourceBounds.empty()) {
        out.writeInt(1);
        // android.graphics.Rect parcels (left, top, right, bottom); the port
        // stores width/height, the edges derive.
        out.writeInt(mSourceBounds.left);
        out.writeInt(mSourceBounds.top);
        out.writeInt((int)mSourceBounds.right());
        out.writeInt((int)mSourceBounds.bottom());
    } else {
        out.writeInt(0);
    }
    if (!mCategories.empty()) {
        out.writeInt((int)mCategories.size());
        for (const std::string& category : mCategories) {
            out.writeString(category);
        }
    } else {
        out.writeInt(0);
    }
    if (mSelector != nullptr) {
        out.writeInt(1);
        mSelector->writeToParcel(out, flags);
    } else {
        out.writeInt(0);
    }
    // ClipData is not ported (forward-declared only): always null.
    out.writeInt(0);
    out.writeInt(mContentUserHint);
    out.writeBundle(mExtras != nullptr ? *mExtras : Bundle());
}

// AOSP CREATOR.createFromParcel dispatch — registered below under the class
// name Parcel writes as the dispatch token (writeParcelableCreator).
Intent* Intent::createFromParcel(Parcel& in) {
    Intent* intent = new Intent();
    intent->readFromParcel(in);
    return intent;
}

Intent::Intent(Parcel& in) {
    setParcelName("android.content.Intent");
    readFromParcel(in);
}

// android-36 Intent.java:12815-12860 — the mirrored field order.
void Intent::readFromParcel(Parcel& in) {
    setAction(in.readString());
    mData = Uri::readFromParcel(in);
    mType = in.readString();
    mIdentifier = in.readString();
    mFlags = in.readInt();
    mExtendedFlags = in.readInt();
    mPackage = in.readString();
    mComponent = ComponentName::readFromParcel(in);
    if (in.readInt() != 0) {
        const int l = in.readInt();
        const int t = in.readInt();
        const int r = in.readInt();
        const int b = in.readInt();
        mSourceBounds.set(l, t, r - l, b - t);
    }
    const int N = in.readInt();
    mCategories.clear();
    for (int i = 0; i < N; i++) {
        mCategories.insert(in.readString());
    }
    if (in.readInt() != 0) {
        mSelector = new Intent(in);
    }
    if (in.readInt() != 0) {
        // ClipData unported — the write side never emits 1.
        mClipData = nullptr;
    }
    mContentUserHint = in.readInt();
    mExtras = in.readBundle();
}

namespace {
// Parcel name -> factory registry (Java reflection stand-in): register the
// CREATOR once, static-init safe.
const bool sIntentParcelCreatorRegistered = [] {
    Parcel::registerCreator("android.content.Intent", [](Parcel& in) -> Parcelable* {
        return Intent::createFromParcel(in);
    });
    return true;
}();
} // namespace

#if 0
// parseIntent: parked half-translation (its CTS case skips with it).

Intent* Intent::parseIntent(XmlPullParser& parser,const AttributeSet& attrs){
    Intent* intent = new Intent();

    intent->setAction(sa.getAttributeValue("action"));

    std::string data = sa.getAttributeValue("data");
    std::string mimeType = sa.getAttributeValue("mimeType");
    intent.setDataAndType(data != null ? Uri.parse(data) : null, mimeType);

    std::string packageName = sa.getAttributeValue("targetPackage");
    std::string className = sa.getAttributeValue("targetClass");
    if (packageName != null && className != nullptr) {
        intent.setComponent(new ComponentName(packageName, className));
    }

    int outerDepth = parser.getDepth();
    int type;
    while ((type=parser.next()) != XmlPullParser::END_DOCUMENT
           && (type != XmlPullParser::END_TAG || parser.getDepth() > outerDepth)) {
        if (type == XmlPullParser::END_TAG || type == XmlPullParser::TEXT) {
            continue;
        }

        std::string nodeName = parser.getName();
        if (nodeName.equals(TAG_CATEGORIES)) {
            sa = resources.obtainAttributes(attrs, com.android.internal.R.styleable.IntentCategory);
            std::string cat = sa.getString(com.android.internal.R.styleable.IntentCategory_name);
            sa.recycle();

            if (cat != nullptr) {
                intent->addCategory(cat);
            }
            XmlUtils.skipCurrentTag(parser);

        } else if (nodeName.equals(TAG_EXTRA)) {
            if (intent.mExtras == nullptr) {
                intent.mExtras = new Bundle();
            }
            resources.parseBundleExtra(TAG_EXTRA, attrs, intent.mExtras);
            XmlUtils.skipCurrentTag(parser);

        } else {
            XmlUtils.skipCurrentTag(parser);
        }
    }

    return intent;
}

/*void Intent::saveToXml(XmlSerializer out) throws IOException {
    if (mAction != nullptr) {
        out.attribute(null, ATTR_ACTION, mAction);
    }
    if (mData != nullptr) {
        out.attribute(null, ATTR_DATA, mData.toString());
    }
    if (mType != nullptr) {
        out.attribute(null, ATTR_TYPE, mType);
    }
    if (mComponent != nullptr) {
        out.attribute(null, ATTR_COMPONENT, mComponent.flattenToShortString());
    }
    out.attribute(null, ATTR_FLAGS, Integer.toHexString(getFlags()));

    if (mCategories != nullptr) {
        out.startTag(null, TAG_CATEGORIES);
        for (int categoryNdx = mCategories.size() - 1; categoryNdx >= 0; --categoryNdx) {
            out.attribute(null, ATTR_CATEGORY, mCategories.valueAt(categoryNdx));
        }
        out.endTag(null, TAG_CATEGORIES);
    }
}*/

Intent* Intent::restoreFromXml(XmlPullParser& in){
    Intent intent = new Intent();
    const int outerDepth = in.getDepth();

    int attrCount = in.getAttributeCount();
    for (int attrNdx = attrCount - 1; attrNdx >= 0; --attrNdx) {
        final std::string attrName = in.getAttributeName(attrNdx);
        final std::string attrValue = in.getAttributeValue(attrNdx);
        if (ATTR_ACTION.equals(attrName)) {
            intent.setAction(attrValue);
        } else if (ATTR_DATA.equals(attrName)) {
            intent.setData(Uri.parse(attrValue));
        } else if (ATTR_TYPE.equals(attrName)) {
            intent.setType(attrValue);
        } else if (ATTR_COMPONENT.equals(attrName)) {
            intent.setComponent(ComponentName.unflattenFromString(attrValue));
        } else if (ATTR_FLAGS.equals(attrName)) {
            intent.setFlags(Integer.parseInt(attrValue, 16));
        } else {
            Log.e("Intent", "restoreFromXml: unknown attribute=" + attrName);
        }
    }

    int event;
    std::string name;
    while (((event = in.next()) != XmlPullParser::END_DOCUMENT) &&
            (event != XmlPullParser::END_TAG || in.getDepth() < outerDepth)) {
        if (event == XmlPullParser::START_TAG) {
            name = in.getName();
            if (TAG_CATEGORIES.equals(name)) {
                attrCount = in.getAttributeCount();
                for (int attrNdx = attrCount - 1; attrNdx >= 0; --attrNdx) {
                    intent.addCategory(in.getAttributeValue(attrNdx));
                }
            } else {
                Log.w("Intent", "restoreFromXml: unknown name=" + name);
                XmlUtils.skipCurrentTag(in);
            }
        }
    }

    return intent;
}
#endif

std::string Intent::normalizeMimeType(const std::string& type) {
    // AOSP: type.trim().toLowerCase(Locale.ROOT) — "" is the port's null.
    std::string trimmed;
    const size_t first = type.find_first_not_of(" \t\r\n\f");
    if (first != std::string::npos) {
        const size_t last = type.find_last_not_of(" \t\r\n\f");
        trimmed = type.substr(first, last - first + 1);
    }
    std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    const auto semicolonIndex = trimmed.find(';');
    if (semicolonIndex != std::string::npos) {
        return trimmed.substr(0, semicolonIndex);
    }
    return trimmed;
}
#if 0
void Intent::prepareToLeaveProcess(Context* context) {
    const bool leavingPackage = (mComponent == nullptr)
            || !Objects.equals(mComponent.getPackageName(), context.getPackageName());
    prepareToLeaveProcess(leavingPackage);
}

void Intent::prepareToLeaveProcess(bool leavingPackage) {
    setAllowFds(false);

    if (mSelector != nullptr) {
        mSelector.prepareToLeaveProcess(leavingPackage);
    }
    if (mClipData != nullptr) {
        mClipData.prepareToLeaveProcess(leavingPackage, getFlags());
    }

    if (mExtras != null && !mExtras.isParcelled()) {
        final Object intent = mExtras.get(Intent.EXTRA_INTENT);
        if (intent instanceof Intent) {
            ((Intent) intent).prepareToLeaveProcess(leavingPackage);
        }
    }

    if (mAction != null && mData != null && StrictMode.vmFileUriExposureEnabled()
            && leavingPackage) {
        switch (mAction) {
            case ACTION_MEDIA_REMOVED:
            case ACTION_MEDIA_UNMOUNTED:
            case ACTION_MEDIA_CHECKING:
            case ACTION_MEDIA_NOFS:
            case ACTION_MEDIA_MOUNTED:
            case ACTION_MEDIA_SHARED:
            case ACTION_MEDIA_UNSHARED:
            case ACTION_MEDIA_BAD_REMOVAL:
            case ACTION_MEDIA_UNMOUNTABLE:
            case ACTION_MEDIA_EJECT:
            case ACTION_MEDIA_SCANNER_STARTED:
            case ACTION_MEDIA_SCANNER_FINISHED:
            case ACTION_MEDIA_SCANNER_SCAN_FILE:
            case ACTION_PACKAGE_NEEDS_VERIFICATION:
            case ACTION_PACKAGE_VERIFIED:
                // Ignore legacy actions
                break;
            default:
                mData.checkFileUriExposed("Intent.getData()");
        }
    }

    if (mAction != null && mData != null && StrictMode.vmContentUriWithoutPermissionEnabled()
            && leavingPackage) {
        switch (mAction) {
            case ACTION_PROVIDER_CHANGED:
            case QuickContact.ACTION_QUICK_CONTACT:
                // Ignore actions that don't need to grant
                break;
            default:
                mData.checkContentUriWithoutPermission("Intent.getData()", getFlags());
        }
    }
}

void Intent::prepareToEnterProcess() {
    // We just entered destination process, so we should be able to read all
    // parcelables inside.
    setDefusable(true);

    if (mSelector != nullptr) {
        mSelector.prepareToEnterProcess();
    }
    if (mClipData != nullptr) {
        mClipData.prepareToEnterProcess();
    }

    if (mContentUserHint != UserHandle.USER_CURRENT) {
        if (UserHandle.getAppId(Process.myUid()) != Process.SYSTEM_UID) {
            fixUris(mContentUserHint);
            mContentUserHint = UserHandle.USER_CURRENT;
        }
    }
}

bool Intent::hasWebURI() {
    if (getData() == nullptr) {
        return false;
    }
    const std::string scheme = getScheme();
    if (TextUtils.isEmpty(scheme)) {
        return false;
    }
    return false;//scheme.equals(IntentFilter.SCHEME_HTTP) || scheme.equals(IntentFilter.SCHEME_HTTPS);
}

bool Intetn::isWebIntent() {
    return ACTION_VIEW.equals(mAction)
            && hasWebURI();
}

void Intent::fixUris(int contentUserHint) {
    Uri data = getData();
    if (data != nullptr) {
        mData = maybeAddUserId(data, contentUserHint);
    }
    if (mClipData != nullptr) {
        mClipData.fixUris(contentUserHint);
    }
    std::string action = getAction();
    if (ACTION_SEND.equals(action)) {
        final Uri stream = getParcelableExtra(EXTRA_STREAM);
        if (stream != nullptr) {
            putExtra(EXTRA_STREAM, maybeAddUserId(stream, contentUserHint));
        }
    } else if (ACTION_SEND_MULTIPLE.equals(action)) {
        final ArrayList<Uri> streams = getParcelableArrayListExtra(EXTRA_STREAM);
        if (streams != nullptr) {
            ArrayList<Uri> newStreams = new ArrayList<Uri>();
            for (int i = 0; i < streams.size(); i++) {
                newStreams.add(maybeAddUserId(streams.get(i), contentUserHint));
            }
            putParcelableArrayListExtra(EXTRA_STREAM, newStreams);
        }
    } else if (MediaStore.ACTION_IMAGE_CAPTURE.equals(action)
            || MediaStore.ACTION_IMAGE_CAPTURE_SECURE.equals(action)
            || MediaStore.ACTION_VIDEO_CAPTURE.equals(action)) {
        final Uri output = getParcelableExtra(MediaStore.EXTRA_OUTPUT);
        if (output != nullptr) {
            putExtra(MediaStore.EXTRA_OUTPUT, maybeAddUserId(output, contentUserHint));
        }
    }
 }

bool Intent::migrateExtraStreamToClipData() {
    // Refuse to touch if extras already parcelled
    if (mExtras != null && mExtras.isParcelled()) return false;

    // Bail when someone already gave us ClipData
    if (getClipData() != nullptr) return false;

    final std::string action = getAction();
    if (ACTION_CHOOSER.equals(action)) {
        // Inspect contained intents to see if we need to migrate extras. We
        // don't promote ClipData to the parent, since ChooserActivity will
        // already start the picked item as the caller, and we can't combine
        // the flags in a safe way.

        bool migrated = false;
        try {
            final Intent intent = getParcelableExtra(EXTRA_INTENT);
            if (intent != nullptr) {
                migrated |= intent.migrateExtraStreamToClipData();
            }
        } catch (ClassCastException e) {
        }
        try {
            final Parcelable[] intents = getParcelableArrayExtra(EXTRA_INITIAL_INTENTS);
            if (intents != nullptr) {
                for (int i = 0; i < intents.length; i++) {
                    final Intent intent = (Intent) intents[i];
                    if (intent != nullptr) {
                        migrated |= intent.migrateExtraStreamToClipData();
                    }
                }
            }
        } catch (ClassCastException e) {
        }
        return migrated;

    } else if (ACTION_SEND.equals(action)) {
        try {
            final Uri stream = getParcelableExtra(EXTRA_STREAM);
            final CharSequence text = getCharSequenceExtra(EXTRA_TEXT);
            final std::string htmlText = getStringExtra(EXTRA_HTML_TEXT);
            if (stream != null || text != null || htmlText != nullptr) {
                final ClipData clipData = new ClipData(
                        null, new std::string[] { getType() },
                        new ClipData.Item(text, htmlText, null, stream));
                setClipData(clipData);
                addFlags(FLAG_GRANT_READ_URI_PERMISSION);
                return true;
            }
        } catch (ClassCastException e) {
        }

    } else if (ACTION_SEND_MULTIPLE.equals(action)) {
        try {
            final ArrayList<Uri> streams = getParcelableArrayListExtra(EXTRA_STREAM);
            final ArrayList<CharSequence> texts = getCharSequenceArrayListExtra(EXTRA_TEXT);
            final ArrayList<String> htmlTexts = getStringArrayListExtra(EXTRA_HTML_TEXT);
            int num = -1;
            if (streams != nullptr) {
                num = streams.size();
            }
            if (texts != nullptr) {
                if (num >= 0 && num != texts.size()) {
                    // Wha...!  F- you.
                    return false;
                }
                num = texts.size();
            }
            if (htmlTexts != nullptr) {
                if (num >= 0 && num != htmlTexts.size()) {
                    // Wha...!  F- you.
                    return false;
                }
                num = htmlTexts.size();
            }
            if (num > 0) {
                final ClipData clipData = new ClipData(
                        null, new std::string[] { getType() },
                        makeClipItem(streams, texts, htmlTexts, 0));

                for (int i = 1; i < num; i++) {
                    clipData.addItem(makeClipItem(streams, texts, htmlTexts, i));
                }

                setClipData(clipData);
                addFlags(FLAG_GRANT_READ_URI_PERMISSION);
                return true;
            }
        } catch (ClassCastException e) {
        }
    } else if (MediaStore.ACTION_IMAGE_CAPTURE.equals(action)
            || MediaStore.ACTION_IMAGE_CAPTURE_SECURE.equals(action)
            || MediaStore.ACTION_VIDEO_CAPTURE.equals(action)) {
        final Uri output;
        try {
            output = getParcelableExtra(MediaStore.EXTRA_OUTPUT);
        } catch (ClassCastException e) {
            return false;
        }
        if (output != nullptr) {
            setClipData(ClipData.newRawUri("", output));
            addFlags(FLAG_GRANT_WRITE_URI_PERMISSION|FLAG_GRANT_READ_URI_PERMISSION);
            return true;
        }
    }

    return false;
}

std::string Intent::dockStateToString(int dock) {
    switch (dock) {
        case EXTRA_DOCK_STATE_HE_DESK:
            return "EXTRA_DOCK_STATE_HE_DESK";
        case EXTRA_DOCK_STATE_LE_DESK:
            return "EXTRA_DOCK_STATE_LE_DESK";
        case EXTRA_DOCK_STATE_CAR:
            return "EXTRA_DOCK_STATE_CAR";
        case EXTRA_DOCK_STATE_DESK:
            return "EXTRA_DOCK_STATE_DESK";
        case EXTRA_DOCK_STATE_UNDOCKED:
            return "EXTRA_DOCK_STATE_UNDOCKED";
        default:
            return Integer.toString(dock);
    }
}

private static ClipData.Item makeClipItem(ArrayList<Uri> streams, ArrayList<CharSequence> texts,
        ArrayList<String> htmlTexts, int which) {
    Uri uri = streams != null ? streams.get(which) : null;
    CharSequence text = texts != null ? texts.get(which) : null;
    std::string htmlText = htmlTexts != null ? htmlTexts.get(which) : null;
    return new ClipData.Item(text, htmlText, null, uri);
}
#endif

bool Intent::isDocument() const{
    return (mFlags & FLAG_ACTIVITY_NEW_DOCUMENT) == FLAG_ACTIVITY_NEW_DOCUMENT;
}
};
