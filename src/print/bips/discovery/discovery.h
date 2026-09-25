/*
 * C++ port of com.android.bips.discovery.Discovery: the parent class for
 * all printer discovery mechanisms. Subclasses implement onStart()/onStop().
 * While started, discovery mechanisms deliver DiscoveredPrinter values via
 * printerFound() when they appear and printerLost() when they become
 * unavailable.
 *
 * Threading: upstream funnels everything through a main-looper Handler
 * (getHandler().post). Here the base offers post() which dispatches through
 * the owning BuiltInPrintService's module EventDispatcher; leaf discoveries
 * must marshal every off-thread notification (mDNS engine callbacks, worker
 * threads) through it. Listener lists are CopyOnWrite upstream; the port
 * snapshots the vector before notifying (same reentrancy safety).
 */
#ifndef __CDROID_BIPS_DISCOVERY_DISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_DISCOVERY_H__

#include <bips/delayedaction.h>
#include <bips/discoveredprinter.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class BuiltInPrintService;

class Discovery {
public:
    /**
     * A printer notification sink (port of Discovery.Listener). Implemented
     * by LocalDiscoverySession and LocalPrintJob; listeners are registered
     * by pointer identity (Java: object identity in a CopyOnWriteArrayList).
     */
    struct Listener {
        /** A new printer has been discovered, or an existing one updated. */
        virtual void onPrinterFound(const DiscoveredPrinter& printer) = 0;
        /** A previously-found printer is no longer discovered. */
        virtual void onPrinterLost(const DiscoveredPrinter& printer) = 0;
        virtual ~Listener() = default;
    };

    /**
     * Add a listener and begin receiving notifications from the Discovery
     * object of any printers it finds.
     */
    void start(Listener* listener);

    /**
     * Remove a listener so that it no longer receives notifications of
     * found printers. Discovery continues for other listeners until the
     * last one is removed.
     */
    void stop(Listener* listener);

    /** Return true if this object is in a started state. */
    bool isStarted() const;

    /**
     * CDROID seam (upstream relies on process death): stop unconditionally,
     * regardless of registered listeners, so owners can tear the discovery
     * tree down without holding a Listener pointer.
     */
    void stopAll();

    /** Return the current print service instance. */
    BuiltInPrintService* getPrintService() const;

    /**
     * Defer an action to the service thread while started (upstream:
     * getHandler().post). All deferred actions are dropped at stop() time,
     * mirroring mHandler.removeCallbacksAndMessages(null).
     */
    void post(const std::function<void()>& action);

    /** The working collection of currently-found printers (a snapshot). */
    std::vector<DiscoveredPrinter> getPrinters() const;

    /** Return the printer matching the uri, or nullptr if none. */
    const DiscoveredPrinter* getPrinter(const std::string& uri) const;

    /**
     * Return a collection of leaf objects. By default returns a collection
     * containing this object. Subclasses wrapping other Discovery objects
     * should override this method.
     */
    virtual std::vector<Discovery*> getChildren();

    /**
     * Return a collection of saved printers. Subclasses supporting saved
     * printers should override this method.
     */
    virtual std::vector<DiscoveredPrinter> getSavedPrinters();

    /**
     * Remove a saved printer by its path. Subclasses supporting saved
     * printers should override this method.
     */
    virtual void removeSavedPrinter(const std::string& printerPath);

    virtual ~Discovery();

protected:
    Discovery(BuiltInPrintService* printService);

    /** Start searching for printers. */
    virtual void onStart() = 0;

    /** Stop searching for printers, freeing any search-related resources. */
    virtual void onStop() = 0;

    /** Start if not already started. */
    void start();

    /** Stop if not already stopped. */
    void stop();

    /** Signal that a printer appeared or possibly changed state. */
    void printerFound(const DiscoveredPrinter& printer);

    /** Signal that a printer is no longer visible. */
    void printerLost(const std::string& printerUri);

    /** Signal loss of all printers. */
    void allPrintersLost();

private:
    BuiltInPrintService* mPrintService;
    std::vector<Listener*> mListeners;
    std::map<std::string, DiscoveredPrinter> mPrinters;

    /*
     * Deferred-action bookkeeping: post() stamps each action with the
     * current generation and stop() bumps it, so actions queued by a
     * previous (stopped) run are dropped (upstream:
     * removeCallbacksAndMessages(null)).
     */
    int mGeneration = 0;

    bool mStarted = false;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_DISCOVERY_H__ */
