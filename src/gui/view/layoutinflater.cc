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
#include <core/classloader.h>
#include <content/typedvalue.h>
#include <view/viewgroup.h>
#include <view/layoutinflater.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <porting/cdlog.h>
#include <fstream>
#include <iomanip>

namespace cdroid {
using namespace cdroid::internal;

static constexpr const char* TAG_MERGE = "merge";
static constexpr const char* TAG_INCLUDE = "include";
static constexpr const char* TAG_1995 = "blink";
static constexpr const char* TAG_REQUEST_FOCUS = "requestFocus";
static constexpr const char* TAG_TAG = "tag";
static constexpr const char* ATTR_LAYOUT = "layout";
// AOSP LayoutInflater.ATTRS_THEME = { android.R.attr.theme } — sentinel-terminated
// attr-id array (trailing 0), the C++ analog of AOSP's int[].
static const uint32_t ATTRS_THEME[] = { (uint32_t)cdroid::internal::R::attr::theme, 0 };

/* The one true widget registry: ClassLoader<View, Context*, const
   AttributeSet&> (core/classloader.h). LayoutInflater's alias/folding rules
   live in getInflater/registerInflater — unchanged; only the storage is
   unified. Old shape: a static unordered_map here plus 115 static
   InflaterRegister lambdas; new shape: one typed registry. */
typedef cdroid::ClassLoader<cdroid::View, cdroid::Context*, const cdroid::AttributeSet&> WidgetClassLoader;
// Borrowed pointer (nullptr == not registered); the singleton map outlives every inflate.
static const LayoutInflater::ViewInflater* findFactory(const std::string& name) {
    return WidgetClassLoader::instance().findFunction(name);
}
static bool hasFactory(const std::string& name) {
    return WidgetClassLoader::instance().hasFactory(name);
}
/* CDROID seam: from() delegates to the per-Context lazy member (the AOSP
 * ContextImpl.getSystemService(LAYOUT_INFLATER_SERVICE) shape) — the former
 * process-wide static cache keyed by raw Context* retired: it never dropped
 * dead contexts' entries (linear LayoutInflater growth in soak) and address
 * reuse could hand a new context an inflater bound to a dead one. The
 * inflater — and its android:theme wrapper chain (mThemeContexts, the
 * borrowed-context keep-alive below) — now dies with its context. */
LayoutInflater::LayoutInflater(Context*context) {
    mContext = context;
    mFactorySet = false;
}

LayoutInflater*LayoutInflater::from(Context*context) {
    // Null has no callers today (audited); fail soft rather than crash on
    // the member access, matching the old cache's nullptr-entry behavior.
    if (context == nullptr) return nullptr;
    return context->getLayoutInflater();
}

LayoutInflater::ViewInflater LayoutInflater::getInflater(const std::string&name) {
    /* AOSP createViewFromTag: a dotted tag names a precise class and is never
       stripped — an exact registration under any spelling wins first. This is
       what lets an app register its own class under the upstream FQCN while
       the framework keeps the bare simple-name key. */
    if (auto f = findFactory(name)) return *f;

    const size_t pt = name.rfind('.');
    const std::string sname = (pt != std::string::npos) ? name.substr(pt + 1) : name;

    if (pt != std::string::npos) {
        /* Library packages — the android./androidx./support/material families
           the core itself ports, plus app aliases riding the same simple name
           (e.g. androidx.swiperefreshlayout... folding onto an app-registered
           "SwipeRefreshLayout") — fold onto the simple-name key silently. Any
           OTHER dotted tag folding onto a simple-name registration leaves a
           porting fingerprint: upstream such a tag is the app's own subclass,
           and folding silently drops its overridden behavior. */
        static const std::string kFoldingPackages[] = {
            "android.", "androidx.", "com.google.android.material.",
            "com.android.internal."
        };
        bool folding = false;
        for (const auto& prefix : kFoldingPackages) {
            if (name.compare(0, prefix.size(), prefix) == 0) { folding = true; break; }
        }
        auto f2 = findFactory(sname);
        if (f2) {
            if (!folding) {
                LOGW("inflater: '%s' has no exact registration; folding onto '%s'"
                     " (register the FQCN if this is a custom view)",
                     name.c_str(), sname.c_str());
            }
            return *f2;
        }
        return nullptr;
    }

    /* Bare name the registry does not know: PhoneLayoutInflater's
       sClassPrefixList — android.widget., android.webkit., android.app., then
       the base LayoutInflater's android.view. — first registered key wins. */
    static const char* const kClassPrefixes[] = {
        "android.widget.", "android.webkit.", "android.app.", "android.view."
    };
    for (const char* prefix : kClassPrefixes) {
        auto f3 = findFactory(prefix + name);
        if (f3) return *f3;
    }
    return nullptr;
}

bool LayoutInflater::registerInflater(const std::string&name,LayoutInflater::ViewInflater inflater) {
    const bool occupied = hasFactory(name);

    /*disable widget inflater's hack*/
    if(occupied){
        LOGW("%s is already registered",name.c_str());
        return false;
    }
    WidgetClassLoader::instance().registerFunction(name, inflater);
    /* Library FQCNs also answer to their simple name (XML shorthand) — the
       registry analog of PhoneLayoutInflater's prefix list. Only for packages
       the core itself ports, and only while the simple name is free: insert
       is a no-op on an existing key, and an occupied simple name is the
       same-name collision case where the FQCN key above is the exact
       reference. App-package FQCNs stay single-key on purpose. */
    static const std::string kLibraryPrefixes[] = {
        "android.", "androidx.", "com.google.android.material."
    };
    const size_t pt = name.rfind('.');
    if (pt != std::string::npos) {
        for (const auto& prefix : kLibraryPrefixes) {
            if (name.compare(0, prefix.size(), prefix) == 0) {
                WidgetClassLoader::instance().insertFunctionIfAbsent(name.substr(pt + 1), inflater);
                break;
            }
        }
    }
    return true;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
Context*LayoutInflater::getContext()const{
    return mContext;
}

LayoutInflater::Factory LayoutInflater::getFactory()const{
    return mFactory;
}

LayoutInflater::Factory2 LayoutInflater::getFactory2()const{
    return mFactory2;
}

void LayoutInflater::setFactory(const Factory& factory){
    if(mFactorySet){
        throw std::runtime_error("A factory has already been set on this LayoutInflater");
    }
    if(factory==nullptr){
        throw std::invalid_argument("Given factory can not be null");
    }
    mFactorySet = true;
    if(mFactory2==nullptr){
        mFactory = factory;
    }else{
        mFactoryMerger = std::make_shared<FactoryMerger>(factory, nullptr, nullptr, mFactory2);
        mFactory = nullptr;  // reset factory
        mFactory2 = [this](View* parent, const std::string& name, Context* context, const AttributeSet& attrs) -> View* {
            return mFactoryMerger->onCreateView(parent, name, context, attrs);
        };
    }
}

void LayoutInflater::setFactory2(const Factory2& factory){
    if(mFactorySet){
        throw std::runtime_error("A factory has already been set on this LayoutInflater");
    }
    if(factory==nullptr){
        throw std::invalid_argument("Given factory can not be null");
    }
    mFactorySet = true;
    if(mFactory==nullptr){
        mFactory2 = factory;
    }else{
        mFactoryMerger = std::make_shared<FactoryMerger>(nullptr, factory, mFactory, nullptr);
        mFactory = nullptr;
        mFactory2 = [this](View* parent, const std::string& name, Context* context, const AttributeSet& attrs) -> View* {
            return mFactoryMerger->onCreateView(parent, name, context, attrs);
        };
    }
}

void LayoutInflater::setPrivateFactory(const Factory2& factory){
    if(mFactory==nullptr){
        mPrivateFactory = factory;
    }else{
        auto merger = std::make_shared<FactoryMerger>(nullptr, factory, nullptr, mPrivateFactory);
        mPrivateFactory = [merger](View* parent, const std::string& name, Context* context, const AttributeSet& attrs) -> View* {
            return merger->onCreateView(parent, name, context, attrs);
        };
    }
}

LayoutInflater::Filter LayoutInflater::getFilter()const{
    return mFilter;
}

void LayoutInflater::setFilter(const Filter& f){
    mFilter = f;
}

void LayoutInflater::advanceToRootNode(XmlPullParser& parser){
    // Look for the root node.
    int type;
    while ((type = parser.next()) != XmlPullParser::START_TAG &&
        type != XmlPullParser::END_DOCUMENT) {
        // Empty
    }

    if (type != XmlPullParser::START_TAG) {
        throw std::runtime_error(parser.getPositionDescription() + ": No start tag found!");
    }
}

View* LayoutInflater::inflate(XmlPullParser& parser,ViewGroup* root){
    return inflate(parser,root,root!=nullptr);
}

View* LayoutInflater::inflate(XmlPullParser& parser,ViewGroup* root, bool attachToRoot){
    int type;
    View*result = root;
    const AttributeSet& attrs = parser;
    if(!parser){
        return nullptr;
    }
    advanceToRootNode(parser);

    const std::string name = parser.getName();
    if(name.compare(TAG_MERGE)==0){
        if(root==nullptr||!attachToRoot){
             throw std::runtime_error("<merge /> can be used only with a valid "
                            "ViewGroup root and attachToRoot=true");
        }
        rInflate(parser,root,mContext,attrs,false);
    }else{
        View*temp = createViewFromTag(root,name,mContext,attrs,false);
        ViewGroup::LayoutParams*params = nullptr;
        if(root!=nullptr){
            params =root->generateLayoutParams(attrs);
            if(!attachToRoot)temp->setLayoutParams(params);
        }else if(dynamic_cast<ViewGroup*>(temp)){
            params =((ViewGroup*)temp)->generateLayoutParams(attrs);
            temp->setLayoutParams(params);
        }
        rInflateChildren(parser,temp,attrs,true);
        if((root!=nullptr)&&attachToRoot){
            root->addView(temp,params);
            root->requestLayout();
            root->startLayoutAnimation();
        }
        /* AOSP LayoutInflater.inflate tail (LayoutInflater.java:1506-1510):
         * "Decide whether to return the root or the View we just inflated" —
         * result stays the PROVIDED root when root != null && attachToRoot,
         * else the inflated XML root. The port used to always return the XML
         * root (documented divergence at layoutinflater.h); the only two
         * framework consumers that read the return of an attachToRoot=true
         * inflate (the picker spinner delegates' setSaveFromParentEnabled)
         * then hit the delegator itself, which is exactly what AOSP's code
         * does there. */
        result = ((root!=nullptr) && attachToRoot) ? root : temp;
    }
    return result;
}

View* LayoutInflater::inflate(int resource, ViewGroup* root){
    return inflate(resource,root,root!=nullptr);
}

View* LayoutInflater::inflate(int resource, ViewGroup* root, bool attachToRoot){
    auto parser = mContext->getResources().getXml(resource);
    return inflate(*parser,root,attachToRoot);
}

View* LayoutInflater::createView(const std::string& name, const std::string& prefix,const AttributeSet& attrs){
    return createView(mContext,name,prefix,attrs);
}

View* LayoutInflater::createView(Context* viewContext, const std::string& name, const std::string& prefix,const AttributeSet& attrs){
    LayoutInflater::ViewInflater inflater;

    if(name.compare("view")==0){
        // AOSP createViewFromTag: name = attrs.getAttributeValue(null, "class").
        const std::string clsName =  attrs.getClassAttribute();
        inflater = LayoutInflater::getInflater(clsName);
    }else{
        inflater = LayoutInflater::getInflater(name);
    }
    std::string clazz;
    if(inflater==nullptr){
        /* AOSP createView (LayoutInflater.java:701-707): the filter is only
         * consulted AFTER Class.forName RESOLVES the class. An unresolvable
         * name throws ClassNotFoundException without ever reaching
         * mFilter.onLoadClass — the port's analog of the unresolvable name is
         * the unregistered tag, whose fail mode is the null-inflater call
         * below (std::bad_function_call = the thrown ClassNotFound). The old
         * filter consult here ran the filter for names that never resolve
         * (CTS testCreateView's isOnLoadClass assertion tripped). */
        clazz = !prefix.empty()?(prefix+name):name;
    }else{
        if(mFilter!=nullptr){
            auto it = mFilterMap.find(name);
            if(it==mFilterMap.end()){
                clazz = !prefix.empty()?(prefix+name):name;
                const bool allowed = !clazz.empty()&&mFilter(clazz);
                mFilterMap.insert({name,allowed});
                if(!allowed){
                    failNotAllowed(name,prefix,viewContext,attrs);
                }
            }else if(!it->second){
                // AOSP: only the cached NOT-ALLOWED state re-fails; an
                // allowed name proceeds to instantiate (LayoutInflater.java:724).
                failNotAllowed(name,prefix,viewContext,attrs);
            }
        }
    }
    // AOSP createView applies no style here: the tag's style= attribute is
    // resolved natively inside obtainStyledAttributes (binary AXML ResXMLTree
    // path), and each widget's default style comes from the defStyleAttr its
    // constructor resolves (registered via DECLARE_WIDGET2).
    View*view = inflater(viewContext,attrs);
    return view;
}


void LayoutInflater::failNotAllowed(const std::string& name, const std::string& prefix, Context* context,const AttributeSet& attrs) {
    throw std::runtime_error(//getParserStateDescription(context, attrs) +
            ": Class not allowed to be inflated "+ (!prefix.empty() ? (prefix + name) : name));
}

View* LayoutInflater::onCreateView(const std::string& name,const AttributeSet& attrs){
    return createView(name, "android.view.", attrs);
}

View* LayoutInflater::onCreateView(View* parent, const std::string& name,const AttributeSet& attrs){
    return onCreateView(name,attrs);
}

View* LayoutInflater::onCreateView(Context* viewContext, View* parent, const std::string& name,const AttributeSet& attrs){
    /* AOSP onCreateView(Context,...) threads the (possibly themed) view
     * context into createView via mConstructorArgs[0]; the port's
     * constructor-threading equivalent is the context-arg createView below.
     * The old delegation to onCreateView(parent,name,attrs) dropped the
     * wrapper entirely (every themed tag constructed under the inflater's
     * own context - the testOverrideTheme view_outer failure). */
    return createView(viewContext, name, "android.view.", attrs);
}

View* LayoutInflater::createViewFromTag(View* parent,const std::string& name, Context* context,const AttributeSet& attrs,bool ignoreThemeAttr) {
    if (!ignoreThemeAttr) {
        // AOSP: apply a theme wrapper if the tag carries android:theme
        // (a fresh ContextThemeWrapper per encounter there — GC reclaims).
        // CDROID: the per-Context inflater owns the wrappers for the
        // context's lifetime, so dedupe by (themeResId, parent context) —
        // a themed tag repeated across many rows of one layout then shares
        // a single wrapper instead of one per view.
        auto ta = context->obtainStyledAttributes(&attrs, ATTRS_THEME);
        const int themeResId = ta->getResourceId(0, 0);
        if (themeResId != 0) {
            ContextThemeWrapper* themed = nullptr;
            for (size_t i = 0; i < mThemeContexts.size(); i++) {
                if (mThemeContextResIds[i] == themeResId
                        && mThemeContextParents[i] == context) {
                    themed = mThemeContexts[i].get();
                    break;
                }
            }
            if (themed == nullptr) {
                mThemeContextResIds.push_back(themeResId);
                mThemeContextParents.push_back(context);
                mThemeContexts.emplace_back(new ContextThemeWrapper(context, themeResId));
                themed = mThemeContexts.back().get();
            }
            context = themed;
        }
    }
    try{
        View* view = tryCreateView(parent, name, context, attrs);

        if (view == nullptr) {
            //lastContext = mConstructorArgs[0];
            //mConstructorArgs[0] = context;
            //try {
                if (std::string::npos == name.find('.')) {
                    view = onCreateView(context,parent, name, attrs);
                } else {
                    view = createView(context,name,"", attrs);
                }
            /*} finally {
                mConstructorArgs[0] = lastContext;
            }*/
        }
        return view;
    }catch(std::exception&e){
        LOGE("%s:Error %s",name.c_str(),e.what());
        throw;   // bare rethrow: `throw e` sliced to the static type, dropping
                 // the derived type downstream handlers match on
    }
}

View* LayoutInflater::tryCreateView(View* parent,const std::string& name, Context* context,const AttributeSet& attrs) {
    if (name.compare(TAG_1995)==0) {
        // Let's party like it's 1995!
        return nullptr;//new BlinkLayout(context, attrs);
    }

    View* view;
    if (mFactory2 != nullptr) {
        view = mFactory2/*.onCreateView*/(parent, name, context, attrs);
    } else if (mFactory != nullptr) {
        view = mFactory/*.onCreateView*/(name, context, attrs);
    } else {
        view = nullptr;
    }

    if ((view == nullptr) && (mPrivateFactory != nullptr)) {
        view = mPrivateFactory/*onCreateView*/(parent, name, context, attrs);
    }

    return view;
}

void LayoutInflater::rInflateChildren(XmlPullParser& parser, View* parent,const AttributeSet& attrs,bool finishInflate){
    rInflate(parser, parent, parent->getContext(), attrs, finishInflate);
}

void LayoutInflater::rInflate(XmlPullParser& parser, View* parent, Context* context,const AttributeSet& attrs, bool finishInflate){
    int type;
    const int depth = parser.getDepth();
    bool pendingRequestFocus = false;

    while (((type = parser.next()) != XmlPullParser::END_TAG ||
            parser.getDepth() > depth) && (type != XmlPullParser::END_DOCUMENT)) {

        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        const std::string name = parser.getName();
        if (name.compare(TAG_REQUEST_FOCUS)==0) {
            pendingRequestFocus = true;
            consumeChildElements(parser);
        } else if (name.compare(TAG_TAG)==0) {
            parseViewTag(parser, parent, attrs);
        } else if (name.compare(TAG_INCLUDE)==0) {
            if (parser.getDepth() == 0) {
                throw std::logic_error("<include/> cannot be the root element");
            }
            parseInclude(parser, context, parent, attrs);
        } else if (name.compare(TAG_MERGE)==0) {
            throw std::logic_error("<merge/> must be the root element");
        } else {
            View* view = createViewFromTag(parent, name, context, attrs,false);
            ViewGroup* viewGroup = (ViewGroup*) parent;
            ViewGroup::LayoutParams* params = viewGroup->generateLayoutParams(attrs);
            rInflateChildren(parser, view, attrs, true);
            viewGroup->addView(view, params);
        }
    }

    if (pendingRequestFocus) {
        parent->restoreDefaultFocus();
    }

    if (finishInflate) {
        parent->onFinishInflate();
    }
}

void LayoutInflater::parseViewTag(XmlPullParser& parser, View* view,const AttributeSet& attrs){
    // AOSP View.parseViewTag: R.styleable.ViewTag (id ref + value string).
    Context* context = view->getContext();
    auto ta = context->obtainStyledAttributes(&attrs, R::styleable::ViewTag);
    const int key = ta->getResourceId(R::styleable::ViewTag_id, 0);
    const std::string value = ta->getString(R::styleable::ViewTag_value);
    // CDROID setTag is (int, void*); AOSP stores a CharSequence value object.
    if (key != 0 && !value.empty()) {
        view->setTag(key, new std::string(value), [](void*p){ delete (std::string*)p; });
    }
    consumeChildElements(parser);
}

void LayoutInflater::parseInclude(XmlPullParser& parser, Context* context, View* parent,const AttributeSet& attrs){
    if (dynamic_cast<ViewGroup*>(parent)) {
        // Apply a theme wrapper, if requested. This is sort of a weird
        // edge case, since developers think the <include> overwrites
        // values in the AttributeSet of the included View. So, if the
        // included View has a theme attribute, we'll need to ignore it.

        // If the layout is pointing to a theme attribute, we have to
        // massage the value to get a resource identifier out of it.
        auto ta = context->obtainStyledAttributes(&attrs, ATTRS_THEME);
        int themeResId = ta->getResourceId(0, 0);
        bool hasThemeOverride = themeResId != 0;
        /* AOSP parseInclude (LayoutInflater.java:1074-1078): the theme
         * override wraps the context IMMEDIATELY — the included layout's own
         * root then inflates under the wrapper, and the themed arm passes
         * ignoreThemeAttr=true so the child tag's own theme attr (if any) is
         * ignored (the developer mental model: <include> overrides it). The
         * old code computed the flag but never wrapped, so the included root
         * constructed under the parent's bare context. */
        if (hasThemeOverride) {
            ContextThemeWrapper* themed = nullptr;
            for (size_t i = 0; i < mThemeContexts.size(); i++) {
                if (mThemeContextResIds[i] == themeResId
                        && mThemeContextParents[i] == context) {
                    themed = mThemeContexts[i].get();
                    break;
                }
            }
            if (themed == nullptr) {
                mThemeContextResIds.push_back(themeResId);
                mThemeContextParents.push_back(context);
                mThemeContexts.emplace_back(new ContextThemeWrapper(context, themeResId));
                themed = mThemeContexts.back().get();
            }
            context = themed;
        }
        int layout = attrs.getAttributeResourceValue(std::string(), ATTR_LAYOUT, 0);
        /* AOSP LayoutInflater.java:1068-1081: a zero from the binary attr
         * means the layout points at a THEME ATTRIBUTE ("?attr/name") —
         * resolve the identifier through the package attr table. */
        if (layout == 0) {
            const std::string value = attrs.getAttributeValue(std::string(), ATTR_LAYOUT);
            if (!value.empty() && value[0] == '?') {
                layout = context->getResources().getIdentifier(
                        value.substr(1), "attr", context->getPackageName());
            }
            if (value.empty()) {
                throw std::logic_error("You must specify a layout in the include tag: <include layout=\"@layout/layoutID\" />");
            }
        }
        /* AOSP :1084-1087 — the resolved id may itself be a theme attribute
         * reference: run it through the (possibly overridden) theme so
         * <include layout="?attr/includeLayout"/> with the style item pointing
         * at a layout lands on the real LAYOUT resource id. */
        if (layout != 0) {
            TypedValue tempValue;
            if (context->getTheme().resolveAttribute(layout, &tempValue, true)) {
                layout = tempValue.resourceId != 0 ? (int)tempValue.resourceId : layout;
            }
        }
        if (layout == 0) {
            const std::string value2 = attrs.getAttributeValue(std::string(), ATTR_LAYOUT);
            throw std::logic_error("You must specify a valid layout reference. The layout ID "
                    + value2 + " is not valid.");
        }
        int type;
        auto childParser = context->getResources().getXml(layout);
        while ((type = childParser->next()) != XmlPullParser::START_TAG &&
                type != XmlPullParser::END_DOCUMENT) {
            // Empty.
        }

        if (type != XmlPullParser::START_TAG) {
            throw std::logic_error(childParser->getPositionDescription()+": No start tag found!");
        }

        const std::string childName = childParser->getName();
        const AttributeSet& childAttrs = *childParser;

        if (childName.compare(TAG_MERGE)==0){
            // The <merge> tag doesn't support android:theme, so nothing special to do here.
            rInflate(*childParser, parent, context, childAttrs, false);
        } else {
            View* view = createViewFromTag(parent, childName,context, childAttrs, hasThemeOverride);
            ViewGroup* group = (ViewGroup*) parent;

            // AOSP: read id/visibility off the <include /> tag itself and apply
            // them to the included root AFTER inflation (setId/setVisibility).
            // The old CDROID inherit() merge only reached the text-XML string
            // map — invisible to the binary AXML typed path — so the include
            // tag's android:id/visibility were silently dropped in binary mode.
            auto ta = context->obtainStyledAttributes(&attrs, R::styleable::Include);
            const int id = ta->getResourceId(R::styleable::Include_id, View::NO_ID);
            const int visibility = ta->getInt(R::styleable::Include_visibility, -1);

            // We try to load the layout params set in the <include /> tag.
            // If the parent can't generate layout params (ex. missing width
            // or height for the framework ViewGroups, though this is not
            // necessarily true of all ViewGroups) then we expect it to throw
            // a runtime exception.
            // We catch this exception and set localParams accordingly: true
            // means we successfully loaded layout params from the <include>
            // tag, false means we need to rely on the included layout params.
            // AOSP: generateLayoutParams(include-attrs) THROWS when the
            // <include> tag lacks layout_width/height (TypedArray
            // .getLayoutDimension throws on a missing dimension) and the
            // catch falls back to the included root's LayoutParams — that's
            // how an attribute-less <include> keeps the root's 110dp/
            // match_parent. CDROID's getLayoutDimension returns a default
            // instead of throwing, so the fallback never fired and the
            // include inherited junk dimensions (the status bar stretched
            // over the whole page and its centered content drifted to the
            // middle). Detect the missing pair explicitly instead.
            ViewGroup::LayoutParams* params = nullptr;
            {
                auto lta = context->obtainStyledAttributes(&attrs, R::styleable::Layout);
                const bool hasSize = lta && lta->hasValue(R::styleable::Layout_layout_width)
                        && lta->hasValue(R::styleable::Layout_layout_height);
                if (hasSize) {
                    try {
                        params = group->generateLayoutParams(attrs);
                    } catch (std::exception&) {
                        // Ignore, just fail over to child attrs.
                    }
                }
            }
            if (params == nullptr) {
                params = group->generateLayoutParams(childAttrs);
            }
            view->setLayoutParams(params);

            // Inflate all children.
            rInflateChildren(*childParser, view, childAttrs, true);

            if (id != View::NO_ID) {
                view->setId(id);
            }

            switch (visibility) {
                case 0:
                    view->setVisibility(View::VISIBLE);
                    break;
                case 1:
                    view->setVisibility(View::INVISIBLE);
                    break;
                case 2:
                    view->setVisibility(View::GONE);
                    break;
            }
            group->addView(view);
        }
    } else {
        throw std::logic_error("<include /> can only be used inside of a ViewGroup");
    }
    LayoutInflater::consumeChildElements(parser);
}

void LayoutInflater::consumeChildElements(XmlPullParser& parser){
    int type;
    const int currentDepth = parser.getDepth();
    while (((type = parser.next()) != XmlPullParser::END_TAG ||
            parser.getDepth() > currentDepth) && type != XmlPullParser::END_DOCUMENT) {
        // Empty
    }
}

LayoutInflater::FactoryMerger::FactoryMerger(const Factory& f1,const Factory2& f12,const Factory& f2,const Factory2& f22)
   :mF1(f1), mF12(f12), mF2(f2), mF22(f22) {
}
 
View* LayoutInflater::FactoryMerger::onCreateView(View* parent, const std::string& name, Context* context, const AttributeSet& attrs) {
    View* view = nullptr;
    
    if (mF12 && (view = mF12(parent, name, context, attrs))) {
        return view;
    }
    
    if (mF1 && (view = mF1(name, context, attrs))) {
        return view;
    }
    
    if (mF22 && (view = mF22(parent, name, context, attrs))) {
        return view;
    }
    
    if (mF2 && (view = mF2(name, context, attrs))) {
        return view;
    }
    
    return nullptr;
}
}//endof namespace
