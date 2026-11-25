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
#ifndef __IMAGE_READER_H__
#define __IMAGE_READER_H__
#include <core/cdroidefs.h>
#include <string>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <cairomm/surface.h>
#include <core/context.h>

typedef struct png_struct_def* png_structp;
typedef struct png_info_def* png_infop;

namespace cdroid{
class CDROID_PUBLIC_API ImageDecoder{
public:
    typedef std::function<int(const uint8_t*,uint32_t)>Verifier;
    typedef std::function<std::unique_ptr<ImageDecoder>(std::istream&)> Factory;
    struct CDROID_PUBLIC_API Registry{
        Factory factory;
        Verifier verifier;
        uint32_t magicSize;
        Registry(uint32_t,Factory&,Verifier&);
    };
private:
    static std::unordered_map<std::string,Registry>mFactories;
    static uint32_t mHeaderBytesRequired;
protected:
    struct PRIVATE*mPrivate;
    int mImageWidth;
    int mImageHeight;
    int mFrameCount;
    std::istream&mStream;
    static std::unique_ptr<ImageDecoder>getDecoder(std::istream&);
public:
    ImageDecoder(std::istream&);
    virtual ~ImageDecoder();
    int getWidth()const;
    int getHeight()const;
    int getFrameCount()const;
    virtual bool decodeSize()=0;
    virtual Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)=0;
    // aapt2 9-patch chunks captured during PNG decode (PNGDecoder only); the
    // npTc stretch/padding blob is the 9-patch marker — npLb (optical insets)
    // and npOl (rounded-rect outline) ride along as Android-native siblings.
    // nullptr when the image carries no npTc chunk; consumed to build a
    // NinePatch from the chunk instead of scanning the guide border.
    struct CDROID_PUBLIC_API NinePatchData {
        std::vector<uint8_t> npTc, npLb, npOl;
        bool empty() const { return npTc.empty(); }
    };
    virtual const NinePatchData* getNinePatchData() const { return nullptr; }

    static int  registerFactory(const std::string&mime,uint32_t magicSize,Verifier,Factory factory);
    static int  computeTransparency(Cairo::RefPtr<Cairo::ImageSurface>bmp);
    static int  getTransparency(Cairo::RefPtr<Cairo::ImageSurface>bmp);
    static void setTransparency(Cairo::RefPtr<Cairo::ImageSurface>bmp,int);
    static Cairo::RefPtr<Cairo::ImageSurface>loadImage(std::istream&,int width=-1,int height=-1,
                                                        NinePatchData* ninePatch=nullptr);
    static Cairo::RefPtr<Cairo::ImageSurface>loadImage(Context*ctx,const std::string&,int width=-1,int height=-1);
    static Drawable*decodeDrawable(Context*ctx,const std::string&resourceId);
    static Drawable*decodeDrawableStream(Context*ctx,std::unique_ptr<std::istream>,const std::string&path);
    // ID-based (AOSP ImageDecoder.createSource(Resources, resId)): opens the
    // asset by resource id through the Resources face — no Context* needed.
    // Resolves the file path via getValue for the 9-patch /
    // animated-extension checks; the animated branch reaches its Context
    // through Resources::getContext (CDROID inflation bridge).
    static Drawable*decodeDrawable(Resources&res,int id);
};

class CDROID_PUBLIC_API GIFDecoder:public ImageDecoder{
public:
    GIFDecoder(std::istream&);
    ~GIFDecoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    static bool isGIF(const uint8_t*,uint32_t);
};

class CDROID_PUBLIC_API JPEGDecoder:public ImageDecoder{
private:
    void*getColorProfile(PRIVATE*);
public:
    JPEGDecoder(std::istream&);
    ~JPEGDecoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    static bool isJPEG(const uint8_t*,uint32_t);
};

class CDROID_PUBLIC_API PNGDecoder:public ImageDecoder{
private:
    void*getColorProfile(PRIVATE*,uint8_t colorType);
public:
    static double setGamma(Context*ctx,png_structp png_ptr,png_infop info_ptr);
public:
    PNGDecoder(std::istream&);
    ~PNGDecoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    const NinePatchData* getNinePatchData() const override;
    static bool isPNG(const uint8_t*,uint32_t);
};

// BMP decoder supporting classic and VxD headers, paletted & truecolor, RLE4/RLE8, BITFIELDS, and
// BI_JPEG/BI_PNG embedded-compressed bitmaps (delegates to JPEG/PNG decoders when present).
class CDROID_PUBLIC_API BMPDecoder:public ImageDecoder{
private:
    struct PRIVATE;
    PRIVATE* mPrivate;
public:
    BMPDecoder(std::istream&);
    ~BMPDecoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    static bool isBMP(const uint8_t*,uint32_t);
};

// JPEG2000 decoder wrapper around OpenJPEG
class CDROID_PUBLIC_API JPEG2000Decoder: public ImageDecoder {
private:
    struct PRIVATE;
    PRIVATE* mPrivate;
public:
    enum class Format { JP2, J2K };
    JPEG2000Decoder(std::istream&);
    ~JPEG2000Decoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    static bool isJP2(const uint8_t*, uint32_t);
    static bool isJ2K(const uint8_t*, uint32_t);
};

class CDROID_PUBLIC_API WEBPDecoder:public ImageDecoder{
private:
    void*getColorProfile(PRIVATE*,uint8_t colorType);
public:
    WEBPDecoder(std::istream&);
    ~WEBPDecoder()override;
    bool decodeSize()override;
    Cairo::RefPtr<Cairo::ImageSurface> decode(float scale=1.f,void*targetProfile=nullptr)override;
    static bool isWEBP(const uint8_t*,uint32_t);
};

}/*endof namespace*/
#endif
