#ifndef __MENU_HELPER_H__
#define __MENU_HELPER_H__
#include <core/cdroidefs.h>
#include <menu/menupresenter.h>
namespace cdroid{
class CDROID_PUBLIC_API MenuHelper {
public:
    virtual void setPresenterCallback(const MenuPresenter::Callback& cb)=0;
    virtual void dismiss()=0;
    virtual ~MenuHelper()=default;
};
}
#endif
