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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <content/typedarray.h>
#include <core/xmlpullparser.h>
#include <navigation/navaction.h>
#include <navigation/navdeeplink.h>
#include <navigation/navgraph.h>
#include <navigation/navinflater.h>
#include <widgetEx/widgetex_styleable.h>
#include <navigation/navargument.h>
#include <navigation/navoptions.h>
#include <navigation/navtype.h>
#include <porting/cdlog.h>
namespace cdroid{
//frameworks/support/navigation/runtime/src/main/java/androidx/navigation/NavInflater.java
//private static final String APPLICATION_ID_PLACEHOLDER = "${applicationId}";

NavInflater::NavInflater(Context* context, NavigatorProvider* navigatorProvider){
    mContext = context;
    mNavigatorProvider = navigatorProvider;
}

NavGraph* NavInflater::inflateMetadataGraph() {
    /*Bundle metaData = mContext->getApplicationInfo().metaData;
    if (metaData != nullptr) {
        const int resid = metaData.getInt(METADATA_KEY_GRAPH);
        if (resid != 0) {
            return inflate(resid);
        }
    }*/
    return nullptr;
}

NavGraph* NavInflater::inflate(int graphResId) {
    auto parser = mContext->getResources().getXml(graphResId);
    AttributeSet& attrs = *parser;
    int type;
    while ((type = parser->next()) != XmlPullParser::START_TAG
            && type != XmlPullParser::END_DOCUMENT) {
        // Empty loop
    }
    if (type != XmlPullParser::START_TAG) {
        throw std::runtime_error("No start tag found");
    }

    std::string rootElement = parser->getName();
    NavDestination* destination = nullptr;
    // androidx NavInflater.android.kt:71-75: any parse failure is rethrown as a RuntimeException
    // naming the resource and the XML line. The old code also threw a bare std::string (not a
    // std::exception), which catch(std::exception&) could not intercept.
    try{
        destination = inflate(*parser, attrs);
    }catch(std::exception& e){
        std::string resName;
        mContext->getResources().getResourceName(graphResId, &resName);
        if(resName.empty()){
            char buf[32];
            snprintf(buf, sizeof(buf), "0x%x", graphResId);
            resName = buf;
        }
        throw std::runtime_error("Exception inflating " + resName
                + " line " + std::to_string(parser->getLineNumber()) + ": " + e.what());
    }
    if (dynamic_cast<NavGraph*>(destination)==nullptr) {
        throw std::runtime_error("Root element <" + rootElement + ">" + " did not inflate into a NavGraph");
    }
    return (NavGraph*) destination;
}

NavDestination* NavInflater::inflate(XmlPullParser&parser,const AttributeSet& attrs){
    Navigator* navigator = mNavigatorProvider->getNavigator(parser.getName());
    if(!navigator){ LOGD("NavInflater: no navigator for tag '%s'", parser.getName().c_str()); return nullptr; }
    NavDestination* dest = navigator->createDestination();

    dest->onInflate(mContext, attrs);

    const int innerDepth =parser.getDepth() + 1;
    int type, depth;
    while ((type = parser.next()) != XmlPullParser::END_DOCUMENT
            && ((depth = parser.getDepth()) >= innerDepth
            || type != XmlPullParser::END_TAG)) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        if (depth > innerDepth) {
            continue;
        }

        const std::string name = parser.getName();
        if (name.compare("argument")==0) {
            inflateArgument(*dest, attrs);
        } else if (name.compare("deepLink")==0) {
            inflateDeepLink(*dest, attrs);
        } else if (name.compare("action")==0) {
            inflateAction(*dest, attrs);
        } else if ((name.compare("include")==0) && dynamic_cast<NavGraph*>(dest)) {
            // androidx (NavInflater.android.kt:112-115): the graph attribute must resolve — an
            // <include> without it inflates id 0 and fails loudly; silently skipping dropped
            // the whole included graph with no diagnostic.
            const int id = attrs.getAttributeResourceValue(std::string(), "graph", 0);
            if (id == 0) {
                throw std::runtime_error("<include> in graph '" + dest->getRoute()
                        + "' has no resolvable graph attribute");
            }
            ((NavGraph*) dest)->addDestination(inflate(id));
        } else if (dynamic_cast<NavGraph*>(dest)) {
            ((NavGraph*)dest)->addDestination(inflate(parser, attrs));
        }
    }

    return dest;
}

