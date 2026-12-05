#ifndef __TRANSFORMATION_METHOD_H__
#define __TRANSFORMATION_METHOD_H__
#include <core/cdroidefs.h>
#include <text/parcelablespan.h>
#include <text/charsequence.h>
#include <core/rect.h>   // Rect is a typedef (CRect<int>), so it must be included, not forward-declared
namespace cdroid{
class View;
class CDROID_PUBLIC_API TransformationMethod:virtual public NoCopySpan{
public:
    virtual ~TransformationMethod()=default;
    virtual CharSequence* getTransformation(CharSequence& source, View& view)=0;

    virtual void onFocusChanged(View& view, CharSequence& sourceText,bool focused,
            int direction, const Rect& previouslyFocusedRect)=0;
};

class CDROID_PUBLIC_API TransformationMethod2:public TransformationMethod {
public:
    //@UnsupportedAppUsage
    virtual void setLengthChangesAllowed(bool allowLengthChanges){};
};
}/*endof namespace*/
#endif/*__TRANSFORMATION_METHOD_H__*/

