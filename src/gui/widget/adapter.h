/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __ADAPTER_H__
#define __ADAPTER_H__
#include <core/cdroidefs.h>
#include <view/viewgroup.h>
#include <widget/textview.h>
#include <widget/filterable.h>   // Filterable: ArrayAdapter's second face
#include <core/callbackbase.h>   // EventSet: the copy-stable identity base
#include <content/resources.h>   // Resources::Theme (drop-down theme face)
#include <content/contextthemewrapper.h>   // drop-down themed inflater context (36 ArrayAdapter)
#include <text/textutils.h>      // TextUtils::utf16_utf8 (createFromResource)
#include <functional>
#include <memory>
#include <mutex>
#include <type_traits>

namespace cdroid{
/* Value-semantic data observer (the port's EventSet idiom replaces the
 * former observer INTERFACE): EventSet gives copies a shared, comparable
 * identity, so a stored copy unregisters its source while the callbacks
 * stay plain std::function; no observer OBJECT is ever new'd or deleted.
 * Hosts capture a liveness token inside the lambda: a dead host no-ops
 * instead of dangling (AOSP's GC-pinned reference, ported). The former
 * clearSavedState() hook had only empty overrides and is gone. */
class CDROID_PUBLIC_API DataSetObserver:public EventSet{
public:
    std::function<void()> onChanged;
    std::function<void()> onInvalidated;
    /* "Has at least one callback" — the registered sentinel for teardown
     * paths (an onInvalidated-only observer must not read as absent). */
    explicit operator bool() const {
        return static_cast<bool>(onChanged) || static_cast<bool>(onInvalidated);
    }
};

/* android.database.DataSetObservable, in the RecyclerView
 * AdapterDataObservable shape (recyclerview.h): unique_ptr heap slots +
 * retirement graveyard (a mid-notify unregister must not free the slot a
 * snapshot holds), thin pointer snapshots reverse-marched
 * (Observable.notifyCallbacks), NotifyScope gates the grave sweep to the
 * outermost notify (observers may re-notify synchronously). */
class CDROID_PUBLIC_API DataSetObservable{
private:
    std::vector<std::unique_ptr<DataSetObserver>> mObservers;
    std::vector<std::unique_ptr<DataSetObserver>> mRetiredObservers;
    int mNotifyDepth = 0;
    struct CDROID_PUBLIC_API NotifyScope {
        DataSetObservable& host;
        explicit NotifyScope(DataSetObservable& h) : host(h) { ++host.mNotifyDepth; }
        ~NotifyScope() { if (--host.mNotifyDepth == 0) host.mRetiredObservers.clear(); }
    };
public:
    bool empty() const { return mObservers.empty(); }
    void registerObserver(const DataSetObserver& observer);
    void unregisterObserver(const DataSetObserver& observer);
    void notifyChanged();
    void notifyInvalidated();
};

struct CDROID_PUBLIC_API SectionIndexer{
    std::function<std::vector<void*>()>getSections;
    std::function<int(int)>getPositionForSection;
    std::function<int(int)>getSectionForPosition;
};

class CDROID_PUBLIC_API Adapter{
protected:
    bool mNotifyOnChange;
    // android.widget.BaseAdapter autofill surface (BaseAdapter.java:86-100):
    // CharSequence[] defaults null (an empty vector here - the established
    // assertNull -> empty mapping).
    std::vector<std::string> mAutofillOptions;
public:
    Adapter(){
        mNotifyOnChange = true;   // AOSP BaseAdapter: notifyOnChange defaults true
    }
    virtual ~Adapter(){};
    void setNotifyOnChange(bool notifyOnChange) {
        mNotifyOnChange = notifyOnChange;
    }
    /** BaseAdapter.java:91 - the autofill options set below, or none. */
    virtual std::vector<std::string> getAutofillOptions() const {
        return mAutofillOptions;
    }
    /** BaseAdapter.java:98. */
    void setAutofillOptions(const std::vector<std::string>& options) {
        mAutofillOptions = options;
    }
    /* Value semantics: the observer is COPIED into the registry (the
     * caller keeps its own copy to unregister by identity). */
    virtual void registerDataSetObserver(const DataSetObserver& observer);
    virtual void unregisterDataSetObserver(const DataSetObserver& observer);
    virtual void notifyDataSetChanged();
    virtual void notifyDataSetInvalidated();
    virtual int  getCount()const=0;
    virtual void*getItem(int position)const=0;
    virtual long getItemId(int position)const;
    virtual bool hasStableIds()const;
    virtual View*getView(int position, View* convertView, ViewGroup* parent)=0;
    virtual int  getItemViewType(int position)const;
    virtual int  getViewTypeCount()const;
    virtual bool isEmpty()const;

