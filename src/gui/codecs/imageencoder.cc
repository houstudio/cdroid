/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// Bitmap.compress port (see imageencoder.h). JPEG rides the same libjpeg the
// decoder side uses, through the classic longjmp error idiom — no C++ object
// with a destructor is touched between setjmp and return. PNG rides cairo's
// own encoder into a string sink (AOSP's PNG encoder is libpng-side).
#include <imageencoder.h>

#include <jpeglib.h>
#include <setjmp.h>
#include <vector>
#include <cairo.h>

namespace cdroid {

namespace {

cairo_status_t pngToStringSink(void* closure, const unsigned char* data,
                               unsigned int length) {
    static_cast<std::string*>(closure)->append((const char*)data, length);
    return CAIRO_STATUS_SUCCESS;
}

struct JpegErrorCtx {
    jpeg_error_mgr pub;
    jmp_buf setjmpBuf;
};

void jpegErrorExit(j_common_ptr info) {
    JpegErrorCtx* ctx = reinterpret_cast<JpegErrorCtx*>(info->err);
    longjmp(ctx->setjmpBuf, 1);
}

bool encodeJpegArgb32(const unsigned char* argb, int width, int height,
                      int stride, int quality, std::string& out) {
    if (argb == nullptr || width <= 0 || height <= 0 || stride < width * 4) return false;
    // ARGB32 in memory is B,G,R,A little-endian (premultiplied; opaque UI
    // frames' premultiplied == straight) -> packed RGB rows for libjpeg.
    std::vector<unsigned char> rgb((size_t)width * height * 3);
    for (int y = 0; y < height; y++) {
        const unsigned char* row = argb + (size_t)y * stride;
        unsigned char* dst = rgb.data() + (size_t)y * width * 3;
        for (int x = 0; x < width; x++) {
            dst[x * 3 + 0] = row[x * 4 + 2];   // R
            dst[x * 3 + 1] = row[x * 4 + 1];   // G
            dst[x * 3 + 2] = row[x * 4 + 0];   // B
        }
    }
    jpeg_compress_struct cinfo{};
    JpegErrorCtx jerrCtx{};
    unsigned char* jpegBuf = nullptr;
    unsigned long jpegSize = 0;
    cinfo.err = jpeg_std_error(&jerrCtx.pub);
    jerrCtx.pub.error_exit = jpegErrorExit;
    if (setjmp(jerrCtx.setjmpBuf) == 0) {
        jpeg_create_compress(&cinfo);
        jpeg_mem_dest(&cinfo, &jpegBuf, &jpegSize);
        cinfo.image_width = (JDIMENSION)width;
        cinfo.image_height = (JDIMENSION)height;
        cinfo.input_components = 3;
        cinfo.in_color_space = JCS_RGB;
        jpeg_set_defaults(&cinfo);
        jpeg_set_quality(&cinfo, quality, TRUE);
        jpeg_start_compress(&cinfo, TRUE);
        while (cinfo.next_scanline < cinfo.image_height) {
            JSAMPROW rowPtr = rgb.data() + (size_t)cinfo.next_scanline * width * 3;
            jpeg_write_scanlines(&cinfo, &rowPtr, 1);
        }
        jpeg_finish_compress(&cinfo);
        jpeg_destroy_compress(&cinfo);
        out.assign((const char*)jpegBuf, (size_t)jpegSize);
        if (jpegBuf != nullptr) ::free(jpegBuf);
        return true;
    }
    jpeg_destroy_compress(&cinfo);
    if (jpegBuf != nullptr) ::free(jpegBuf);
    return false;
}

} // namespace

bool compress(Cairo::ImageSurface* bmp, CompressFormat format, int quality,
              std::string& out) {
    if (bmp == nullptr) return false;
    if (quality < 0) quality = 0;
    if (quality > 100) quality = 100;
    switch (format) {
    case CompressFormat::JPEG:
        return encodeJpegArgb32(bmp->get_data(), bmp->get_width(),
                                bmp->get_height(), bmp->get_stride(), quality, out);
    case CompressFormat::PNG:
        return cairo_surface_write_to_png_stream(bmp->cobj(), &pngToStringSink,
                                                 &out) == CAIRO_STATUS_SUCCESS;
    }
    return false;
}

} // namespace cdroid
