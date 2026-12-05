/*
 * Port of com.android.bips.jni.LocalJobParams.
 *
 * In bips the Java POD is marshalled into wprint_job_params_t before the
 * native _fill_job consumes it; this C++ face has no lib_wprint layer in
 * between, so the capability-derived flags that wprintGetFinalJobParams used
 * to merge in (ipp20Supported, copiesSupported, ...) are carried here as
 * well, and callers copy them from LocalPrinterCapabilities.
 *
 * Headless: plain C++14, no cdroid types (cdprintnet invariant).
 */
#ifndef CDROID_NET_IPP_LOCALJOBPARAMS_H
#define CDROID_NET_IPP_LOCALJOBPARAMS_H

#include <string>

namespace cdroid {
namespace net {
namespace ipp {

/* bips jni/include/wprint_df_types.h duplex_t */
enum DuplexMode {
    DUPLEX_MODE_NONE = 0,     // no duplex
    DUPLEX_MODE_BOOK,         // long edge binding
    DUPLEX_MODE_TABLET,       // short edge binding
};

/* bips jni/include/wprint_df_types.h color_space_t */
enum ColorSpace {
    COLOR_SPACE_MONO = 0,     // MONO job
    COLOR_SPACE_COLOR,        // sRGB COLOR job
    COLOR_SPACE_ADOBE_RGB,   // supported in pclm only
};

/* bips jni/include/wprint_df_types.h media_type_t (subset _fill_job maps) */
enum MediaType {
    MEDIA_PLAIN = 0,
    MEDIA_PHOTO,
    MEDIA_ADVANCED_PHOTO,
    MEDIA_PHOTO_MATTE,
    MEDIA_PREMIUM_PHOTO,
    MEDIA_OTHER_PHOTO,
    MEDIA_PHOTO_GLOSSY,
    MEDIA_AUTO = 98,
};

/* bips jni/include/media_tray_types.h media_tray_t */
enum MediaTray {
    TRAY_UNSPECIFIED = 0,
    TRAY_SOURCE_TRAY_1 = 1,
    TRAY_SOURCE_PHOTO_TRAY = 6,
    TRAY_SRC_AUTO_SELECT = 7,
};

/* bips jni/include/lib_wprint.h render_flags_t bits consumed by _fill_job */
enum RenderFlags {
    RENDER_FLAG_AUTO_SCALE = (1 << 5),            // AUTO_SCALE
    RENDER_FLAG_PORTRAIT_MODE = (1 << 7),         // PORTRAIT_MODE
    RENDER_FLAG_LANDSCAPE_MODE = (1 << 8),        // LANDSCAPE_MODE
};

/* requesting-user-name stamped on every IPP exchange (Print-Job via
 * fillJob and Cancel-Job alike): printers enforcing RFC 8011 originator
 * matching reject a cancel whose user differs from the job's creator. */
static constexpr char REQUESTING_USER_NAME[] = "CDROID";

struct LocalJobParams {
    /* Job identifier; written back by startJob from the Print-Job response */
    int jobId = 0;

    /* Java LocalJobParams fields (types mapped per translation rules) */
    int borderless = 0;
    int duplex = DUPLEX_MODE_NONE;
    int pdfRenderResolution = 300;
    std::string jobName;
    std::string jobOriginatingUserName;

    int mediaSize = 0;      // MediaSize code, see mediasizes.h
    int mediaType = MEDIA_PLAIN;
    int mediaTray = TRAY_SRC_AUTO_SELECT;

    int renderFlags = 0;
    /* Copy count carried into the IPP "copies" job attribute. Defaults to 1
     * as the IPP-safe floor: PrintJobInfo.getCopies() is 0 when unset (the
     * Java field has no initializer, PrintJobInfo.java:179), and printers
     * reject copies=0 — fillJob therefore sends no attribute at all when the
     * effective count is <= 0 and the printer default applies. */
    int numCopies = 1;
    int colorSpace = COLOR_SPACE_COLOR;

    int printResolution = 300;
    int printableWidth = 0;
    int printableHeight = 0;

    float jobMarginTop = 0.0f;
    float jobMarginLeft = 0.0f;
    float jobMarginRight = 0.0f;
    float jobMarginBottom = 0.0f;

    float pageWidth = 0.0f;
    float pageHeight = 0.0f;
    float pageMarginTop = 0.0f;
    float pageMarginLeft = 0.0f;
    float pageMarginRight = 0.0f;
    float pageMarginBottom = 0.0f;

    bool fitToPage = false;
    bool autoRotate = false;
    bool fillPage = false;
    bool portraitMode = false;
    bool landscapeMode = false;

    std::string pageRange;
    std::string documentCategory;

    int alignment = 0;
    bool documentScaling = false;

    /* CDROID seam (was the PrintDocumentAdapter input in bips): path of the
     * PDF file startJob streams to the printer. */
    std::string pdfPath;

    /* wprint_job_params_t fields the PDF path of _fill_job consumes */
    std::string printFormat = "application/pdf";  // PRINT_FORMAT_PDF
    bool mediaSizeName = false;   // send media-size-name keyword vs x/y dims
    unsigned int pixelUnits = 300;  // printer-resolution, from pdfRenderResolution
    int printQuality = 0;
    std::string userAgent;

    /* Job-attribute hardening: only send what the printer advertised. */
    bool resolutionSupported = false;
    bool mediaColSupported = false;

    /* Capability-derived flags (wprintGetFinalJobParams merges; the caller
     * copies these from LocalPrinterCapabilities). */
    bool ipp20Supported = false;
    bool epclIppSupported = false;
    bool acceptsPclm = false;
    bool copiesSupported = false;
};

}  // namespace ipp
}  // namespace net
}  // namespace cdroid

#endif  // CDROID_NET_IPP_LOCALJOBPARAMS_H
