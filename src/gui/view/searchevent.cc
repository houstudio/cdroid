#include <view/searchevent.h>

#include <core/inputdevice.h>

namespace cdroid{

SearchEvent::SearchEvent(InputDevice* inputDevice)
    : mInputDevice(inputDevice) {
}

InputDevice* SearchEvent::getInputDevice() const {
    return mInputDevice;
}

}/*endof namespace*/