    virtual bool areAllItemsEnabled()const;//for listadapter
    virtual bool isEnabled(int position)const;//for listadapter
    virtual View*getDropDownView(int position, View* convertView, ViewGroup* parent);//only for spinneradapter
private:
    DataSetObservable mObservers;   // AOSP BaseAdapter: final DataSetObservable mDataSetObservable
};

typedef Adapter ListAdapter,SpinnerAdapter,BaseAdapter;

// AOSP ArrayAdapter item -> CharSequence: strings verbatim, arithmetic via
// std::to_string (AOSP calls toString() — every Java object has it). Custom
// types have no reflection hook here: they degrade to the EMPTY string and
// must specialize AdapterItemText<T> if they want text binding, filtering
// or completion. The tag dispatch keeps the primary compilable for any T —
// a hard error would break every ArrayAdapter<CustomType> instantiation
// through the (vtable-required) ArrayFilter::convertResultToString body.
template <typename U> struct AdapterItemText {
private:
    template <typename V> static auto get_impl(const V& v, int) -> decltype(std::to_string(v)) { return std::to_string(v); }
    template <typename V> static std::string get_impl(const V&, long) { return std::string(); }
public:
    static std::string get(const U& v){ return get_impl(v, int{}); }
};
template <> struct AdapterItemText<std::string> { static const std::string& get(const std::string& v){ return v; } };

// AOSP String.toLowerCase() is locale-aware Unicode; this port folds ASCII
// only (seam: accented Latin is not case-folded, TODO full case-fold).
inline std::string AdapterItemLower(const std::string& s){
    std::string r(s);
    for (auto& c : r) c = (char)tolower((unsigned char)c);
    return r;
}

/* AOSP android.widget.ArrayAdapter (android-36 reference). The Filterable
 * face powers AbsListView text filtering and AutoCompleteTextView.
 * OWNERSHIP CONTRACT: like every adapter, instances are borrowed by their
 * views — the adapter must outlive the view tree (and any in-flight filter
 * round) attached to it; the dtor quiesces the filter worker before the
 * derived state dies, but the DATA here must still be alive when views go. */
template<class T>
class ArrayAdapter:public Adapter, public Filterable{
private:
    std::vector<T> mObjects;
    // AOSP mOriginalValues/mLock/mFilter (filter state). AOSP gates on
    // `mOriginalValues == null` ("no filtering happened yet"); a vector has
    // no null state, so mOriginalValuesInitialized carries that meaning.
    std::vector<T> mOriginalValues;
    bool mOriginalValuesInitialized = false;
    // AOSP `final Object mLock`. Guards mObjects/mOriginalValues between the
    // main-thread mutators below and ArrayFilter (performFiltering runs on
    // the Filter worker thread). Lock ONLY around the list mutation/copy and
    // notify AFTER releasing: observer callbacks may re-enter (std::mutex is
    // not reentrant; Java's synchronized is — AOSP parity in shape only).
    mutable std::mutex mLock;
    Filter* mFilter = nullptr;  // lazily created by getFilter(); owned
    Resources::Theme* mDropDownTheme = nullptr;  // owned copy (see setDropDownViewTheme)
    // 36 ArrayAdapter.setDropDownViewTheme: a theme different from the
    // context's own wraps a ContextThemeWrapper whose inflater inflates the
    // drop-down views (ArrayAdapter.java:487-491).
    ContextThemeWrapper* mDropDownContext = nullptr;
    // AOSP mObjectsFromResources: true only for adapters built by
    // createFromResource (the 5-arg private ctor's boolean). Gates the
    // getAutofillOptions() fallback below (ArrayAdapter.java:545).
    bool mObjectsFromResources = false;
protected:
    Context* mContext;
    int  mFieldId;
    int mResource;
    int mDropDownResource;
private:
     // AOSP ArrayAdapter.createViewFromResource (verbatim structure):
     // inflate with the real parent (attachToRoot=false), whole view is the
     // TextView when mFieldId==0, and ALWAYS (re)bind the text — recycled
     // convertView included (the bind was missing entirely before, leaving
     // spinner dropdown items blank).
     View* createViewFromResource(LayoutInflater* inflater, int position, View* convertView, ViewGroup* parent, int resource) {
        /* AOSP relies on ArrayList.get throwing IndexOutOfBoundsException for
         * out-of-bounds positions; std::vector operator[] is UB — the port
         * throws the translated exception explicitly. */
        if (position < 0 || position >= (int)mObjects.size()) {
            throw std::out_of_range("ArrayAdapter: position " + std::to_string(position)
                    + " out of bounds [0," + std::to_string(mObjects.size()) + ")");
        }
        View* view = convertView;
        if (view == nullptr && resource != 0) {
            // 36:419 - the caller decides which inflater (default vs themed
            // drop-down) supplies the row.
            view = inflater->inflate(resource, parent, false);
        }
        TextView* text;
        if (mFieldId == 0) {
            text = dynamic_cast<TextView*>(view);
        } else {
            text = dynamic_cast<TextView*>(view->findViewById(mFieldId));
        }
        if (text == nullptr) {
            // 36 (ArrayAdapter.java:445-448): a resource that is not a
            // TextView is a hard IllegalStateException, not a silently
            // unbound view.
            throw std::runtime_error(
                    "ArrayAdapter requires the resource ID to be a TextView");
        }
        text->setText(AdapterItemText<T>::get(getItemAt(position)));
        return view;
    }

