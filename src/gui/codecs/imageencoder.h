/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
#ifndef __IMAGE_ENCODER_H__
#define __IMAGE_ENCODER_H__
// Bitmap.compress — the AOSP android.graphics.Bitmap encode face, ported onto
// the surface type that plays Bitmap in this tree (Cairo::ImageSurface):
//
//   CompressFormat { JPEG=0, PNG=1, ... }   Bitmap.CompressFormat.nativeInt
//   compress(surface, format, quality, out) Bitmap.compress(format, quality, stream)
//
// quality is the AOSP 0-100 scale (hint: 0 = smallest, 100 = best; JPEG maps
// it to libjpeg quality, PNG ignores it). `out` is the OutputStream sink.
#include <cairomm/surface.h>
#include <string>

namespace cdroid {

enum class CompressFormat {
    JPEG = 0,
    PNG  = 1,
};

/** Compresses the surface into `out`. Returns false on a codec error or a
 *  null/non-image surface (AOSP returns false rather than throwing here). */
bool compress(Cairo::ImageSurface* bmp, CompressFormat format, int quality,
              std::string& out);

} // namespace cdroid
#endif /*__IMAGE_ENCODER_H__*/
