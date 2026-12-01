#ifndef __COMPONENTNAME_H__
#define __COMPONENTNAME_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
/*********************************************************************************
 * Port of android.content.ComponentName — an opaque identifier for an application component
 * (an Activity/Service/etc.), defined by package name + class name. CDROID uses it to name the
 * Window ("Activity") a navigation <activity> destination targets; the package→Window lookup lives
 * at the Context.startActivity seam (cf. FragmentFactory + REGISTER_FRAGMENT).
 *********************************************************************************/
#include <string>
namespace cdroid{

class CDROID_PUBLIC_API ComponentName{
public:
    ComponentName() = default;
    ComponentName(const std::string& pkg, const std::string& cls) : mPackage(pkg), mClass(cls) {}

    const std::string& getPackageName() const { return mPackage; }
    const std::string& getClassName() const { return mClass; }

    // AOSP null ComponentName ⇔ the port's default-constructed empty value.
    bool isEmpty() const { return mPackage.empty() && mClass.empty(); }

    // android-36 ComponentName.getShortClassName: the class with the package
    // prefix abbreviated to "." when the class is a package suffix.
    std::string getShortClassName() const {
        if (mClass.compare(0, mPackage.size(), mPackage) == 0) {
            const size_t PN = mPackage.size(), CN = mClass.size();
            if (CN > PN && mClass[PN] == '.') {
                return mClass.substr(PN);
            }
        }
        return mClass;
    }

    // android-36 ComponentName.flattenToShortString: "pkg/shortClass" — the
    // form Intent.toUriInner encodes into component= entries.
    std::string flattenToShortString() const {
        return mPackage + "/" + getShortClassName();
    }

    // android-36 ComponentName.unflattenFromString: inverse of flattenToString
    // / flattenToShortString; "/.Cls" re-expands against the package. A null
    // return ⇔ the empty ComponentName.
    static ComponentName unflattenFromString(const std::string& str) {
        const size_t sep = str.find('/');
        if (sep == std::string::npos || (sep + 1) >= str.size()) {
            return ComponentName();
        }
        const std::string pkg = str.substr(0, sep);
        std::string cls = str.substr(sep + 1);
        if (!cls.empty() && cls[0] == '.') {
            cls = pkg + cls;
        }
        return ComponentName(pkg, cls);
    }

    // android.flattenToShortString / flattenToString: "package/class" (class only if no package).
    std::string getFlatClassName() const {
        return mPackage.empty() ? mClass : (mPackage + "/" + mClass);
    }
    std::string flattenToString() const { return getFlatClassName(); }

    bool equals(const ComponentName& o) const { return mPackage == o.mPackage && mClass == o.mClass; }
    bool operator==(const ComponentName& o) const { return equals(o); }
    bool operator!=(const ComponentName& o) const { return !equals(o); }

    std::string toString() const {
        std::string s = "ComponentInfo{";
        s += getFlatClassName();
        s += "}";
        return s;
    }
private:
    std::string mPackage;
    std::string mClass;

public:
    /* android-36 ComponentName.java:346-351/:381-385 — the parcel format is
     * the two strings. The AOSP static's null handling maps onto the port's
     * value semantics: an empty ComponentName parcels as two empty strings
     * and reads back empty (the class's null analog). */
    static void writeToParcel(const ComponentName& c, Parcel& out) {
        out.writeString(c.mPackage);
        out.writeString(c.mClass);
    }

    static ComponentName readFromParcel(Parcel& in) {
        const std::string pkg = in.readString();
        const std::string cls = in.readString();
        return ComponentName(pkg, cls);
    }
};

}//namespace
#endif
