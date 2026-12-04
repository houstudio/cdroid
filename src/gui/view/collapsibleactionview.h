#ifndef __COLLAPSIBLE_ACTION_VIEW_H__
#define __COLLAPSIBLE_ACTION_VIEW_H__
#include <core/cdroidefs.h>
/* AOSP android.view.CollapsibleActionView: implemented by an action view that
 * can collapse back to its menu item when used with
 * MenuItem#SHOW_AS_ACTION_COLLAPSE_ACTION_VIEW. MenuItemImpl.setActionViewExpanded
 * dynamic_casts the action view to this interface and fires the two callbacks
 * (android-36 MenuItemImpl.java setActionViewExpanded). */
namespace cdroid{

class CDROID_PUBLIC_API CollapsibleActionView{
public:
    virtual ~CollapsibleActionView() = default;
    /* Called when this view is expanded as an action view. */
    virtual void onActionViewExpanded() = 0;
    /* Called when this view is collapsed back to its menu item. */
    virtual void onActionViewCollapsed() = 0;
};

}/*endof namespace*/
#endif/*__COLLAPSIBLE_ACTION_VIEW_H__*/
