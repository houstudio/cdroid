#ifndef __PARCELABLE_H__
#define __PARCELABLE_H__
#include <core/cdroidefs.h>
#include <string>
namespace cdroid{
class Parcel;   // cdroid::Parcel (core/parcel.h) - the parcel channel Parcelable writes into
/* java.io.Serializable — the marker interface. The port's translation is an
 * empty tag base: putExtra(String, Serializable)/getSerializableExtra store
 * and cast the borrowed pointer (in-memory semantics; the wire format is the
 * binder-domain deferral). */
class CDROID_PUBLIC_API Serializable {
public:
    virtual ~Serializable() = default;   // dynamic_cast needs polymorphism
};

class CDROID_PUBLIC_API Parcelable {
public:

    /**
     * Flag for use with {@link #writeToParcel}: the object being written
     * is a return value, that is the result of a function such as
     * "<code>Parcelable someFunction()</code>",
     * "<code>void someFunction(out Parcelable)</code>", or
     * "<code>void someFunction(inout Parcelable)</code>".  Some implementations
     * may want to release resources at this point.
     */
    static constexpr int PARCELABLE_WRITE_RETURN_VALUE = 0x0001;

    /**
     * Flag for use with {@link #writeToParcel}: a parent object will take
     * care of managing duplicate state/data that is nominally replicated
     * across its inner data members.  This flag instructs the inner data
     * types to omit that data during marshaling.  Exact behavior may vary
     * on a case by case basis.
     * @hide
     */
    static constexpr int PARCELABLE_ELIDE_DUPLICATES = 0x0002;

    /*
     * Bit masks for use with {@link #describeContents}: each bit represents a
     * kind of object considered to have potential special significance when
     * marshalled.
     */


    /**
     * Descriptor bit used with {@link #describeContents()}: indicates that
     * the Parcelable object's flattened representation includes a file descriptor.
     *
     * @see #describeContents()
     */
    static constexpr int CONTENTS_FILE_DESCRIPTOR = 0x0001;

    /**
     * Describe the kinds of special objects contained in this Parcelable
     * instance's marshaled representation. For example, if the object will
     * include a file descriptor in the output of {@link #writeToParcel(Parcel, int)},
     * the return value of this method must include the
     * {@link #CONTENTS_FILE_DESCRIPTOR} bit.
     *
     * @return a bitmask indicating the set of special object types marshaled
     * by this Parcelable object instance.
     */
public:
    virtual ~Parcelable() = default;
    virtual int describeContents(){return 0;}

    /**
     * The dispatch name writeParcelableCreator writes (Java's getClass()
     * .getName(); C++ has no reflection — the name is the registry key the
     * class registered its creator under).
     */
    const std::string& getParcelName()const{return mParcelName;}
    void setParcelName(const std::string&name){mParcelName=name;}

    /**
     * Flatten this object in to a Parcel.
     *
     * @param dest The Parcel in which the object should be written.
     * @param flags Additional flags about how the object should be written.
     * May be 0 or {@link #PARCELABLE_WRITE_RETURN_VALUE}.
     */
    virtual void writeToParcel(Parcel& dest,int flags){};
private:
    std::string mParcelName;
};

/* CREATOR registration: Java's `public static final Parcelable.Creator<T>
 * CREATOR` resolved by name at read time; the port registers a factory under
 * the AOSP class name. Both macros define a namespace-scope static registrar
 * whose ctor runs before main (the DECLARE_WIDGET / REGISTER_BEHAVIOR
 * idiom) — they are for the class's .cc ONLY: a header-side expansion would
 * register once per including TU. The registered objects carry the name
 * (setParcelName) so writeParcelableCreator writes it. */
#define REGISTER_PARCEL_CREATOR(CLS, NAME)                              \
    static struct CLS##_ParcelCreatorRegistration {                     \
        CLS##_ParcelCreatorRegistration() {                             \
            ::cdroid::Parcel::registerCreator(NAME, [](::cdroid::Parcel& p) \
                    -> ::cdroid::Parcelable* {                           \
                auto* obj = CLS::createFromParcel(p);                   \
                obj->setParcelName(NAME);                               \
                return obj;                                             \
            });                                                          \
        }                                                                \
    } CLS##_parcelCreatorRegistration;

/* Nested-class form (AOSP's SavedState inner classes): the class token is
 * a qualified name (DrawerLayout::SavedState) that cannot be token-pasted,
 * so the registrar tag rides a separate TAG argument. Constructs through
 * the Parcel ctor — AOSP's CREATOR: new SavedState(in). Same .cc-only rule. */
#define REGISTER_PARCEL_CREATOR_NESTED(CLS, TAG, NAME)                   \
    static struct TAG##_ParcelCreatorRegistration {                      \
        TAG##_ParcelCreatorRegistration() {                              \
            ::cdroid::Parcel::registerCreator(NAME, [](::cdroid::Parcel& p) \
                    -> ::cdroid::Parcelable* {                           \
                auto* obj = new CLS(p);                                  \
                obj->setParcelName(NAME);                                \
                return obj;                                              \
            });                                                           \
        }                                                                 \
    } TAG##_parcelCreatorRegistration;
}/*endof namespace*/
#endif