    /* AOSP ArrayAdapter.ArrayFilter (line-by-line): a prefix constraint
     * keeps items whose whole text — or any space-separated word of it —
     * starts with the case-folded prefix; a null/empty constraint restores
     * the original values (Filter's empty-string == null contract). Runs on
     * the Filter worker thread; results land on the main thread.
     * The result list is SHARED-OWNED by the results object
     * (FilterResults::owned; values[0] stays the AOSP `Object values` slot
     * view), so publishResults takes it over with a move and never
     * hand-deletes a payload — the retired hack parked a raw heap
     * std::vector<T>* in values[0] and freed it in publishResults to
     * smuggle ownership through the old by-value transport. */
    class CDROID_PUBLIC_API ArrayFilter:public Filter{
    private:
        ArrayAdapter<T>* mOuter; // the Java inner class's outer reference
    public:
        explicit ArrayFilter(ArrayAdapter<T>* outer):mOuter(outer){}
    protected:
        std::shared_ptr<FilterResults> performFiltering(const std::string& prefix) override {
            // AOSP: final FilterResults results = new FilterResults();
            std::shared_ptr<FilterResults> results = std::make_shared<FilterResults>();

            if (!mOuter->mOriginalValuesInitialized) {
                std::lock_guard<std::mutex> lock(mOuter->mLock);
                mOuter->mOriginalValues = mOuter->mObjects;
                mOuter->mOriginalValuesInitialized = true;
            }

            if (prefix.empty()) {
                // AOSP null constraint: restore the original data.
                std::shared_ptr<std::vector<T>> list;
                {
                    std::lock_guard<std::mutex> lock(mOuter->mLock);
                    list = std::make_shared<std::vector<T>>(mOuter->mOriginalValues);
                }
                results->owned = list;                  // rides the results object (GC stand-in)
                results->values.push_back(list.get());  // AOSP: results.values = list
                results->count = (int)list->size();
            } else {
                const std::string prefixString = AdapterItemLower(prefix);

                std::shared_ptr<std::vector<T>> values;
                {
                    std::lock_guard<std::mutex> lock(mOuter->mLock);
                    values = std::make_shared<std::vector<T>>(mOuter->mOriginalValues);
                }

                std::shared_ptr<std::vector<T>> newValues = std::make_shared<std::vector<T>>();
                const size_t count = values->size();
                for (size_t i = 0; i < count; i++) {
                    const T& value = (*values)[i];
                    const std::string valueText = AdapterItemLower(AdapterItemText<T>::get(value));

                    // First match against the whole, non-splitted value
                    if (valueText.compare(0, prefixString.size(), prefixString) == 0) {
                        newValues->push_back(value);
                    } else {
                        // AOSP String.split(" "): then match each word
                        size_t start = 0;
                        while (start < valueText.size()) {
                            const size_t sp = valueText.find(' ', start);
                            const size_t end = (sp == std::string::npos) ? valueText.size() : sp;
                            const std::string word = valueText.substr(start, end - start);
                            if (!word.empty() &&
                                word.compare(0, prefixString.size(), prefixString) == 0) {
                                newValues->push_back(value);
                                break;
                            }
                            if (sp == std::string::npos) break;
                            start = sp + 1;
                        }
                    }
                }
                results->owned = newValues;                  // rides the results object
                results->values.push_back(newValues.get());  // AOSP: results.values = newValues
                results->count = (int)newValues->size();
            }

            return results;
        }
        void publishResults(const std::string&, FilterResults& results) override {
            // AOSP does NOT lock here: after the first round the worker only
            // ever reads mOriginalValues, and this runs on the main thread
            // against main-thread UI consumers.
            // AOSP: mObjects = (List<T>) results.values — the consumer TAKES
            // OVER the list. Ownership rides FilterResults::owned (shared),
            // so this is a plain move and the shared_ptr frees the vector
            // after; no hand-delete of a values[0] payload (hack retired).
            std::shared_ptr<std::vector<T>> newValues =
                    std::static_pointer_cast<std::vector<T>>(results.owned);
            results.owned.reset();
            results.values.clear();
            // AOSP assigns unconditionally; an exception-path empty result
            // carries a null list and a null mObjects reports count 0 — a
            // vector has no null state, so clear() is that translation.
            if (newValues != nullptr) {
                mOuter->mObjects = std::move(*newValues);
            } else {
                mOuter->mObjects.clear();
            }
            if (results.count > 0) {
                mOuter->notifyDataSetChanged();
            } else {
                mOuter->notifyDataSetInvalidated();
            }
        }
    public:
        std::string convertResultToString(void* resultValue) const override {
            // AOSP Filter.convertResultToString: null -> "" (the base's null
            // arm; this override must keep it — a null selection reached the
            // typed deref and crashed, found by CTS ConvertSelectionToString).
            if (resultValue == nullptr) return std::string();
            // AOSP: resultValue.toString() — AdapterItemText bridges typed items.
            return AdapterItemText<T>::get(*static_cast<const T*>(resultValue));
        }
    };
public:
    ArrayAdapter():Adapter(){
        mContext = nullptr;
        mFieldId = 0;
    }
    ArrayAdapter(Context*context,int resource,int textViewResourceId/*,onSetTextListener setfun=nullptr*/){
        // AOSP assigns mInflater = LayoutInflater.from(context) in the ctor;
        // from(null) is the NullPointerException the CTS null-context case
        // expects (translated to an explicit throw - the port's inflater is
        // created lazily, so the deref would otherwise never happen).
        if (context == nullptr) {
            throw std::invalid_argument(
                    "ArrayAdapter: null context (LayoutInflater.from(null) NPE)");
        }
        mContext = context;
        mResource= resource;
        mDropDownResource = resource;
        mFieldId = textViewResourceId;
    }
    ~ArrayAdapter() override {
        // AOSP relies on GC. C++: quiesce any in-flight filter round BEFORE
        // this object's data members die (Filter::quiesce joins the worker,
        // which may be inside performFiltering reading mOuter->mObjects),
        // then free the owned filter.
        if (mFilter != nullptr) mFilter->quiesce();
        delete mFilter;
        delete mDropDownTheme;
        delete mDropDownContext;
    }
    /** ArrayAdapter.java:383 - the context this adapter creates views with. */
    Context* getContext() const { return mContext; }
    /* ArrayAdapter.java:536-552 getAutofillOptions override: explicitly-set
     * options win (an empty vector = "not set" here); otherwise adapters
     * built from a static resource report their items as the options. */
    std::vector<std::string> getAutofillOptions() const override {
        const std::vector<std::string> explicitOptions = Adapter::getAutofillOptions();
        if (!explicitOptions.empty()) return explicitOptions;
        if (!mObjectsFromResources || mObjects.empty()) return {};
        std::vector<std::string> options;
        options.reserve(mObjects.size());
        for (const T& item : mObjects) options.push_back(AdapterItemText<T>::get(item));
        return options;
    }
    /* ArrayAdapter.java:482-496 - the drop-down theme face, 36-shaped:
     * null clears; the context's own theme reuses the default (unthemed)
     * inflater path; a different theme wraps a ContextThemeWrapper whose
     * inflater inflates drop-down views. getDropDownViewTheme returns the
     * wrapped context's theme (Theme is a by-value view over the engine, so
     * an owned copy backs the pointer return - the engine identity is the
     * Java assertSame analog). */
    void setDropDownViewTheme(const Resources::Theme* theme) {
        delete mDropDownTheme;
        delete mDropDownContext;
        mDropDownTheme = nullptr;
        mDropDownContext = nullptr;
        if (theme == nullptr) return;
        if (theme->_engineHandle() == mContext->getTheme()._engineHandle()) {
            // 36: same theme as the context -> reuse the default inflater.
            mDropDownTheme = new Resources::Theme(mContext->getTheme());
            return;
        }
        mDropDownContext = new ContextThemeWrapper(mContext, *theme);
        mDropDownTheme = new Resources::Theme(mDropDownContext->getTheme());
    }
    Resources::Theme* getDropDownViewTheme() const { return mDropDownTheme; }
    Filter* getFilter() override {
        // AOSP: lazy-create on first use (runs on the main thread — Filter
        // publishes results through a main-looper handler).
        if (mFilter == nullptr) mFilter = new ArrayFilter(this);
        return mFilter;
    }
    /* ArrayAdapter.createFromResource (36:515): array resource -> adapter.
     * AOSP returns ArrayAdapter<CharSequence>; the port instantiates the
     * string form (the established CharSequence mapping), so the factory
     * exists only for T = std::string. Null context throws via the ctor
     * (AOSP: LayoutInflater.from(null) NPE inside the private ctor). */
    template<typename U = T,
             typename std::enable_if<std::is_same<U, std::string>::value, int>::type = 0>
    static ArrayAdapter<std::string>* createFromResource(Context* context,
            int textArrayResId, int textViewResId) {
        // Null context NPEs inside AOSP's private ctor (LayoutInflater.from);
        // this factory derefs the context before that, so translate here.
        if (context == nullptr) {
            throw std::invalid_argument(
                    "ArrayAdapter::createFromResource: null context (LayoutInflater.from(null) NPE)");
        }
        const std::vector<std::u16string> strings =
                context->getResources().getTextArray(textArrayResId);
        std::vector<std::string> items;
        items.reserve(strings.size());
        for (const std::u16string& s : strings) items.push_back(TextUtils::utf16_utf8(s));
        auto* adapter = new ArrayAdapter<std::string>(context, textViewResId, 0);
        adapter->addAll(items);
        // AOSP's 5-arg ctor flags objects-from-resources (drives the
        // getAutofillOptions fallback, ArrayAdapter.java:545).
        adapter->mObjectsFromResources = true;
        return adapter;
    }
    void notifyDataSetChanged() override {
        // AOSP ArrayAdapter: super + re-arm mNotifyOnChange.
        Adapter::notifyDataSetChanged();
        mNotifyOnChange = true;
    }
    bool hasStableIds() const override {
        // AOSP ArrayAdapter override: always true.
        return true;
    }
    void setDropDownViewResource(int resource){
        mDropDownResource = resource;
    }
    void*getItem(int position)const override{
        /* AOSP ArrayList.get throws IndexOutOfBoundsException; the port
         * translates it explicitly (same as createViewFromResource). */
        if (position < 0 || position >= (int)mObjects.size()) {
            throw std::out_of_range("ArrayAdapter: position " + std::to_string(position)
                    + " out of bounds [0," + std::to_string(mObjects.size()) + ")");
        }
        return const_cast<void*>(static_cast<const void*>(&mObjects[position]));
    }
    T& getItemAt(int position){
        /* Same translated bounds contract as getItem above. */
        if (position < 0 || position >= (int)mObjects.size()) {
            throw std::out_of_range("ArrayAdapter: position " + std::to_string(position)
                    + " out of bounds [0," + std::to_string(mObjects.size()) + ")");
        }
        return mObjects[position];
    }
    int getCount()const override {
        return (int)mObjects.size();
    }
    void addAll(const std::vector<T>&items){
        // AOSP addAll(Collection): APPENDS. (The old port replaced the list;
        // every in-tree call site populates a fresh empty adapter, where the
        // two are behaviorally identical — audited 2026-10.)
        {
            std::lock_guard<std::mutex> lock(mLock);
            if (mOriginalValuesInitialized) {
                mOriginalValues.insert(mOriginalValues.end(), items.begin(), items.end());
            } else {
                mObjects.insert(mObjects.end(), items.begin(), items.end());
            }
            // 36:233/259 - dynamic mutation drops the static-resource options.
            mObjectsFromResources = false;
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    void add(const T& obj){
        {
            std::lock_guard<std::mutex> lock(mLock);
            if (mOriginalValuesInitialized) {
                mOriginalValues.push_back(obj);
            } else {
                mObjects.push_back(obj);
            }
            // 36:233 - dynamic mutation drops the static-resource options.
            mObjectsFromResources = false;
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    void insert(const T& obj, int index){
        /* AOSP ArrayList.add(index, e) throws IndexOutOfBoundsException for
         * index < 0 or > size (the insert path at ArrayAdapter.java:289);
         * std::vector::insert at begin()+index is UB there instead. */
        const int size = (int)(mOriginalValuesInitialized
                ? mOriginalValues.size() : mObjects.size());
        if (index < 0 || index > size) {
            throw std::out_of_range("ArrayAdapter: insert index " + std::to_string(index)
                    + " out of bounds [0," + std::to_string(size) + "]");
        }
        {
            std::lock_guard<std::mutex> lock(mLock);
            if (mOriginalValuesInitialized) {
                mOriginalValues.insert(mOriginalValues.begin()+index, obj);
            } else {
                mObjects.insert(mObjects.begin()+index, obj);
            }
            // 36:277 - dynamic mutation drops the static-resource options.
            mObjectsFromResources = false;
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    /* AOSP ArrayAdapter.getPosition: index of obj, or -1. Under an active
     * filter AOSP searches the FILTERED list (mObjects IS the filtered list). */
    int getPosition(const T& obj) const {
        auto it = std::find(mObjects.begin(), mObjects.end(), obj);
        return it == mObjects.end() ? -1 : (int)(it - mObjects.begin());
    }
    /* AOSP ArrayAdapter.sort(Comparator): both the live list and the filter's
     * original snapshot (Comparator.nulls-insensitive order is the caller's). */
    void sort(const std::function<bool(const T&, const T&)>& comparator) {
        {
            std::lock_guard<std::mutex> lock(mLock);
            if (mOriginalValuesInitialized) {
                std::sort(mOriginalValues.begin(), mOriginalValues.end(), comparator);
            } else {
                std::sort(mObjects.begin(), mObjects.end(), comparator);
            }
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    void remove(const T& obj){
        {
            std::lock_guard<std::mutex> lock(mLock);
            if (mOriginalValuesInitialized) {
                auto it = std::find(mOriginalValues.begin(), mOriginalValues.end(), obj);
                if (it != mOriginalValues.end()) mOriginalValues.erase(it);
            } else {
                auto it = std::find(mObjects.begin(), mObjects.end(), obj);
                if (it != mObjects.end()) mObjects.erase(it);
            }
            // 36:314 - dynamic mutation drops the static-resource options.
            mObjectsFromResources = false;
        }
        // AOSP notifies even when the object was not found (no gate here).
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    void removeAt(int idx){
        // CDROID-only helper (no AOSP counterpart). Under an active filter it
        // indexes the FILTERED list; translating the index into
        // mOriginalValues is not well-defined — TODO(DEFERRED).
        {
            std::lock_guard<std::mutex> lock(mLock);
            mObjects.erase(mObjects.begin()+idx);
            // Port-only mutator; same observable contract as remove (36:314).
            mObjectsFromResources = false;
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    void clear(){
        {
            std::lock_guard<std::mutex> lock(mLock);
            // AOSP quirk, kept verbatim: under an active filter clear() wipes
            // only mOriginalValues — the filtered mObjects stay visible.
            if (mOriginalValuesInitialized) {
                mOriginalValues.clear();
            } else {
                mObjects.clear();
            }
            // 36:331 - dynamic mutation drops the static-resource options.
            mObjectsFromResources = false;
        }
        if (mNotifyOnChange) notifyDataSetChanged();
    }
    View*getView(int position, View* convertView, ViewGroup* parent)override{
        // 36:414-417 - the main row ALWAYS inflates through the default
        // (unthemed) inflater.
        return createViewFromResource(LayoutInflater::from(mContext),
                position, convertView, parent, mResource);
    }
    View*getDropDownView(int position, View* convertView, ViewGroup* parent)override{
        // 36:419-424 - drop-down rows inflate through the themed context's
        // inflater when one was set, else the default.
        LayoutInflater* inflater = mDropDownContext
                ? mDropDownContext->getLayoutInflater() : LayoutInflater::from(mContext);
        return createViewFromResource(inflater, position, convertView, parent, mDropDownResource);
    }
};

class CDROID_PUBLIC_API PagerAdapter{
protected:
    DataSetObservable mObservers;   // same registry as Adapter's
    DataSetObserver mViewPagerObserver;   // value; empty callbacks = none set
public:
    static constexpr int POSITION_UNCHANGED =-1;
    static constexpr int POSITION_NONE = -2;
public:
    PagerAdapter();
    virtual ~PagerAdapter();
    virtual int getCount();
    virtual void startUpdate(ViewGroup* container);
    virtual void*instantiateItem(ViewGroup* container, int position);
    virtual void destroyItem(ViewGroup* container, int position, void* object);
    virtual void setPrimaryItem(ViewGroup* container, int position, void* object);
    virtual void finishUpdate(ViewGroup* container);
    virtual bool isViewFromObject(View* view, void* object);
    virtual int getItemPosition(void* object);
    virtual void notifyDataSetChanged();
    virtual Parcelable* saveState();
    virtual void restoreState(Parcelable* state);
    void registerDataSetObserver(const DataSetObserver& observer);
    void unregisterDataSetObserver(const DataSetObserver& observer);
    void setViewPagerObserver(const DataSetObserver& observer);
    virtual std::string getPageTitle(int position){return std::string();}
    /*Returns the proportional width of a given page as a percentage of the
     * ViewPager's measured width from (0.f-1.f]*/
    virtual float getPageWidth(int position){return 1.f;};
};

}//namespace
#endif
