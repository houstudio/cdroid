#ifndef __CDROID_SEARCHEVENT_H__
#define __CDROID_SEARCHEVENT_H__
#include <core/cdroidefs.h>

namespace cdroid{

class InputDevice;

/**
 * Class that contains information about an event that triggers a search.
 *
 * Port note: AOSP holds a reference to the triggering InputDevice; the
 * pointer here is borrowed — the device is owned by the input-device
 * registry inside InputEventSource, not by this event.
 */
class CDROID_PUBLIC_API SearchEvent{
private:
    InputDevice* mInputDevice;
public:
    /** Create a new search event. */
    explicit SearchEvent(InputDevice* inputDevice);

    /**
     * Returns the {@link InputDevice} that triggered the search.
     * @return InputDevice the InputDevice that triggered the search.
     */
    InputDevice* getInputDevice() const;
};

}/*endof namespace*/
#endif/*__CDROID_SEARCHEVENT_H__*/
