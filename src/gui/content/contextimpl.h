/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation; either version 2.1 of the
 * License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __CONTEXTIMPL_H__
#define __CONTEXTIMPL_H__
#include <core/cdroidefs.h>
#include <core/context.h>
#include <string>
#include <memory>
#include <unordered_map>

struct zip;   // libzip handle (global namespace, like androidfw/assetmanager.h)

namespace cdroid{

class AssetManager2;   // androidfw/assetmanager2.h

// CDROID's android.app.ContextImpl: the Context implementation layer that owns
// the resource stack — the pak registry, the AM2 table engine and its theme,
// plus the string-key asset/image access built on them. App (the Application
// role) derives from this instead of Context directly; AOSP's Application is a
// stateless ContextWrapper around a ContextImpl.
class CDROID_PUBLIC_API ContextImpl:public Context{
protected:
    /* Pak registry: one record per archive (owns the handle + its names). */
    struct PakRecord {
        std::string primaryName;
        std::vector<std::string> aliases;
        struct zip* pak = nullptr;
        ~PakRecord();
    };
    std::vector<std::unique_ptr<PakRecord>> mPaks;
    std::unordered_map<std::string, PakRecord*> mResources;
    void registerPak(const std::string& key, struct zip* pak);
    void aliasPak(const std::string& existingKey, const std::string& alias);
    void clearPaks();
    // The arsc table engine (AM2). App owns the cdroid::AssetManager that owns
    // it; ContextImpl reaches it through the virtual below (null = no arsc
    // loaded yet), keeping androidfw types out of this header.
    virtual AssetManager2* arscEngine() const { return nullptr; }
    // arsc theme engine (AM2 cdroid::Theme*), kept opaque so this header needs
    // no androidfw type; the .cc casts.
    void* mArscTheme = nullptr;
    // "@[package:][+]id/filename" → package + relative name.
    const std::string parseResource(const std::string&fullResId,std::string*res,std::string*ns)const;
    // Resolve a string resource ref to its owning pak (guessExtension appends
    // .png/.xml/... when the name carries no extension).
    struct zip*getResource(const std::string&fullResId,std::string*relativeResID,std::string*outPackage)const;
    // Open an arsc-recorded file path (e.g. "res/drawable-hdpi-v4/x.png")
    // against the pak layout via pakPathCandidates() (androidfw).
    struct zip*findPakForPath(const std::string&package,const std::string&arscPath,std::string*outResname)const;
    // arsc identifier lookup: requested package, then "android", then any.
    uint32_t arscGetIdentifier(const std::string&name,const std::string&type,const std::string&pkg)const;
public:
    ~ContextImpl() override;
    // String-key raw access (the former getInputStream istream face): resolves
    // "@[package:]type/name" refs and pak entry paths into a buffer-backed
    // Asset; on-disk paths fall back to a file-backed Asset. Caller owns (and
    // deletes) the returned Asset — AssetInputStream (core/iostreams.h) is the
    // owning istream wrapper over it.
    Asset* openAsset(const std::string&resname)override;
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(const std::string&resname,int width,int height)override;
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(int id,int width,int height)override;
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(std::istream&,int width,int height)override;
};

}
#endif
