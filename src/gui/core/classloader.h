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
#ifndef __CLASS_LOADER_H__
#define __CLASS_LOADER_H__
#include <core/cdroidefs.h>
#include <string>
#include <memory>
#include <functional>
#include <unordered_map>
#ifdef _MSC_VER
#include <utility>
#endif
namespace cdroid{
template<typename BaseClass, typename... Args>
class CDROID_PUBLIC_API ClassLoader {
private:
    std::unordered_map<std::string, std::function<BaseClass*(Args...)>> factory_map;
    /* FQCN fold (upstream Context.getClassLoader().loadClass semantics):
       registries key the full upstream package name; a bare class name in
       XML folds to this prefix on a probe miss (RecyclerView::
       getFullClassName idiom, hoisted here so every riding registry
       shares one implementation). Empty = no fold. */
    std::string mPackagePrefix;
public:
    /* Default-constructible: the process-wide instance() serves the
       FQCN-keyed rider registries (widget/Behavior/Transition/...), while
       per-owner property tables (view.cc etc.) own a private ClassLoader
       keyed by bare property names. */
    ClassLoader() = default;
    static ClassLoader& instance() {
        static ClassLoader instance;
        return instance;
    }

    /* Registries keyed by an upstream package set the fold prefix once. */
    void setPackagePrefix(const std::string& prefix) { mPackagePrefix = prefix; }
    std::string foldName(const std::string& name) const {
        if (!mPackagePrefix.empty() && name.find('.') == std::string::npos) {
            return mPackagePrefix + name;
        }
        return name;
    }

    /* DerivedClass is unused in the body (historical); the default keeps
     * name-only call sites (the parcel creator registry) compiling. */
    template<typename DerivedClass = BaseClass>
    bool registerClass(const std::string& name, std::function<BaseClass*(Args...)> factory) {
        return factory_map.emplace(name, factory).second;
    }

    std::unique_ptr<BaseClass> create(const std::string& name, Args... args) {
        auto it = factory_map.find(name);
        if (it == factory_map.end()) it = factory_map.find(foldName(name));
        if (it != factory_map.end()) {
            return std::unique_ptr<BaseClass>((it->second)(std::forward<Args>(args)...));
        }
        return nullptr;
    }

    bool isRegistered(const std::string& name) const {
        return factory_map.find(name) != factory_map.end();
    }

    /* Name-keyed access for riding registries (LayoutInflater's widget
       table is ClassLoader<View, Context*, const AttributeSet&> in disguise):
       raw function-pointer factories — half the per-registration static
       tax of a std::function-carrying lambda (no _M_invoke/_M_manager
       instantiations). The class-template parameter exists only to keep
       the registrar a distinct type per factory shape. */
    typedef BaseClass*(*RawFactory)(Args...);
    bool registerFactory(const std::string& name, RawFactory factory) {
        return factory_map.emplace(name, factory).second;
    }
    /* std::function insert/lookup for callers whose factory is a closure
       (LayoutInflater::registerInflater's public API keeps taking
       ViewInflater by value). Same table, both callable shapes. */
    bool registerFunction(const std::string& name, std::function<BaseClass*(Args...)> f) {
        return factory_map.emplace(name, std::move(f)).second;
    }
    // Pointer form (nullptr == absent): a by-value return copied 32B per probe.
    const std::function<BaseClass*(Args...)>* findFunction(const std::string& name) const {
        return find(name);
    }
    BaseClass* createRaw(const std::string& name, Args... args) const {
        auto it = factory_map.find(name);
        if (it == factory_map.end()) it = factory_map.find(foldName(name));
        return (it != factory_map.end()) ? (it->second)(std::forward<Args>(args)...) : nullptr;
    }
    bool hasFactory(const std::string& name) const {
        return factory_map.find(name) != factory_map.end();
    }
    /* Pointer-to-stored-factory lookup for C++03-style call sites that hand
       the callable around (LayoutInflater::ViewInflater*). Null when
       absent; the pointee lives as long as the singleton. */
    const std::function<BaseClass*(Args...)>* find(const std::string& name) const {
        auto it = factory_map.find(name);
        return it == factory_map.end() ? nullptr : &it->second;
    }
    /* Duplicate-key tolerant insert for the alias rules that must not
       clobber an occupied simple name (registerInflater's contract). */
    bool insertIfAbsent(const std::string& name, RawFactory factory) {
        return factory_map.emplace(name, factory).second;
    }
    bool insertFunctionIfAbsent(const std::string& name, std::function<BaseClass*(Args...)> f) {
        return factory_map.emplace(name, std::move(f)).second;
    }
};




} /*namespace cdroid*/
#endif/*__CLASS_LOADER_H__*/
