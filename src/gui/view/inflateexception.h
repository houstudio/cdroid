#ifndef __CDROID_INFLATEEXCEPTION_H__
#define __CDROID_INFLATEEXCEPTION_H__
#include <core/cdroidefs.h>

#include <exception>
#include <stdexcept>
#include <string>

namespace cdroid{

/* android.view.InflateException: this exception is thrown by an inflater
   (LayoutInflater / MenuInflater) on error conditions. Port of the
   RuntimeException subclass; std::runtime_error carries no separate cause
   chain, so the (Throwable) constructor folds the cause's what() into the
   message (Java folds throwable.toString() the same way). */
class CDROID_PUBLIC_API InflateException : public std::runtime_error{
public:
    InflateException();

    InflateException(const std::string& detailMessage, const std::exception& throwable);

    explicit InflateException(const std::string& detailMessage);

    explicit InflateException(const std::exception& throwable);
};

/* Java super(): null detail message -> empty what(). */
inline InflateException::InflateException()
    : std::runtime_error("") {
}

/* Java RuntimeException(String, Throwable): the message is detailMessage
   verbatim; the throwable is the cause, which std::runtime_error cannot
   carry separately. */
inline InflateException::InflateException(const std::string& detailMessage,
        const std::exception& throwable)
    : std::runtime_error(detailMessage) {
}

inline InflateException::InflateException(const std::string& detailMessage)
    : std::runtime_error(detailMessage) {
}

/* Java Throwable(Throwable): detailMessage becomes throwable.toString();
   the closest C++ analog is what(). */
inline InflateException::InflateException(const std::exception& throwable)
    : std::runtime_error(throwable.what()) {
}

}/*endof namespace*/
#endif/*__CDROID_INFLATEEXCEPTION_H__*/