void NavInflater::inflateArgument(NavDestination& dest,const AttributeSet& attrs){
    // androidx reads R.styleable.NavArgument (android:name/defaultValue are
    // framework attrs; argType/nullable are the 0x02 navigation attrs).
    namespace ns = internal::R::styleable;
    auto ta = mContext->obtainStyledAttributes(attrs, ns::NavArgument);
    const std::string name    = ta->getString(ns::NavArgument_name);
    // androidx (NavInflater.android.kt:131-133): an <argument> without android:name is an
    // XmlPullParserException, not a silently unusable entry.
    if(name.empty()){
        throw std::runtime_error("Arguments must have a name");
    }
    const std::string argType = ta->getString(ns::NavArgument_argType);
    const std::string defValue= ta->getString(ns::NavArgument_defaultValue);
    const bool nullable = ta->getBoolean(ns::NavArgument_nullable, false);
    // androidx: an absent argType is inferred from the defaultValue's type at build(); a
    // PRESENT but unrecognized argType fails the inflate (ClassNotFoundException →
    // RuntimeException) — the old code silently coerced unknown names.
    NavTypeKind kind = NavTypeKind::UNKNOWN;
    if(!argType.empty()){
        kind = navTypeKindFromName(argType);
        if(kind == NavTypeKind::UNKNOWN){
            throw std::runtime_error("Unrecognized argType '" + argType + "' for argument '"
                    + name + "' (androidx resolves only canonical NavType names)");
        }
    }
    NavArgument::Builder builder;
    builder.setType(kind);
    builder.setIsNullable(nullable);
    // androidx (NavInflater.android.kt:172): default handling is PRESENCE-based (hasValue) —
    // an explicit android:defaultValue="" installs an empty-string default for string args
    // instead of making the argument required.
    const bool hasDefValue = ta->hasValue(ns::NavArgument_defaultValue);
    if(hasDefValue && !defValue.empty()){
        try{
            switch(kind){
                case NavTypeKind::INT:    builder.setDefaultValue(IntType().parseValue(defValue)); break;
                case NavTypeKind::LONG:   builder.setDefaultValue(LongType().parseValue(defValue)); break;
                case NavTypeKind::FLOAT:  builder.setDefaultValue(std::stof(defValue)); break;
                case NavTypeKind::BOOL:   builder.setDefaultValue(defValue == "true"); break;
                // reference default is an @-resource ref / 0x / literal -> int. attrs.getInt uses
                // the raw attribute value and resolves @-refs (via Context) + 0x + decimals, which
                // is the closest CDROID analogue to androidx resolving @ refs in inflate (CDROID
                // has no unified int-resId system, so @string resId is a known limitation).
                case NavTypeKind::REFERENCE: builder.setDefaultValue(attrs.getAttributeIntValue(std::string(), "defaultValue", 0)); break;
                default:                  builder.setDefaultValue(defValue); break;
            }
        }catch(...){
            builder.setDefaultValue(defValue);
        }
    }else if(hasDefValue && kind == NavTypeKind::STRING){
        builder.setDefaultValue(std::string()); // present-but-empty default (androidx hasValue)
    }
    dest.addArgument(name, builder.build());
}

void NavInflater::inflateDeepLink(NavDestination& dest, const AttributeSet& attrs) {
    //TypedArray a = res.obtainAttributes(attrs, R.styleable.NavDeepLink);
    namespace nsd = internal::R::styleable;
    auto ta = mContext->obtainStyledAttributes(&attrs, nsd::NavDeepLinkDeclare);
    std::string uri = ta->getString(nsd::NavDeepLinkDeclare_uri);
    std::string action = ta->getString(nsd::NavDeepLinkDeclare_action);
    std::string mimeType = ta->getString(nsd::NavDeepLinkDeclare_mimeType);
    if (uri.empty() && action.empty() && mimeType.empty()){
        throw std::runtime_error("Every <deepLink> must include an app:uri, app:action, or app:mimeType");
    }
    //uri = uri.replace(APPLICATION_ID_PLACEHOLDER, mContext.getPackageName());
    dest.addDeepLink(new NavDeepLink(uri, action, mimeType));
}

void NavInflater::inflateAction(NavDestination& dest,const AttributeSet& attrs) {
    // Mirrors androidx NavInflater.inflateAction: action + destination are int ids; popUpTo is
    // an int destination id (-1 = none). Reads go through R.styleable.NavAction (stable 0x02
    // ids; android:id from the framework table). Anim stays name-based (androidx uses int res
    // ids) because CDROID's animation pipeline resolves by name; binary refs render empty
    // until NavOptions carries ids (TODO).
    namespace ns = internal::R::styleable;
    auto ta = mContext->obtainStyledAttributes(attrs, ns::NavAction);
    const int id = ta->getResourceId(ns::NavAction_id, 0);
    const int destId = ta->getResourceId(ns::NavAction_destination, 0);
    NavAction* action = new NavAction(destId);
    NavOptions::Builder builder;
    builder.setLaunchSingleTop(ta->getBoolean(ns::NavAction_launchSingleTop, false));
    builder.setRestoreState(ta->getBoolean(ns::NavAction_restoreState, false));
    builder.setPopUpTo(ta->getResourceId(ns::NavAction_popUpTo, -1),
            ta->getBoolean(ns::NavAction_popUpToInclusive, false),
            ta->getBoolean(ns::NavAction_popUpToSaveState, false));
    // androidx NavInflater reads the anim attrs with the -1 "none" default (NavOptions anims
    // are -1-sentinel, not 0).
    builder.setEnterAnim(ta->getResourceId(ns::NavAction_enterAnim, -1));
    builder.setExitAnim(ta->getResourceId(ns::NavAction_exitAnim, -1));
    builder.setPopEnterAnim(ta->getResourceId(ns::NavAction_popEnterAnim, -1));
    builder.setPopExitAnim(ta->getResourceId(ns::NavAction_popExitAnim, -1));
    action->setNavOptions(builder.build());
    // TODO: nested <argument> children should populate action defaultArguments (needs SavedState
    // merge); not required for popUpTo/singleTop, deferred.
    dest.putAction(id, action);
}
}/*endof namespace*/
