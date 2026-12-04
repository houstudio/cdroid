/*********************************************************************************
 * C++ port of android.print.PrintFileDocumentAdapter (@hide).
 * Reference: android-35/android/print/PrintFileDocumentAdapter.java.
 *
 * Adapter for printing PDF files: onLayout echoes the supplied
 * PrintDocumentInfo (with the data size refreshed from the file on disk, per
 * the module plan) and onWrite streams the file bytes into the destination
 * descriptor with an 8k buffer, finishing with PageRange::ALL_PAGES.
 *
 * CDROID notes:
 * - Java runs the copy in an AsyncTask; the in-process port writes
 *   synchronously inside onWrite() and reports via the callback (the spooler
 *   already runs the pipeline off the main thread's adapter call).
 * - Java's FileOutputStream closes the destination FileDescriptor via
 *   try-with-resources; here the destination fd belongs to the spooler's
 *   ParcelFileDescriptor (the MyWriteResultCallback.destroy() analog), so
 *   this adapter never closes it.
 * - Upstream failure strings come from framework resources
 *   (R.string.write_fail_reason_cannot_write / _cancelled); literals are
 *   used instead (no framework-res strings are invented for this module).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTFILEDOCUMENTADAPTER_H__
#define __CDROID_PRINT_PRINTFILEDOCUMENTADAPTER_H__

#include <core/context.h>
#include <print/printdocumentadapter.h>

#include <string>

namespace cdroid {
namespace print {

class PrintFileDocumentAdapter : public PrintDocumentAdapter {
public:
    /* Java ctor: (Context, File, PrintDocumentInfo). The File parameter is a
     * path here; a null file/documentInfo is an upstream
     * IllegalArgumentException, mapped to LOGE + refusal (empty adapter). */
    PrintFileDocumentAdapter(Context& context, const std::string& filePath,
            const PrintDocumentInfo& documentInfo);

    void onLayout(PrintAttributes& oldAttributes, PrintAttributes& newAttributes,
            os::CancellationSignal& cancellationSignal, LayoutResultCallback callback,
            Bundle* extras) override;

    void onWrite(std::vector<PageRange>& pages, os::ParcelFileDescriptor& destination,
            os::CancellationSignal& cancellationSignal, WriteResultCallback callback) override;

private:
    Context& mContext;
    const std::string mFilePath;
    PrintDocumentInfo mDocumentInfo;
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTFILEDOCUMENTADAPTER_H__ */
