/*********************************************************************************
 * C++ port of android.print.PrintDocumentAdapter.
 * Reference: android-35/android/print/PrintDocumentAdapter.java.
 *
 * Base class that provides the content of a document to be printed.
 * Lifecycle: onStart -> (onLayout -> onWrite)* -> onFinish, exactly as the
 * Java contract: the spooler will not issue the next call until the current
 * layout/write completes by invoking one of the methods on the passed-in
 * callback (the callbacks may fire from an arbitrary thread; the spooler's
 * pipeline synchronizes on them).
 *
 * CDROID translation: the Java inner classes LayoutResultCallback /
 * WriteResultCallback become small structs of std::functions, so an adapter
 * (and the spooler) can fill in just the arm it cares about. The CharSequence
 * error parameters become std::string (empty string = unknown error, the
 * analog of a null CharSequence).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTDOCUMENTADAPTER_H__
#define __CDROID_PRINT_PRINTDOCUMENTADAPTER_H__

#include <core/bundle.h>
#include <os/cancellationsignal.h>
#include <os/parcelfiledescriptor.h>
#include <print/pagerange.h>
#include <print/printattributes.h>
#include <print/printdocumentinfo.h>

#include <functional>
#include <string>
#include <vector>

namespace cdroid {
namespace print {

class PrintDocumentAdapter {
public:
    /* PrintDocumentAdapter.java:122. Extra for the onLayout() Bundle: true
     * when the current layout is for a print preview. */
    static const std::string EXTRA_PRINT_PREVIEW;

    /* Callback for onLayout() results (Java inner class
     * PrintDocumentAdapter.LayoutResultCallback). One of the entries is
     * invoked exactly once by the adapter. */
    struct LayoutResultCallback {
        /* info: document description; changed: whether layout changed content. */
        std::function<void(const PrintDocumentInfo& info, bool changed)> onLayoutFinished;
        /* error: human readable failure reason ("" = unknown). */
        std::function<void(const std::string& error)> onLayoutFailed;
        std::function<void()> onLayoutCancelled;
    };

    /* Callback for onWrite() results (Java inner class
     * PrintDocumentAdapter.WriteResultCallback). One of the entries is
     * invoked exactly once by the adapter. */
    struct WriteResultCallback {
        /* pages: the pages that were written; PageRange::ALL_PAGES means all
         * pages requested by the pages parameter of onWrite(). */
        std::function<void(const std::vector<PageRange>& pages)> onWriteFinished;
        /* error: human readable failure reason ("" = unknown). */
        std::function<void(const std::string& error)> onWriteFailed;
        std::function<void()> onWriteCancelled;
    };

    virtual ~PrintDocumentAdapter() = default;

    /* Called when printing starts; allocate resources here. Main thread. */
    virtual void onStart() {}

    /* Called when the print attributes changed. Main thread. The call is not
     * considered complete until one callback entry fires. */
    virtual void onLayout(PrintAttributes& oldAttributes, PrintAttributes& newAttributes,
            os::CancellationSignal& cancellationSignal, LayoutResultCallback callback,
            Bundle* extras) = 0;

    /* Called to write the selected pages as a PDF to destination. Main
     * thread. The call is not considered complete until one callback entry
     * fires. */
    virtual void onWrite(std::vector<PageRange>& pages, os::ParcelFileDescriptor& destination,
            os::CancellationSignal& cancellationSignal, WriteResultCallback callback) = 0;

    /* Called when printing finishes; release resources here. Main thread. */
    virtual void onFinish() {}
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTDOCUMENTADAPTER_H__ */
