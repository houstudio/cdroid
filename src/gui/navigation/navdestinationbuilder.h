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
#ifndef __NAV_DESTINATION_BUILDER_H__
#define __NAV_DESTINATION_BUILDER_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation NavDestinationBuilder / NavGraphBuilder and the
 * NavArgumentBuilder DSL wrapper (NavDestinationBuilder.kt:29-273). The Kotlin
 * trailing-lambda DSL becomes C++ builder objects: build a destination with
 * chained setters and hand it to NavGraphBuilder::destination(), or use
 * navArgument()/navArgumentMap() helpers for the argument maps.
 *********************************************************************************/
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <navigation/navargument.h>
#include <navigation/navdestination.h>
#include <navigation/navgraph.h>
#include <navigation/navgraphnavigator.h>
#include <navigation/navigatorprovider.h>

namespace cdroid{

// androidx NavArgumentBuilder (NavDestinationBuilder.kt:217-273): the DSL wrapper over
// NavArgument::Builder — configure inside a lambda, `build()` at the end.
class CDROID_PUBLIC_API NavArgumentBuilder{
public:
    NavArgumentBuilder& setType(NavTypeKind type){ mType = type; return *this; }
    NavArgumentBuilder& setIsNullable(bool nullable){ mIsNullable = nullable; return *this; }
    NavArgumentBuilder& setDefaultValue(const nonstd::any& value){ mDefaultValue = value; mHasDefault = true; return *this; }
    NavArgument* build(){
        NavArgument::Builder b;
        b.setType(mType).setIsNullable(mIsNullable);
        if(mHasDefault) b.setDefaultValue(mDefaultValue);
        return b.build();
    }
private:
    NavTypeKind mType = NavTypeKind::UNKNOWN;
    bool mIsNullable = false;
    bool mHasDefault = false;
    nonstd::any mDefaultValue;
};

// androidx navArgument(name) { ... } helper — the lambda configures the builder.
inline NamedNavArgument navArgument(const std::string& name,
                                    const std::function<void(NavArgumentBuilder&)>& action){
    NavArgumentBuilder builder;
    if(action) action(builder);
    return NamedNavArgument{name, builder.build()};
}

// androidx arguments = mapOf("name" to navArgument {...}) — map form for the builder.
inline std::map<std::string, NavArgument*> navArgumentMap(
        const std::vector<NamedNavArgument>& arguments){
    std::map<std::string, NavArgument*> out;
    for(const NamedNavArgument& a : arguments) out[a.name] = a.argument;
    return out;
}

// androidx NavDestinationBuilder<D> (NavDestinationBuilder.kt:29-213): programmatic
// destination construction over a Navigator's createDestination().
class CDROID_PUBLIC_API NavDestinationBuilder{
public:
    NavDestinationBuilder(Navigator* navigator, const std::string& route)
        : mNavigator(navigator), mRoute(route){}

    NavDestinationBuilder& setLabel(const std::string& label){ mLabel = label; return *this; }
    NavDestinationBuilder& setRoute(const std::string& route){ mRoute = route; return *this; }
    NavDestinationBuilder& addArgument(const NamedNavArgument& argument){
        mArguments[argument.name] = argument.argument; return *this;
    }
    NavDestinationBuilder& addDeepLink(const std::string& uriPattern){
        mDeepLinks.push_back(uriPattern); return *this;
    }

    virtual NavDestination* build(){
        NavDestination* destination = mNavigator->createDestination();
        if(!mLabel.empty()) destination->setLabel(mLabel);
        if(!mRoute.empty()) destination->setRoute(mRoute);
        for(const auto& kv : mArguments) destination->addArgument(kv.first, kv.second);
        for(const std::string& uri : mDeepLinks) destination->addDeepLink(uri);
        return destination;
    }
    virtual ~NavDestinationBuilder() = default;
protected:
    Navigator* mNavigator;
    std::string mRoute;
    std::string mLabel;
    std::map<std::string, NavArgument*> mArguments;
    std::vector<std::string> mDeepLinks;
};

// androidx NavGraphBuilder (NavGraphBuilder.android.kt / NavDestinationBuilder.kt:107-213):
// accumulates destination builders, owns nothing until build() materializes the graph.
class CDROID_PUBLIC_API NavGraphBuilder : public NavDestinationBuilder{
public:
    NavGraphBuilder(NavigatorProvider* navigatorProvider, const std::string& startDestinationRoute,
                    const std::string& route)
        : NavDestinationBuilder(navigatorProvider->getNavigator(NavGraphNavigator::kNavigatorName), route)
        , mNavigatorProvider(navigatorProvider)
        , mStartDestinationRoute(startDestinationRoute){}

    // androidx destination<D>(route) { ... } — queue a destination builder; its product is
    // added to the graph at build() time.
    NavGraphBuilder& destination(NavDestinationBuilder* destinationBuilder){
        mDestinationBuilders.push_back(std::unique_ptr<NavDestinationBuilder>(destinationBuilder));
        return *this;
    }

    NavGraph* build() override{
        NavGraphNavigator* graphNavigator = dynamic_cast<NavGraphNavigator*>(mNavigator);
        NavGraph* graph = graphNavigator ? graphNavigator->createDestination()
                                         : new NavGraph(dynamic_cast<NavGraphNavigator*>(
                                               mNavigatorProvider->getNavigator(NavGraphNavigator::kNavigatorName)));
        if(!mRoute.empty()) graph->setRoute(mRoute);
        graph->setStartDestination(mStartDestinationRoute);
        for(auto& builder : mDestinationBuilders){
            graph->addDestination(builder->build());
        }
        return graph;
    }
private:
    NavigatorProvider* mNavigatorProvider;
    std::string mStartDestinationRoute;
    std::vector<std::unique_ptr<NavDestinationBuilder>> mDestinationBuilders;
};

}//namespace cdroid
#endif/*__NAV_DESTINATION_BUILDER_H__*/
