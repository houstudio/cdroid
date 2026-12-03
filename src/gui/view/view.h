/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __CDROID_VIEW_H__
#define __CDROID_VIEW_H__
#include <memory>
#include <vector>
#include <functional>
#include <core/cdroidefs.h>
#include <core/inputdevice.h>
#include <core/canvas.h>
#include <core/insets.h>
#include <core/systemclock.h>
#include <core/attributeset.h>
#include <core/context.h>
#include <content/intent.h>
#include <core/display.h>
#include <core/parcel.h>
#include <core/parcelable.h>
#include <core/predicate.h>
#include <core/any.h>
#include <cairomm/pattern.h>
#include <view/dragevent.h>
#include <view/keyevent.h>
#include <view/motionevent.h>
#include <view/actionmode.h>
#include <view/abssavedstate.h>
#include <menu/menu.h>
#include <menu/contextmenu.h>
#include <view/gravity.h>
#include <view/pointericon.h>
#include <view/rendernode.h>
#include <view/layoutparams.h>
#include <view/windowinsets.h>
#include <view/touchdelegate.h>
#include <view/velocitytracker.h>
#include <view/layoutinflater.h>
#include <content/configuration.h>
#include <view/viewpropertyanimator.h>
#include <view/viewconfiguration.h>
#include <view/viewtreeobserver.h>
#include <view/soundeffectconstants.h>
#include <view/hapticfeedbackconstants.h>
#include <view/scrollfeedbackprovider.h>
#include <view/accessibility/accessibilityevent.h>
#include <view/accessibility/accessibilitymanager.h>
#include <view/accessibility/accessibilitynodeinfo.h>
#include <view/accessibility/accessibilitynodeprovider.h>
#include <view/inputeventconsistencyverifier.h>
#include <view/viewoutlineprovider.h>
#include <animation/animation.h>
// sp<Animation> mCurrentAnimation below — the refcounted holder seam.
#include <utils/StrongPointer.h>
#include <animation/statelistanimator.h>
#include <animation/animatorinflater.h>
#include <drawable/drawables.h>
#include <core/rect.h>
#include <porting/cdlog.h>

#define DECLARE_UIEVENT(type, name, ...) using name = std::function<type(__VA_ARGS__)>

namespace cdroid{

class TooltipPopup;   // view/tooltippopup.h (AOSP com.android.internal.view)
class DragEvent;
class TypedArray;
class ViewGroup;
class ViewOverlay;
class GhostView;
class Window;
class FocusFinder;
class HandlerActionQueue;
class LayoutInflater;
class ScrollBarDrawable;
class HapticScrollFeedbackProvider;
class TextSegmentIterator;
class CDROID_PUBLIC_API View:public Drawable::Callback,public KeyEvent::Callback{
private:
    static constexpr int POPULATING_ACCESSIBILITY_EVENT_TYPES=
        AccessibilityEvent::TYPE_VIEW_CLICKED
        | AccessibilityEvent::TYPE_VIEW_LONG_CLICKED
        | AccessibilityEvent::TYPE_VIEW_SELECTED
        | AccessibilityEvent::TYPE_VIEW_FOCUSED
        | AccessibilityEvent::TYPE_WINDOW_STATE_CHANGED
        | AccessibilityEvent::TYPE_VIEW_HOVER_ENTER
        | AccessibilityEvent::TYPE_VIEW_HOVER_EXIT
        | AccessibilityEvent::TYPE_VIEW_TEXT_CHANGED
        | AccessibilityEvent::TYPE_VIEW_TEXT_SELECTION_CHANGED
        | AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUSED
        | AccessibilityEvent::TYPE_VIEW_TEXT_TRAVERSED_AT_MOVEMENT_GRANULARITY;
    
    static constexpr int FOCUSABLE_MASK  = 0x00000011;
    static constexpr int FITS_SYSTEM_WINDOWS = 0x00000002;

    static constexpr int PROVIDER_BACKGROUND = 0;
    static constexpr int PROVIDER_NONE = 1;
    static constexpr int PROVIDER_BOUNDS = 2;
    static constexpr int PROVIDER_PADDED_BOUNDS = 3;
protected:
    static constexpr int VISIBILITY_MASK = 0x0000000C;
    static constexpr int ENABLED_MASK    = 0x00000020;
    static constexpr int FILTER_TOUCHES_WHEN_OBSCURED = 0x400;//CLIPCHILDREN = 0x400 ,TRANSPARENT  = 0x800 ,
    static constexpr int OPTIONAL_FITS_SYSTEM_WINDOWS = 0x800;
    static constexpr int FADING_EDGE_NONE = 0x00000000;
    static constexpr int FADING_EDGE_HORIZONTAL = 0x00001000;
    static constexpr int FADING_EDGE_VERTICAL = 0x00002000;
    static constexpr int FADING_EDGE_MASK = 0x00003000;
        
    static constexpr int CLICKABLE = 0x00004000;
    static constexpr int DRAWING_CACHE_ENABLED = 0x00008000;

    static constexpr int SAVE_DISABLED = 0x000010000;
    static constexpr int SAVE_DISABLED_MASK = 0x000010000;

    static constexpr int WILL_NOT_CACHE_DRAWING = 0x000020000;
    static constexpr int FOCUSABLE_IN_TOUCH_MODE= 0x000040000;

    static constexpr int TOOLTIP = 0x40000000;

    enum PrivateFlags{
        PFLAG_WANTS_FOCUS      = 0x00000001,
        PFLAG_FOCUSED          = 0x00000002,
        PFLAG_SELECTED         = 0x00000004,
        PFLAG_IS_ROOT_NAMESPACE= 0x00000008,
        PFLAG_HAS_BOUNDS       = 0x00000010,
        PFLAG_DRAWN            = 0x00000020,
        PFLAG_DRAW_ANIMATION   = 0x00000040,
        PFLAG_SKIP_DRAW        = 0x00000080,
        PFLAG_REQUEST_TRANSPARENT_REGIONS=0x200,
        PFLAG_DRAWABLE_STATE_DIRTY  =0x400,
        PFLAG_MEASURED_DIMENSION_SET=0x800,
        PFLAG_FORCE_LAYOUT     =0x00001000,
        PFLAG_LAYOUT_REQUIRED  =0x00002000,

        PFLAG_PRESSED          = 0x00004000,
        PFLAG_DRAWING_CACHE_VALID= 0x00008000,
        PFLAG_ANIMATION_STARTED= 0x00010000,
        PFLAG_SAVE_STATE_CALLED= 0x00020000,
        PFLAG_ALPHA_SET        = 0x00040000,
        PFLAG_SCROLL_CONTAINER = 0x00080000,
        PFLAG_SCROLL_CONTAINER_ADDED= 0x00100000,
        PFLAG_DIRTY            = 0x00200000,
        PFLAG_DIRTY_OPAQUE     = 0x00400000,
        PFLAG_DIRTY_MASK       = 0x00600000,
        PFLAG_OPAQUE_BACKGROUND= 0x00800000,
        PFLAG_OPAQUE_SCROLLBARS= 0x01000000,
        PFLAG_OPAQUE_MASK      = 0x01800000,
        PFLAG_PREPRESSED       = 0x02000000,
        PFLAG_CANCEL_NEXT_UP_EVENT=0x04000000,
        PFLAG_HOVERED    = 0x10000000,
        PFLAG_ACTIVATED  = 0x40000000,
        PFLAG_INVALIDATED= 0x80000000
    };

    enum PrivateFlags2{
        PFLAG2_DRAG_CAN_ACCEPT = 0x00000001,
        PFLAG2_DRAG_HOVERED    = 0x00000002,
        PFLAG2_LAYOUT_DIRECTION_MASK_SHIFT   = 0x02,
        PFLAG2_LAYOUT_DIRECTION_MASK         = 0x00000003 << PFLAG2_LAYOUT_DIRECTION_MASK_SHIFT,
        PFLAG2_LAYOUT_DIRECTION_RESOLVED_RTL = 4 << PFLAG2_LAYOUT_DIRECTION_MASK_SHIFT,
        PFLAG2_LAYOUT_DIRECTION_RESOLVED     = 8 << PFLAG2_LAYOUT_DIRECTION_MASK_SHIFT,
        PFLAG2_LAYOUT_DIRECTION_RESOLVED_MASK= 0x0000000C<< PFLAG2_LAYOUT_DIRECTION_MASK_SHIFT,
       
        PFLAG2_TEXT_DIRECTION_MASK_SHIFT=6,
        PFLAG2_TEXT_DIRECTION_MASK      = 0x00000007<< PFLAG2_TEXT_DIRECTION_MASK_SHIFT,
        PFLAG2_TEXT_DIRECTION_RESOLVED  = 0x00000008 << PFLAG2_TEXT_DIRECTION_MASK_SHIFT,
        PFLAG2_TEXT_DIRECTION_RESOLVED_MASK_SHIFT=10,
        PFLAG2_TEXT_DIRECTION_RESOLVED_MASK = 0x00000007 << PFLAG2_TEXT_DIRECTION_RESOLVED_MASK_SHIFT,
        PFLAG2_TEXT_DIRECTION_RESOLVED_DEFAULT = /*TEXT_DIRECTION_RESOLVED_DEFAULT*/1 << PFLAG2_TEXT_DIRECTION_RESOLVED_MASK_SHIFT,
       
        PFLAG2_TEXT_ALIGNMENT_MASK_SHIFT = 13,
        PFLAG2_TEXT_ALIGNMENT_RESOLVED_MASK_SHIFT = 17,
        PFLAG2_TEXT_ALIGNMENT_MASK          = 0x00000007 << PFLAG2_TEXT_ALIGNMENT_MASK_SHIFT,
        PFLAG2_TEXT_ALIGNMENT_RESOLVED      = 0x00000008 << PFLAG2_TEXT_ALIGNMENT_MASK_SHIFT,
        PFLAG2_TEXT_ALIGNMENT_RESOLVED_MASK = 0x00000007 << PFLAG2_TEXT_ALIGNMENT_RESOLVED_MASK_SHIFT,
        PFLAG2_TEXT_ALIGNMENT_RESOLVED_DEFAULT = /*TEXT_ALIGNMENT_RESOLVED_DEFAULT*/1 << PFLAG2_TEXT_ALIGNMENT_RESOLVED_MASK_SHIFT,
       
        PFLAG2_IMPORTANT_FOR_ACCESSIBILITY_SHIFT =20,
        PFLAG2_ACCESSIBILITY_LIVE_REGION_SHIFT = 23,
       
        PFLAG2_ACCESSIBILITY_FOCUSED   = 0x04000000,
        PFLAG2_SUBTREE_ACCESSIBILITY_STATE_CHANGED =0x8000000,
        PFLAG2_VIEW_QUICK_REJECTED     = 0x10000000,
        PFLAG2_PADDING_RESOLVED        = 0x20000000,
        PFLAG2_DRAWABLE_RESOLVED       = 0x40000000,
        PFLAG2_HAS_TRANSIENT_STATE     = 0x80000000
    };
        
    enum mPrivateFlags3{
        PFLAG3_VIEW_IS_ANIMATING_TRANSFORM = 0x0001,
        PFLAG3_VIEW_IS_ANIMATING_ALPHA     = 0x0002,
        PFLAG3_IS_LAID_OUT                 = 0x0004,
        PFLAG3_MEASURE_NEEDED_BEFORE_LAYOUT= 0x0008,
        PFLAG3_CALLED_SUPER                = 0x0010,
        PFLAG3_APPLYING_INSETS             = 0x0020,
        PFLAG3_FITTING_SYSTEM_WINDOWS      = 0x0040,
        PFLAG3_NESTED_SCROLLING_ENABLED    = 0x0080,
        PFLAG3_SCROLL_INDICATOR_TOP        = 0x0100,
        PFLAG3_SCROLL_INDICATOR_BOTTOM     = 0x0200,
        PFLAG3_SCROLL_INDICATOR_LEFT       = 0x0400,
        PFLAG3_SCROLL_INDICATOR_RIGHT      = 0x0800,
        PFLAG3_SCROLL_INDICATOR_START      = 0x1000,
        PFLAG3_SCROLL_INDICATOR_END        = 0x2000,
        DRAG_MASK = PFLAG2_DRAG_CAN_ACCEPT | PFLAG2_DRAG_HOVERED,
       
        PFLAG3_ASSIST_BLOCKED          = 0x04000,
        PFLAG3_CLUSTER                 = 0x08000,
        PFLAG3_IS_AUTOFILLED           = 0x10000,
        PFLAG3_FINGER_DOWN             = 0x20000,
        PFLAG3_FOCUSED_BY_DEFAULT      = 0x40000,
        PFLAG3_IMPORTANT_FOR_AUTOFILL_SHIFT = 19,
       
        PFLAG3_OVERLAPPING_RENDERING_FORCED_VALUE = 0x800000,
        PFLAG3_HAS_OVERLAPPING_RENDERING_FORCED = 0x1000000,
       
        PFLAG3_TEMPORARY_DETACH        = 0x2000000,
        PFLAG3_NO_REVEAL_ON_FOCUS      = 0x4000000,
        PFLAG3_NOTIFY_AUTOFILL_ENTER_ON_LAYOUT = 0x8000000,
        PFLAG3_SCREEN_READER_FOCUSABLE = 0x10000000,
        PFLAG3_AGGREGATED_VISIBLE      = 0x20000000,
        PFLAG3_AUTOFILLID_EXPLICITLY_SET = 0x40000000,
        PFLAG3_ACCESSIBILITY_HEADING   = 0x80000000,
    };

    /** Indicates if rotary scroll haptics support for the view has been determined. */
    static constexpr int PFLAG4_ROTARY_HAPTICS_DETERMINED = 0x100000;
    static constexpr int PFLAG4_ROTARY_HAPTICS_ENABLED = 0x200000;
    static constexpr int PFLAG4_ROTARY_HAPTICS_SCROLL_SINCE_LAST_ROTARY_INPUT = 0x400000;
    static constexpr int PFLAG4_ROTARY_HAPTICS_WAITING_FOR_SCROLL_EVENT = 0x800000;
    static constexpr int PFLAG4_CONTENT_SENSITIVITY_SHIFT = 24;
    static constexpr int PFLAG4_ALLOW_CLICK_WHEN_DISABLED = 0x1000;
public:
    static bool VIEW_DEBUG;
    static int mViewCount;
    class MeasureSpec;
    class DragShadowBuilder;
    class BaseSavedState;
    static constexpr int DEBUG_CORNERS_COLOR    = 0xFF3f7fff;
    static constexpr int DEBUG_CORNERS_SIZE_DIP = 8;
    static constexpr int NO_ID =-1;
    static constexpr int LAST_APP_AUTOFILL_ID = INT_MAX/2;

    enum LayoutDir{
        LAYOUT_DIRECTION_UNDEFINED = LayoutDirection::UNDEFINED,
        LAYOUT_DIRECTION_LTR = LayoutDirection::LTR,
        LAYOUT_DIRECTION_RTL = LayoutDirection::RTL,
        LAYOUT_DIRECTION_INHERIT = LayoutDirection::INHERIT,
        LAYOUT_DIRECTION_LOCALE = LayoutDirection::LOCAL,
        LAYOUT_DIRECTION_DEFAULT = LAYOUT_DIRECTION_INHERIT,
        LAYOUT_DIRECTION_RESOLVED_DEFAULT = LAYOUT_DIRECTION_LTR
    };
    enum Focusable{
        NOT_FOCUSABLE = 0x00,
        FOCUSABLE = 0x01,
        FOCUSABLE_AUTO = 0x10
    };
    enum Visibility{
        VISIBLE   = 0x00000000,
        INVISIBLE = 0x00000004,
        GONE      = 0x00000008
    };

    enum AutofillTye{
        AUTOFILL_TYPE_NONE = 0,
        AUTOFILL_TYPE_TEXT = 1,
        AUTOFILL_TYPE_TOGGLE = 2,
        AUTOFILL_TYPE_LIST = 3,
        AUTOFILL_TYPE_DATE = 4
    };
    static constexpr int ENABLED  = 0x00000000;
    static constexpr int DISABLED = 0x00000020;
    static constexpr int WILL_NOT_DRAW = 0x00000080;
    static constexpr int DRAW_MASK = 0x00000080;

    static constexpr int SCROLLBARS_NONE = 0x00000000;
    static constexpr int SCROLLBARS_HORIZONTAL = 0x00000100;
    static constexpr int SCROLLBARS_VERTICAL = 0x00000200;
    static constexpr int SCROLLBARS_MASK = 0x00000300;

    enum AutofillImportance{
        IMPORTANT_FOR_AUTOFILL_AUTO= 0x0,
        IMPORTANT_FOR_AUTOFILL_YES = 0x1,
        IMPORTANT_FOR_AUTOFILL_NO  = 0x2,
        IMPORTANT_FOR_AUTOFILL_YES_EXCLUDE_DESCENDANTS= 0x4,
        IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS = 0x8
    };
    enum TextAlignment{
        TEXT_ALIGNMENT_INHERIT   = 0,
        TEXT_ALIGNMENT_GRAVITY   = 1,
        TEXT_ALIGNMENT_TEXT_START= 2,
        TEXT_ALIGNMENT_TEXT_END  = 3,
        TEXT_ALIGNMENT_CENTER    = 4,
        TEXT_ALIGNMENT_VIEW_START= 5,
        TEXT_ALIGNMENT_VIEW_END  = 6,
        TEXT_ALIGNMENT_DEFAULT   = TEXT_ALIGNMENT_GRAVITY,
        TEXT_ALIGNMENT_RESOLVED_DEFAULT = TEXT_ALIGNMENT_GRAVITY
    };
    enum TextDirection{
        TEXT_DIRECTION_INHERIT = 0,
        TEXT_DIRECTION_FIRST_STRONG=1,
        TEXT_DIRECTION_ANY_RTL = 2,
        TEXT_DIRECTION_LTR     = 3,
        TEXT_DIRECTION_RTL     = 4,
        TEXT_DIRECTION_LOCALE  = 5,
        TEXT_DIRECTION_FIRST_STRONG_LTR = 6,
        TEXT_DIRECTION_FIRST_STRONG_RTL = 7,
        TEXT_DIRECTION_DEFAULT = TEXT_DIRECTION_INHERIT,
        TEXT_DIRECTION_RESOLVED_DEFAULT = TEXT_DIRECTION_FIRST_STRONG
    };
    enum DrawingCacheQuality{
        DRAWING_CACHE_QUALITY_LOW  = 0x00080000,
        DRAWING_CACHE_QUALITY_HIGH = 0x00100000,
        DRAWING_CACHE_QUALITY_AUTO = 0x00000000,
        DRAWING_CACHE_QUALITY_MASK = 0x00180000
    };
        
    static constexpr int LONG_CLICKABLE = 0x200000;
    static constexpr int DUPLICATE_PARENT_STATE = 0x400000;
    static constexpr int CONTEXT_CLICKABLE = 0x800000;
        
    /*The scrollbar style to display the scrollbars at the edge of the view,
     * increasing the padding of the view. The scrollbars will only overlap the
     * background, if any*/
    enum ScrollBarStyle{
         SCROLLBARS_INSIDE_OVERLAY = 0x00000000,
         SCROLLBARS_INSIDE_INSET   = 0x01000000,
         SCROLLBARS_OUTSIDE_OVERLAY= 0x02000000,
         SCROLLBARS_OUTSIDE_INSET  = 0x03000000,
         SCROLLBARS_INSET_MASK     = 0x01000000,
         SCROLLBARS_OUTSIDE_MASK   = 0x02000000,
         SCROLLBARS_STYLE_MASK     = 0x03000000
    };
    /**
     * View flag indicating that the screen should remain on while the
     * window containing this view is visible to the user.  This effectively
     * takes care of automatically setting the WindowManager's
     * {@link WindowManager.LayoutParams#FLAG_KEEP_SCREEN_ON}.
     */
    static constexpr int KEEP_SCREEN_ON = 0x04000000;
    static constexpr int SOUND_EFFECTS_ENABLED  = 0x08000000;
    static constexpr int HAPTIC_FEEDBACK_ENABLED= 0x10000000;
    static constexpr int PARENT_SAVE_DISABLED   = 0x20000000;
    static constexpr int PARENT_SAVE_DISABLED_MASK = 0x20000000;
    enum FocusableMode{
        FOCUSABLES_ALL = 0x00000000,
        FOCUSABLES_TOUCH_MODE = 0x00000001
    };
    /*Indicates that the input type for the gesture is from a user touching the screen.*/
    static constexpr int TYPE_TOUCH = 0;
    static constexpr int TYPE_NON_TOUCH = 1;

    enum FocusDirection{
        FOCUS_BACKWARD = 0x01,
        FOCUS_FORWARD  = 0x02,
        FOCUS_LEFT = 0x11,
        FOCUS_UP   = 0x21,
        FOCUS_RIGHT= 0x42,
        FOCUS_DOWN = 0x82
    };    
    static constexpr int MEASURED_SIZE_MASK  = 0x00ffffff;
    static constexpr int MEASURED_STATE_MASK = 0xff000000;
    static constexpr int MEASURED_STATE_TOO_SMALL = 0x1000000;
    static constexpr int MEASURED_HEIGHT_STATE_SHIFT = 16;

    // Accessiblity constants for mPrivateFlags2
    static constexpr int IMPORTANT_FOR_ACCESSIBILITY_AUTO = 0x00000000;
    static constexpr int IMPORTANT_FOR_ACCESSIBILITY_YES  = 0x00000001;
    static constexpr int IMPORTANT_FOR_ACCESSIBILITY_NO   = 0x00000002;
    static constexpr int IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS = 0x00000004;
    static constexpr int IMPORTANT_FOR_ACCESSIBILITY_DEFAULT = IMPORTANT_FOR_ACCESSIBILITY_AUTO;
    
    static constexpr int ACCESSIBILITY_LIVE_REGION_NONE = 0x00000000;
    static constexpr int ACCESSIBILITY_LIVE_REGION_POLITE = 0x00000001;
    static constexpr int ACCESSIBILITY_LIVE_REGION_ASSERTIVE = 0x00000002;
    static constexpr int ACCESSIBILITY_LIVE_REGION_DEFAULT = ACCESSIBILITY_LIVE_REGION_NONE;
    static constexpr int SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT =8;/*protected*/
    
    enum ScrollIndicators{
        SCROLL_INDICATORS_NONE = 0x0000,
        SCROLL_INDICATOR_TOP = PFLAG3_SCROLL_INDICATOR_TOP >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT,
        SCROLL_INDICATOR_BOTTOM = PFLAG3_SCROLL_INDICATOR_BOTTOM >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT,
        SCROLL_INDICATOR_LEFT  = PFLAG3_SCROLL_INDICATOR_LEFT >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT,
        SCROLL_INDICATOR_RIGHT = PFLAG3_SCROLL_INDICATOR_RIGHT >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT,
        SCROLL_INDICATOR_START = PFLAG3_SCROLL_INDICATOR_START >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT,
        SCROLL_INDICATOR_END   = PFLAG3_SCROLL_INDICATOR_END >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT
    };
    enum OverScrollMode{
        OVER_SCROLL_ALWAYS = 0,
        OVER_SCROLL_IF_CONTENT_SCROLLS = 1,
        OVER_SCROLL_NEVER = 2
    };
        
    enum SystemUiVisibility{
        SYSTEM_UI_FLAG_VISIBLE = 0,
        SYSTEM_UI_FLAG_LOW_PROFILE = 0x00000001,
        SYSTEM_UI_FLAG_HIDE_NAVIGATION = 0x00000002,
        SYSTEM_UI_FLAG_FULLSCREEN = 0x00000004,
        SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x00000100,
        SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x00000200,
        SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x00000400,
        SYSTEM_UI_FLAG_IMMERSIVE = 0x00000800,
        SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x00001000,
        SYSTEM_UI_FLAG_LIGHT_STATUS_BAR = 0x00002000,
        SYSTEM_UI_RESERVED_LEGACY1 = 0x00004000,
        SYSTEM_UI_RESERVED_LEGACY2 = 0x00010000,
        SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR = 0x00000010,
        STATUS_BAR_HIDDEN = SYSTEM_UI_FLAG_LOW_PROFILE,
        STATUS_BAR_VISIBLE = SYSTEM_UI_FLAG_VISIBLE,
        STATUS_BAR_DISABLE_EXPAND = 0x00010000,
        STATUS_BAR_DISABLE_NOTIFICATION_ICONS  = 0x00020000,
        STATUS_BAR_DISABLE_NOTIFICATION_ALERTS = 0x00040000,
        STATUS_BAR_DISABLE_NOTIFICATION_TICKER = 0x00080000,
        STATUS_BAR_DISABLE_SYSTEM_INFO = 0x00100000,
        STATUS_BAR_DISABLE_HOME  = 0x00200000,
        STATUS_BAR_DISABLE_BACK  = 0x00400000,
        STATUS_BAR_DISABLE_CLOCK = 0x00800000,
        STATUS_BAR_DISABLE_RECENT= 0x01000000,
        STATUS_BAR_DISABLE_SEARCH= 0x02000000,
        PUBLIC_STATUS_BAR_VISIBILITY_MASK = 0x00003FF7,
        SYSTEM_UI_CLEARABLE_FLAGS = SYSTEM_UI_FLAG_LOW_PROFILE | SYSTEM_UI_FLAG_HIDE_NAVIGATION | SYSTEM_UI_FLAG_FULLSCREEN,
        SYSTEM_UI_LAYOUT_FLAGS = SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
    };
    /**
     * Find views that render the specified text.
     *
     * @see #findViewsWithText(ArrayList, CharSequence, int)*/
    enum FindViewFlags{
        FIND_VIEWS_WITH_TEXT =0x00000001,
        FIND_VIEWS_WITH_CONTENT_DESCRIPTION = 0x00000002,
        FIND_VIEWS_WITH_ACCESSIBILITY_NODE_PROVIDERS = 0x00000004
    };
    /*The undefined cursor position*/
    static constexpr int ACCESSIBILITY_CURSOR_POSITION_UNDEFINED = -1;
    static constexpr int SCREEN_STATE_OFF = 0x0;
    static constexpr int SCREEN_STATE_ON  = 0x1;
        
    //Indicates no axis of view scrolling.
    static constexpr int SCROLL_AXIS_NONE = 0;
    static constexpr int SCROLL_AXIS_HORIZONTAL = 1;
    static constexpr int SCROLL_AXIS_VERTICAL = 2;

    static constexpr int DRAG_FLAG_GLOBAL = 1 << 8;
    //static constexpr int DRAG_FLAG_GLOBAL_URI_WRITE = Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
    //static constexpr int DRAG_FLAG_GLOBAL_PERSISTABLE_URI_PERMISSION = Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION;
    static constexpr int DRAG_FLAG_OPAQUE = 1 << 9;
        
    //ScrollBarPosition
    static constexpr int SCROLLBAR_POSITION_DEFAULT = 0;
    static constexpr int SCROLLBAR_POSITION_LEFT = 1;
    static constexpr int SCROLLBAR_POSITION_RIGHT = 2;

    enum LayerType{
        LAYER_TYPE_NONE    =0,
        LAYER_TYPE_SOFTWARE=1,
        LAYER_TYPE_HARDWARE=2
    };
protected:
    /**
     * Mask for obtaining the bits which specify how to determine
     * whether a view is important for autofill.
     */
    static constexpr int PFLAG3_IMPORTANT_FOR_AUTOFILL_MASK = (IMPORTANT_FOR_AUTOFILL_AUTO  | IMPORTANT_FOR_AUTOFILL_YES | IMPORTANT_FOR_AUTOFILL_NO
           | IMPORTANT_FOR_AUTOFILL_YES_EXCLUDE_DESCENDANTS | IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS) << PFLAG3_IMPORTANT_FOR_AUTOFILL_SHIFT;

    static constexpr int SCROLL_INDICATORS_PFLAG3_MASK = PFLAG3_SCROLL_INDICATOR_TOP | PFLAG3_SCROLL_INDICATOR_BOTTOM | PFLAG3_SCROLL_INDICATOR_LEFT
           | PFLAG3_SCROLL_INDICATOR_RIGHT | PFLAG3_SCROLL_INDICATOR_START | PFLAG3_SCROLL_INDICATOR_END;

    //PFLAG2 in mPrivateFlag2
    static constexpr int ALL_RTL_PROPERTIES_RESOLVED = PFLAG2_LAYOUT_DIRECTION_RESOLVED |  PFLAG2_TEXT_DIRECTION_RESOLVED 
            | PFLAG2_TEXT_ALIGNMENT_RESOLVED | PFLAG2_PADDING_RESOLVED | PFLAG2_DRAWABLE_RESOLVED;
    static constexpr int PFLAG2_IMPORTANT_FOR_ACCESSIBILITY_MASK = (IMPORTANT_FOR_ACCESSIBILITY_AUTO | IMPORTANT_FOR_ACCESSIBILITY_YES
            | IMPORTANT_FOR_ACCESSIBILITY_NO | IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS) << PFLAG2_IMPORTANT_FOR_ACCESSIBILITY_SHIFT;

    static constexpr int PFLAG2_ACCESSIBILITY_LIVE_REGION_MASK = (ACCESSIBILITY_LIVE_REGION_NONE
            | ACCESSIBILITY_LIVE_REGION_POLITE | ACCESSIBILITY_LIVE_REGION_ASSERTIVE)<< PFLAG2_ACCESSIBILITY_LIVE_REGION_SHIFT;
public:
    class AttachInfo;
    class TransformationInfo;
    class TintInfo;
    class ForegroundInfo;
    class ListenerInfo;
    class ViewRunnable;
public:
    DECLARE_UIEVENT(bool,OnKeyListener,View& v, int keyCode, KeyEvent&);
    DECLARE_UIEVENT(bool,OnTouchListener,View&v, MotionEvent&);
    DECLARE_UIEVENT(bool,OnHoverListener,View&v, MotionEvent&);
    DECLARE_UIEVENT(bool,OnGenericMotionListener,View&v, MotionEvent&);
    DECLARE_UIEVENT(bool,OnCapturedPointerListener,View&v, MotionEvent&);
    DECLARE_UIEVENT(void,OnClickListener,View&);
    /* android-36 View.OnLongClickListener (View.java:31710-31729): the
     * interface with its API-33 default method. The port shape: a struct
     * with the two slots — a single lambda converts implicitly (every
     * existing install site compiles unchanged), operator() keeps the
     * invoke sites, explicit operator bool keeps the guards, and an EMPTY
     * default-haptic slot IS the default method's true. */
    struct OnLongClickListener:EventSet {
        std::function<bool(View&)> onLongClick;
        std::function<bool(View&)> onLongClickUseDefaultHapticFeedback;
        OnLongClickListener() = default;
        // templated converting ctor: a lambda OR std::function installs in
        // one user conversion (setOnLongClickListener([&](View&){...})
        // compiles unchanged); same-type copies still pick the implicit
        // copy ctor over the template.
        template<typename F>
        OnLongClickListener(F f) : onLongClick(std::move(f)) {}
        bool operator()(View& v) const { return onLongClick(v); }
        explicit operator bool() const { return static_cast<bool>(onLongClick); }
    };
    DECLARE_UIEVENT(bool,OnDragListener,View&,DragEvent&);
    DECLARE_UIEVENT(bool,OnContextClickListener,View&);
    DECLARE_UIEVENT(void,OnCreateContextMenuListener,ContextMenu&,View&,ContextMenuInfo*);
    DECLARE_UIEVENT(void,OnFocusChangeListener,View&,bool);
    DECLARE_UIEVENT(void,OnScrollChangeListener,View& v, int, int, int, int);
    DECLARE_UIEVENT(void,OnSystemUiVisibilityChangeListener,int);
    DECLARE_UIEVENT(WindowInsets, OnApplyWindowInsetsListener,View&,const WindowInsets&);
    typedef CallbackBase<void,View&,int,int,int,int,int,int,int,int>OnLayoutChangeListener;
    typedef CallbackBase<bool,View&,KeyEvent&>OnUnhandledKeyEventListener;
    struct OnAttachStateChangeListener:public EventSet{
        std::function<void(View&)>onViewAttachedToWindow;
        std::function<void(View&)>onViewDetachedFromWindow;
    };
    class AccessibilityDelegate;
private:
    friend ViewGroup;
    friend Window;
    friend FocusFinder;
    friend LayoutInflater;
    friend TouchDelegate;
    friend ViewPropertyAnimator;
    friend GhostView;
    class TooltipInfo;
    class CheckForTap;
    class CheckForLongPress;
    class ScrollabilityCache;
    class SendViewScrolledAccessibilityEvent;
    int mMinWidth;
    int mMinHeight;
    int mDrawingCacheBackgroundColor;
    int mOldWidthMeasureSpec;
    int mOldHeightMeasureSpec;
    int mVerticalScrollbarPosition;
    float mLongClickX ,mLongClickY;
    float mFrameContentVelocity;
    // android-36 View.java:5831 — CATEGORY_DEFAULT (NaN) until set; unlike
    // the velocity twin the value persists across draw passes (CTS asserts
    // it survives the draw).
    float mPreferredFrameRate;
    int mOutlineSpotShadowColor = 0xFF000000;     // BLACK (RenderNode fold)
    int mOutlineAmbientShadowColor = 0xFF000000;
    int mNextFocusLeftId;
    int mNextFocusRightId;
    int mNextFocusUpId;
    int mNextFocusDownId;
    int mNextFocusForwardId;
    int mNextClusterForwardId;
    int mTouchSlop;
    Insets mLayoutInsets;
 
    // Packed bools (uint8_t bitfield group — 6 bits of one byte).
    uint8_t mInContextButtonPress : 1;
    uint8_t mHoveringTouchDelegate : 1;
    uint8_t mHasAnimationMatrix : 1;
    uint8_t mBackgroundSizeChanged : 1;
    uint8_t mDefaultFocusHighlightSizeChanged : 1;
    uint8_t mBoundsChangedmDefaultFocusHighlightSizeChanged : 1;
    bool mHasPerformedLongPress;   // NOT packed: touched outside view/ (subclass)
    bool mIgnoreNextUpEvent;       // NOT packed: touched outside view/
    bool mDefaultFocusHighlightEnabled; // NOT packed: touched outside view/

    ViewOverlay* mOverlay;
    std::shared_ptr<bool> mAliveFlag;   // see getAliveFlag(); flipped in ~View
    // The ViewGroup whose mDisappearingChildren currently parks this view
    // (the removed-but-animating-out parking lot). AOSP leans on GC here; the
    // port unparks in ~View so a host NEVER walks or draws a destroyed view
    // (dispatchDraw renders this list every frame; dispatchDetachedFromWindow
    // walks it at teardown) — same no-GC-counterpart philosophy as the
    // Choreographer purge below it.
    ViewGroup* mDisappearingHost = nullptr;
    HandlerActionQueue*mRunQueue;
    PointerIcon* mPointerIcon;
    InputEventConsistencyVerifier* mInputEventConsistencyVerifier;
    ViewTreeObserver* mFloatingTreeObserver;
    StateListAnimator* mStateListAnimator;
    TouchDelegate*mTouchDelegate;
    ViewPropertyAnimator* mAnimator;
    ViewGroup* mNestedScrollingParent;
    LongSparseLongArray mMeasureCache;
    // AOSP null-until-set strings (View.java:5018/5865) — lazily allocated
    // pointers; empty until first set.
    std::string* mStartActivityRequestWho = nullptr;
    std::string* mTransitionName = nullptr; // android.view.View transitionName (shared-element / name matching)
    GhostView* mGhostView = nullptr; // android.view.View#mGhostView — set by GhostView::addGhost
    std::unique_ptr<Cairo::Matrix> mAnimationMatrix;   // set by setAnimationMatrix; applied AFTER getMatrix in draw (AOSP: null until set)
    ScrollabilityCache*mScrollCache;

    Drawable* mBackground;
    Drawable* mDefaultFocusHighlight;
    Drawable* mDefaultFocusHighlightCache;
    Drawable* mScrollIndicatorDrawable;
	
    CheckForTap* mPendingCheckForTap;
    Runnable mPerformClick;
    SendViewScrolledAccessibilityEvent* mSendViewScrolledAccessibilityEvent;
    CheckForLongPress* mPendingCheckForLongPress;
    Runnable mUnsetPressedState;
    class RoundScrollbarRenderer* mRoundScrollbarRenderer;
    class TintInfo* mBackgroundTint;
    class ForegroundInfo* mForegroundInfo;
private:	
    View(View &&) =delete;
    View(const View&) = delete;
    View&operator=(View&) = delete;
    View&operator=(const View&) = delete;
    //Temporary values used to hold (x,y) coordinates when delegating from the
    // two-arg performLongClick() method to the legacy no-arg version
    void setKeyedTag(int key,void* tag, std::function<void(void*)> dtor = {});
    bool hasPendingLongPressCallback()const;
    void removeTapCallback();
    void removeLongPressCallback();
    void removePerformClickCallback();
    void removeUnsetPressCallback();
    HandlerActionQueue* getRunQueue();

    void checkForLongClick(int delayOffset,int x,int y);
    bool performClickInternal();
    bool performLongClickInternal(float x,float y);
    void setPressed(bool pressed,float x,float y);
    void resetPressedState();
    void hideTooltip();
    bool showHoverTooltip();
    void handleTooltipUp();
    bool showTooltip(int x, int y, bool fromLongClick);
    bool showLongClickTooltip(int x, int y);
    void initView();
    void drawBackground(Canvas&canvas);
    void applyBackgroundTint();
    void applyForegroundTint();
    View* findViewInsideOutShouldExist(View* root, int id)const;
    void sendAccessibilityHoverEvent(int eventType);
    bool requestFocusNoSearch(int direction,Rect*previouslyFocusedRect);
    bool hasAncestorThatBlocksDescendantFocus()const;
    void setAlphaInternal(float);
    float getFinalAlpha()const;
    void debugDrawFocus(Canvas&canvas);
    Drawable* getDefaultFocusHighlightDrawable();
    void setDefaultFocusHighlight(Drawable* highlight);
    void switchDefaultFocusHighlight();
    void drawDefaultFocusHighlight(Canvas& canvas);

    void sizeChange(int newWidth,int newHeight,int oldWidth,int oldHeight);
    void setMeasuredDimensionRaw(int measuredWidth, int measuredHeight);
    bool isPerformHapticFeedbackSuppressed(int feedbackConstant, int flags);
    int  computeHapticFeedbackPrivateFlags();
    void initializeScrollbarsInternal(const TypedArray& a);
    void initializeScrollBarDrawable();
    void initScrollCache();
    // AOSP View.getFocusableAttribute: focusable="true/false" is stored as
    // TYPE_INT_BOOLEAN in binary AXML, so plain getInt would mis-read it.
    int getFocusableAttribute(const TypedArray& a);
    ScrollabilityCache* getScrollCache();
    bool initialAwakenScrollBars();
    Drawable* getAutofilledDrawable();
    void drawAutofilledHighlight(Canvas& canvas);
    bool isOnVerticalScrollbarThumb(int x,int y);
    bool isOnHorizontalScrollbarThumb(int x,int y);
    bool dispatchTouchExplorationHoverEvent(MotionEvent& event);
    bool isHoverable()const;
    bool hasSize()const;
    bool canTakeFocus()const;
    void getStraightVerticalScrollBarBounds(Rect*drawBounds, Rect*touchBounds=nullptr);
    void getVerticalScrollBarBounds(Rect*bounds, Rect*touchBounds=nullptr);
    void getHorizontalScrollBarBounds(Rect*drawBounds, Rect*touchBounds);
    void initializeScrollIndicatorsInternal();
public:
    // android-36 has this PRIVATE (View.java:14763); public here is a CTS
    // accommodation (android.view.cts reaches it via the package seam).
    void setFocusedInCluster(View* cluster);
protected:
    void updateFocusedInCluster(View* oldFocus,int direction);
    void updatePflags3AndNotifyA11yIfChanged(int mask, bool newValue);
    void updatePreferKeepClearForFocus();
    void updatePositionUpdateListener();
    bool dispatchGenericMotionEventInternal(MotionEvent& event);
    void populateAccessibilityNodeInfoDrawingOrderInParent(AccessibilityNodeInfo& info);
    void notifySubtreeAccessibilityStateChangedByParentIfNeeded();
    static int numViewsForAccessibility(View* view);
    static float sanitizeFloatPropertyValue(float,const std::string&);
    static float sanitizeFloatPropertyValue(float,const std::string&,float,float);
    View* findLabelForView(View* view, int labeledId);
    bool applyLegacyAnimation(ViewGroup* parent, int64_t drawingTime, Animation* a, bool scalingRequired);
    bool needRtlPropertiesResolution()const;
    bool skipInvalidate()const;
    void buildDrawingCache(bool autoScale);
    void buildDrawingCacheImpl(bool autoScale);
    bool hasParentWantsFocus()const;
    void cleanupDraw();
    void invalidateInternal(int l, int t, int r, int b, bool invalidateCache,bool fullInvalidate);
    View* findAccessibilityFocusHost(bool searchDescendants);
    bool hasListenersForAccessibility() const;
    bool isAccessibilityPane()const;
    bool isAutofillable();
    void postSendViewScrolledAccessibilityEventCallback(int dx, int dy);
    void cancel(SendViewScrolledAccessibilityEvent* callback);
    void setOutlineProviderFromAttribute(int providerInt);
    void rebuildOutline();
    HapticScrollFeedbackProvider*getScrollFeedbackProvider();
    void doRotaryProgressForScrollHaptics(MotionEvent& rotaryEvent);
    void doRotaryLimitForScrollHaptics(MotionEvent& rotaryEvent);
    void processScrollEventForRotaryEncoderHaptics();
protected:
    static bool sIgnoreMeasureCache;
    static bool sAlwaysRemeasureExactly;
    static bool sPreserveMarginParamsInLayoutParamConversion;
    int mID;
    uint64_t mUniqueDrawingId;
    int mSourceLayoutId = 0;   // android-36 :5781 (ID_NULL; AttributeSet plumbing not ported)
    int mLayerType;
    int mAutofillViewId;
    int mAccessibilityViewId;
    int mAccessibilityCursorPosition;
    int mScrollX;
    int mScrollY;
    int mOverScrollMode;
    int mViewFlags;
    int mPrivateFlags;
    int mPrivateFlags2;
    int mPrivateFlags3;
    int mPrivateFlags4;
    int mPaddingLeft;
    int mPaddingRight;
    int mPaddingTop;
    int mPaddingBottom;
    int mMeasuredWidth;
    int mMeasuredHeight;

    int mUserPaddingLeft; //set by the user to append to the scrollbar's size.
    int mUserPaddingRight;
    int mUserPaddingBottom;
    /* Cache the paddingStart set by the user to append to the scrollbar's size. */
    int mUserPaddingStart;
    /* Cache the paddingEnd set by the user to append to the scrollbar's size.*/
    int mUserPaddingEnd;
    /* Cache initial left padding*/
    int mUserPaddingLeftInitial;
    /* Cache initial right padding*/
    int mUserPaddingRightInitial;
    // Java zero-initializes instance fields; the first setSystemUiVisibility()
    // compares against this member before any assignment (android-36 View.java
    // declares it bare and leans on that language guarantee).
    int mSystemUiVisibility = 0;
    int mTransientStateCount;
    int mWindowAttachCount;
    int mLabelForId;
    int mAccessibilityTraversalBeforeId;
    int mAccessibilityTraversalAfterId;
    // Packed bools (uint8_t bitfield group — 5 bits of one byte).
    uint8_t mLeftPaddingDefined : 1;
    uint8_t mRightPaddingDefined : 1;
    uint8_t mLastIsOpaque : 1;
    uint8_t mWillNotCacheDrawing : 1;
    uint8_t mSendingHoverAccessibilityEvents : 1;   // Java zero-default (uninit branch at the hover a11y gate)
    // Refcounted: owning setters (the shared_ptr overload) release on the last
    // view/ref; the raw-pointer setter stays AOSP's borrowed contract (the view
    // never frees it — wrapped with a no-op deleter). One delegate instance may
    // be set on many views (RecyclerViewAccessibilityDelegate::ItemDelegate),
    // which is why the field cannot be a plain owned pointer.
    std::shared_ptr<AccessibilityDelegate> mAccessibilityDelegate;
    // androidx ViewCompat action list (custom + replacement actions). The view
    // owns the action instances; the AccessibilityViewCommand each carries is
    // borrowed (caller-owned), like every other listener in the tree.
    std::vector<AccessibilityNodeInfo::AccessibilityAction*>* mAccessibilityActions = nullptr; // androidx-only; AOSP field absent (null)
    void ensureAccessibilityDelegateForActions();
    void addAccessibilityAction(AccessibilityNodeInfo::AccessibilityAction* action);
    void removeActionWithId(int actionId);
    int getAvailableActionId(const std::string& label) const;
    bool dispatchViewCommandAction(int action, Bundle* arguments);
    Rect mClipBounds;
    std::string* mContentDescription = nullptr;
    std::string* mStateDescription = nullptr;
    std::string* mAccessibilityPaneTitle = nullptr;
    Cairo::RefPtr<Cairo::ImageSurface> mDrawingCache;
    Cairo::RefPtr<Cairo::ImageSurface> mUnscaledDrawingCache;
    void* mTag;
    Context* mContext;
    LayoutParams* mLayoutParams;
    TransformationInfo* mTransformationInfo;
    struct KeyedTagEntry { void* ptr = nullptr; std::function<void(void*)> dtor; };
    SparseArray<KeyedTagEntry>* mKeyedTags;
    sp<Animation> mCurrentAnimation;
    std::vector<int>* mDrawableState = nullptr;   // AOSP int[] mDrawableState = null (View.java:5404)
    ViewOutlineProvider mOutlineProvider;
    HapticScrollFeedbackProvider* mScrollFeedbackProvider;
    int mTop,mLeft,mRight,mBottom;
    ViewGroup * mParent;
    AttachInfo* mAttachInfo;
    RenderNode* mRenderNode;
    ListenerInfo* mListenerInfo;
    class TooltipInfo* mTooltipInfo;
    ListenerInfo*getListenerInfo();
protected:
    virtual void internalSetPadding(int left, int top, int right, int bottom);
    void assignParent(ViewGroup*p);
    bool debugDraw()const;
    void setBackgroundBounds();
    int dipsToPixels(int dips)const;
    void computeOpaqueFlags();
    bool hasOpaqueScrollbars()const;
    virtual void resolveDrawables();
    bool areDrawablesResolved()const;
public:
    // AOSP: public API (android:duplicateParentState is its XML form).
    void setDuplicateParentStateEnabled(bool);
    bool isDuplicateParentStateEnabled()const;
protected:

    int getWindowAttachCount()const;
    void recomputePadding();
    virtual bool isPaddingOffsetRequired()const;
    virtual int getLeftPaddingOffset();
    virtual int getRightPaddingOffset();
    virtual int getTopPaddingOffset();
    virtual int getBottomPaddingOffset();
    int getFadeTop(bool offsetRequired);
    int getFadeHeight(bool offsetRequired);
    bool isHardwareAccelerated()const;
public:
    // android.view.View: getClipBounds/setClipBounds are public. CDROID keeps the rest
    // of this section protected; these two are bumped to public for clients and the
    // transition ChangeClipBounds property.
    void setClipBounds(const Rect*clipBounds);
    bool getClipBounds(Rect&outRect);
protected:
    void invalidateParentIfNeededAndWasQuickRejected();
    virtual void invalidateInheritedLayoutMode(int);
    void destroyDrawingCache();
    void resetResolvedDrawablesInternal();
    Cairo::RefPtr<Cairo::ImageSurface>getDrawingCache(bool autoScale);
    virtual bool hasWindowFocus()const;

public:
    // android.view.View exposes setLeftTopRightBottom to the transition framework
    // (ChangeBounds position/bounds animation). Bumped to public; rest stays protected.
    void setLeftTopRightBottom(int left, int top, int right, int bottom);
protected:
    virtual bool setFrame(int x,int y,int w,int h);
    virtual void resetResolvedDrawables();
    virtual bool verifyDrawable(Drawable*)const;
    virtual void drawableStateChanged();
    virtual std::vector<int> onCreateDrawableState(int);
    /* AOSP View.setFlags is package-private and non-virtual; keeping it virtual
     * here made Window::setFlags (the AOSP Window.setFlags window-flag API,
     * Window.java:1089) an accidental OVERRIDE — every View flag write on a
     * Window (setFocusable/setEnabled/setClickable from View code) silently
     * rewrote mWindowAttributes.flags instead of mViewFlags, so windows never
     * became View-focusable and the WindowManager restart scan skipped them. */
    void setFlags(int flag,int mask);
    virtual bool hasFlag(int flag) const;
    bool fitSystemWindows(Rect& insets);
    void applyInsets(const Rect& insets);
    void postUpdate(const Runnable& r);
    virtual void dispatchSetSelected(bool selected);
    virtual void dispatchSetPressed(bool pressed);
    virtual void dispatchVisibilityChanged(View& changedView,int visiblity);
    virtual bool dispatchVisibilityAggregated(bool isVisible);
    virtual void dispatchWindowFocusChanged(bool);
    virtual bool dispatchTooltipHoverEvent(MotionEvent& event);
    void handleTooltipKey(KeyEvent& event);
    virtual void onWindowFocusChanged(bool hasWindowFocus);
    virtual void onVisibilityChanged(View& changedView,int visibility);
    virtual void onDisplayHint(int hint/*Visibility*/);
    virtual void onAttachedToWindow();
    virtual void onDetachedFromWindow();
    virtual void onDetachedFromWindowInternal();
    /* AOSP View.java:28158 @hide debug(int depth) — the hierarchy dump
     * logger. Protected upstream; the port keeps it virtual-protected and
     * test mocks publicize through a using-decl (the attachLayoutAnimation
     * Parameters precedent in the CTS file). */
    virtual void debug(int depth);
    /* AOSP View.debugIndent (View.java:28227): (depth*2+3)*2 spaces. */
    static std::string debugIndent(int depth);
    virtual void  onMeasure(int widthMeasureSpec, int heightMeasureSpec);
    virtual void dispatchDraw(Canvas&);
    virtual void onFocusChanged(bool,int,Rect*);
    virtual void onFocusLost();
    void updateSystemGestureExclusionRects();
    void updateKeepClearRects();
    std::vector<Rect>collectPreferKeepClearRects();
    bool computeFitSystemWindows(Rect& inoutInsets, Rect& outLocalInsets)const;
    virtual void clearParentsWantFocus();
    virtual void clearFocusInternal(View* focused, bool propagate, bool refocus);
    virtual void handleFocusGainInternal(int direction,Rect*previouslyFocusedRect);
    bool awakenScrollBars();
    bool awakenScrollBars(int startDelay, bool invalidate);

public:
    /* AOSP View.java: public faces (were protected in the port - a
     * signature-fidelity debt surfaced by SystemGestureExclusionRectsTest). */
    virtual void setSystemGestureExclusionRects(const std::vector<Rect>&rects);
    /* Collect `view`'s own exclusion rects plus every descendant's, offset
     * into the parent coordinate space (the window-coord aggregation behind
     * the VTO OnSystemGestureExclusionRectsChanged notify). */
    static void gatherSystemGestureExclusionRects(View& view, std::vector<Rect>& out);
    std::vector<Rect> getSystemGestureExclusionRects();
protected:
    void setPreferKeepClear(bool preferKeepClear);
    bool isPreferKeepClear()const;
    void setPreferKeepClearRects(const std::vector<Rect>& rects);
    std::vector<Rect> getPreferKeepClearRects()const;
    void setUnrestrictedPreferKeepClearRects(const std::vector<Rect>& rects);
    std::vector<Rect>getUnrestrictedPreferKeepClearRects()const;

    static int combineVisibility(int vis1, int vis2);
    WindowInsets* getRootWindowInsets();
    virtual void onSizeChanged(int w,int h,int oldw,int oldh);
    virtual void onScrollChanged(int l, int t, int oldl, int oldt);
    virtual void onLayout(bool ,int,int,int,int);
    virtual void onDraw(Canvas& ctx);
    virtual void onDrawForeground(Canvas& canvas);
    virtual void onFinishInflate();
    virtual void dispatchSetActivated(bool activated);
    virtual void dispatchAttachedToWindow(AttachInfo*info,int visibility);
public:
    // AOSP View.dispatchDetachedFromWindow is public (View.java) — teardown
    // owners outside the View hierarchy (fragment special-effects reclamation)
    // dispatch it before freeing a tree that was parked in mDisappearingChildren
    // and never received the detach dispatch.
    virtual void dispatchDetachedFromWindow();
protected:
    virtual void dispatchCancelPendingInputEvents();
    virtual void onCancelPendingInputEvents();
    bool canReceivePointerEvents()const;
public:
    // android-36 has the obscured-touch filter face public (View.java).
    bool getFilterTouchesWhenObscured()const;
    void setFilterTouchesWhenObscured(bool enabled);
protected:
    bool onFilterTouchEventForSecurity(MotionEvent& event);
    virtual bool dispatchHoverEvent(MotionEvent&event);
    virtual bool dispatchTrackballEvent(MotionEvent& event);
    /* AOSP View.java:16716: public (was protected in the port). */
public:
    virtual bool dispatchCapturedPointerEvent(MotionEvent& event);
protected:
    virtual bool dispatchGenericPointerEvent(MotionEvent& event);
    virtual bool dispatchGenericFocusedEvent(MotionEvent& event);
    virtual bool hasHoveredChild()const;
    virtual bool pointInHoveredChild(MotionEvent& event);

public:
    // androidx View save/restore instance state (public on View). CDROID kept these protected
    // historically; made public so FragmentStateManager.saveViewState can drive them.
    virtual void saveHierarchyState(SparseArray<Parcelable*>& container);
    virtual void dispatchSaveInstanceState(SparseArray<Parcelable*>& container);
    virtual Parcelable* onSaveInstanceState();
    virtual void restoreHierarchyState(SparseArray<Parcelable*>& container);
    virtual void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container);
    virtual void onRestoreInstanceState(Parcelable& state);

protected:
    static int combineMeasuredStates(int curState, int newState);
    static std::vector<int>& mergeDrawableStates(std::vector<int>&baseState,const std::vector<int>&additionalState);
    void damageInParent();
    void transformRect(Rect&rect);
    virtual bool hasDefaultFocus()const;
    virtual int getSuggestedMinimumWidth();
    virtual int getSuggestedMinimumHeight();
    void setMeasuredDimension(int measuredWidth, int measuredHeight);
    virtual ContextMenuInfo* getContextMenuInfo();
    virtual void onCreateContextMenu(ContextMenu& menu);
    virtual bool handleScrollBarDragging(MotionEvent& event);
    bool performButtonActionOnTouchDown(MotionEvent&);
    virtual bool updateLocalSystemUiVisibility(int localValue, int localChanges);

    virtual void onAnimationStart();
    virtual void onAnimationEnd();
    virtual bool onSetAlpha(int alpha);

    bool isVerticalScrollBarHidden()const;
    bool shouldDrawRoundScrollbar()const;

    bool isOnScrollbar(int x,int y);
    bool isOnScrollbarThumb(int x,int y);
    bool isDraggingScrollBar()const;
    bool isVisibleToUser(Rect* boundInView);
    void dispatchCollectViewAttributes(AttachInfo* attachInfo, int visibility);
    void performCollectViewAttributes(AttachInfo* attachInfo, int visibility);
    void needGlobalAttributesUpdate(bool force);
    virtual void onConfigurationChanged(Configuration& newConfig);
    virtual bool overScrollBy(int deltaX, int deltaY, int scrollX, int scrollY, int scrollRangeX,
              int  scrollRangeY, int maxOverScrollX, int maxOverScrollY, bool isTouchEvent);
    virtual void onOverScrolled(int scrollX, int scrollY, bool clampedX, bool clampedY);
    virtual float getTopFadingEdgeStrength();
    virtual float getBottomFadingEdgeStrength();
    virtual float getLeftFadingEdgeStrength();
    virtual float getRightFadingEdgeStrength();
    virtual void getScrollIndicatorBounds(Rect&);
    virtual void onDrawScrollIndicators(Canvas& canvas);
    virtual void onDrawScrollBars(Canvas& canvas);
    virtual void onDrawHorizontalScrollBar(Canvas& canvas, Drawable* scrollBar,const Rect&);
    virtual void onDrawVerticalScrollBar (Canvas& canvas , Drawable* scrollBar,const Rect&);
    virtual void resetSubtreeAccessibilityStateChanged();
    bool traverseAtGranularity(int granularity, bool forward,  bool extendSelection);
    void sendViewTextTraversedAtGranularityEvent(int action, int granularity,
            int fromIndex, int toIndex);
    void ensureTransformationInfo();
public:
    void debug();   // android-36 View.java:28139: debug(0)
protected:
    // android-36 View.java aconfig reads, folded to static bools defaulting
    // flag-on (sToolkitSetFrameRateReadOnlyFlagValue :2474, plus the ViewGroup
    // propagation flag ViewGroup.java:9528 reads). Unlike the velocity twin
    // these are View STATICS in AOSP — the APIs work detached — so the port
    // keeps them static; the flag-off CTS flavors arrange the flag out-of-band.
    static bool sToolkitSetFrameRateReadOnlyFlagValue;
    static bool sToolkitViewGroupFrameRateApiFlagValue;
    static constexpr int PFLAG4_FORCED_OVERRIDE_FRAME_RATE = 0x40000000;
    static constexpr int PFLAG4_SELF_REQUESTED_FRAME_RATE  =
            (int)0x80000000;   // AOSP literal; two's-complement min int
    // android-36 View.java:34459-34490 — the propagation seam ViewGroup
    // overrides; the two PFLAG4 flag accessors ride mPrivateFlags4.
    virtual void overrideFrameRate(float frameRate, bool forceOverride);
    void setForcedOverrideFrameRateFlag(bool forcedOverride);
    bool getForcedOverrideFrameRateFlag() const;
    void setSelfRequestedFrameRateFlag(bool selfRequested);
    bool getSelfRequestedFrameRateFlag() const;
public:
    View(Context*ctx);   // AOSP View(Context)
    View(Context*ctx,const AttributeSet*attrs);
    // AOSP ctor: defStyleAttr flows in as a parameter (cdroid:attr/<widget>Style
    // resolved by the inflater factory). attrs is a nullable pointer (AOSP allows
    // constructing a styled view without XML attrs). The AttributeSet& ctor above
    // delegates here.
    View(Context*ctx,const AttributeSet*attrs,int defStyleAttr,int defStyleRes=0);
    virtual ~View();
    bool isShowingLayoutBounds()const;
    void setShowingLayoutBounds(bool debugLayout);
    virtual void draw(Canvas&canvas);
    bool draw(Canvas&canvas,ViewGroup*parent,int64_t drawingTime);

    virtual void invalidateParentCaches();
    virtual void invalidateParentIfNeeded();
    virtual void invalidateViewProperty(bool invalidateParent, bool forceRedraw);
    virtual void invalidate(const Rect&dirty);
    virtual void invalidate(int l,int t,int w,int h);
    virtual void invalidate(bool invalidateCache=true);

    bool isDirty()const;
    void postInvalidate();
    void postInvalidate(int left, int top, int width, int height);
    void postInvalidateDelayed(long delayMilliseconds);
    void postInvalidateDelayed(long delayMilliseconds, int left, int top,int width, int height);
    void postInvalidateOnAnimation();
    void postInvalidateOnAnimation(int left, int top, int width, int height);
    void invalidateDrawable(Drawable& who)override;
    int  getLayerType()const;
    void setLayerType(int);
    int  getDrawingCacheBackgroundColor()const;
    void setDrawingCacheBackgroundColor(int);
    void scheduleDrawable(Drawable& who,const Runnable& what, int64_t when)override;
    void unscheduleDrawable(Drawable& who,const Runnable& what)override;
    virtual void unscheduleDrawable(Drawable& who);

    const Rect getBound()const;
    void getHitRect(Rect*);
    bool pointInView(int localX,int localY,int slop)const;
    int64_t getDrawingTime()const;
    virtual void getFocusedRect(Rect&r);
    void getDrawingRect(Rect& outRect)const;
    bool getGlobalVisibleRect(Rect& r,Point*globalOffet);
    bool getLocalVisibleRect(Rect&r);

    void offsetTopAndBottom(int offset);
    void offsetLeftAndRight(int offset);
    void setLeft(int left);
    void setTop(int top);
    void setRight(int right);
    void setBottom(int bottom);
    int getLeft()const;
    int getTop()const;
    int getRight()const;
    int getBottom()const;
    int getWidth()const;
    int getHeight()const;
    int getPaddingTop();
    int getPaddingBottom();
    int getPaddingLeft();
    int getPaddingStart();
    int getPaddingRight();
    int getPaddingEnd();
    bool isPaddingRelative()const;
    Insets computeOpticalInsets();
    Insets getOpticalInsets();
    void resetPaddingToInitialValues();
    void setOpticalInsets(const Insets& insets);
    virtual void setPadding(int left, int top, int right, int bottom);
    virtual void setPaddingRelative(int start,int top,int end,int bottom);
    bool isPaddingResolved()const;
    void setTooltipText(const std::string& tooltipText);
    std::string getTooltipText()const;
    View* getTooltipView();   // AOSP @TestApi :33695 - the live tooltip content view, or null
    virtual void resolvePadding();
    virtual void onRtlPropertiesChanged(int layoutDirection);
    virtual bool resolveLayoutDirection();
    bool canResolveTextDirection()const;
    bool canResolveLayoutDirection()const;
    virtual int getMinimumHeight();
    virtual void setMinimumHeight(int minHeight);
    virtual int getMinimumWidth();
    virtual void setMinimumWidth(int minWidth);
    // AOSP View.getResources() (final): the Resources of the attached context.
    Resources& getResources();

    Animation* getAnimation()const;
    /*The View owns the animation it is currently running (one Animation per View:
    it holds per-run state). Callers must hand over an animation not referenced
    elsewhere — it is freed on clear/overwrite/detach/destroy.*/
    void setAnimation(Animation* animation);
    void startAnimation(Animation* animation);
    void clearAnimation();

    void applyDrawableToTransparentRegion(Drawable* dr,const Cairo::RefPtr<Cairo::Region>& region);
    virtual bool gatherTransparentRegion(const Cairo::RefPtr<Cairo::Region>& region);
    void setSoundEffectsEnabled(bool soundEffectsEnabled);
    void setWillNotCacheDrawing(bool willNotCache);
    bool willNotCacheDrawing() const { return mWillNotCacheDrawing; }
    // AOSP getOverlappingRendering (hasOverlappingRendering kept for the
    // port's earlier spelling).
    virtual bool getOverlappingRendering() const;
    bool isSoundEffectsEnabled()const;
    void playSoundEffect(int soundConstant);
    void setHapticFeedbackEnabled(bool hapticFeedbackEnabled);
    bool isHapticFeedbackEnabled()const;
    virtual bool performHapticFeedback(int feedbackConstant, int flags=0);
    void performHapticFeedbackForInputDevice(int feedbackConstant, int inputDeviceId,int inputSource, int flags);

    void setSystemUiVisibility(int visibility);
    int getSystemUiVisibility()const;
    int getWindowSystemUiVisibility()const;
    virtual void onWindowSystemUiVisibilityChanged(int visible);
    virtual void dispatchWindowSystemUiVisiblityChanged(int visible);
    void setOnSystemUiVisibilityChangeListener(const OnSystemUiVisibilityChangeListener& l);
    virtual void dispatchSystemUiVisibilityChanged(int visibility);
    void setDisabledSystemUiVisibility(int flags);

    bool startDragAndDrop(ClipData*,DragShadowBuilder*,void*myLocalState,int flags);
    void cancelDragDrop();
    void updateDragShadow(DragShadowBuilder*);
    virtual bool onDragEvent(DragEvent&);
    virtual bool dispatchDragEvent(DragEvent&);
    virtual bool canAcceptDrag();
    virtual bool dispatchDragEnterExitInPreN(DragEvent& event);
    bool callDragEventHandler(DragEvent& event);

    void setDrawingCacheEnabled(bool);
    bool isDrawingCacheEnabled()const;
    
    void setDefaultFocusHighlightEnabled(bool defaultFocusHighlightEnabled);
    bool getDefaultFocusHighlightEnabled()const;
    bool isLayoutDirectionResolved()const;
    int getLayoutDirection()const;
    virtual bool isOpaque()const;
    virtual void setLayoutDirection(int layoutDirection);
    void setRawLayoutDirection(int layoutDirection);
    bool isLayoutRtl()const;
    bool isSaveFromParentEnable()const;
    void setSaveFromParentEnabled(bool);
    bool isFocusableInTouchMode()const;
    virtual void setFocusable(int focusable);
    virtual void setFocusableInTouchMode(bool focusableInTouchMode);
    bool isScreenReaderFocusable()const;
    void setScreenReaderFocusable(bool screenReaderFocusable);
    bool isAccessibilityHeading() const;
    void setAccessibilityHeading(bool isHeading);
    virtual void drawableHotspotChanged(float x, float y);
    virtual void dispatchDrawableHotspotChanged(float x,float y);
    virtual void refreshDrawableState();
    virtual bool isDefaultFocusHighlightNeeded(const Drawable* background,const Drawable* foreground)const;
    virtual const std::vector<int>& getDrawableState();   // AOSP returns the cached int[] reference (zero copy)
    bool getKeepScreenOn()const;
    void setKeepScreenOn(bool);

    int getNextFocusLeftId()const;
    void setNextFocusLeftId(int id);
    int getNextFocusRightId()const;
    void setNextFocusRightId(int id);
    int getNextFocusUpId()const;
    void setNextFocusUpId(int id);
    int getNextFocusDownId()const;
    void setNextFocusDownId(int id);
    int getNextFocusForwardId()const;
    void setNextFocusForwardId(int id);
    int getNextClusterForwardId()const;
    void setNextClusterForwardId(int);

    int getScrollBarSize()const;
    void setScrollBarSize(int scrollBarSize);
    virtual void setScrollBarStyle(int style);
    int  getScrollBarStyle()const;
    bool isHorizontalScrollBarEnabled()const;
    void setHorizontalScrollBarEnabled(bool);
    bool isVerticalScrollBarEnabled()const;
    void setVerticalScrollBarEnabled(bool);
    virtual int getHorizontalScrollbarHeight()const;
    virtual int getVerticalScrollbarWidth()const;
    virtual int getVerticalScrollbarPosition()const;
    bool isScrollContainer()const;
    void setScrollContainer(bool isScrollContainer);
    bool isHorizontalFadingEdgeEnabled()const;
    void setHorizontalFadingEdgeEnabled(bool horizontalFadingEdgeEnabled);
    bool isVerticalFadingEdgeEnabled()const;
    void setVerticalFadingEdgeEnabled(bool verticalFadingEdgeEnabled);

    virtual void setVerticalScrollbarPosition(int position);
    void setVerticalScrollbarThumbDrawable(Drawable* drawable);
    void setVerticalScrollbarTrackDrawable(Drawable* drawable);
    void setHorizontalScrollbarThumbDrawable(Drawable* drawable);
    void setHorizontalScrollbarTrackDrawable(Drawable* drawable);
    Drawable* getVerticalScrollbarThumbDrawable()const;
    Drawable* getVerticalScrollbarTrackDrawable()const;
    Drawable* getHorizontalScrollbarThumbDrawable()const;
    Drawable* getHorizontalScrollbarTrackDrawable()const;
    void setScrollbarFadingEnabled(bool fadeScrollbars);
    bool isScrollbarFadingEnabled()const;
    int  getScrollBarDefaultDelayBeforeFade()const;
    void setScrollBarDefaultDelayBeforeFade(int scrollBarDefaultDelayBeforeFade);
    int  getScrollBarFadeDuration()const;
    void setScrollBarFadeDuration(int scrollBarFadeDuration);

    int getScrollIndicators()const;
    virtual void setScrollIndicators(int indicators,int mask=SCROLL_INDICATORS_PFLAG3_MASK >> SCROLL_INDICATORS_TO_PFLAGS3_LSHIFT);
    virtual void computeScroll();
    virtual int  computeHorizontalScrollRange();
    virtual int  computeHorizontalScrollOffset();
    virtual int  computeHorizontalScrollExtent();
    virtual int  computeVerticalScrollRange();
    virtual int  computeVerticalScrollOffset();
    virtual int  computeVerticalScrollExtent();
    virtual bool canScrollHorizontally(int direction);
    virtual bool canScrollVertically(int direction);

    void  setRevealOnFocusHint(bool revealOnFocus);
    bool  getRevealOnFocusHint()const;
    virtual bool isAttachedToWindow()const;
    bool  isLaidOut()const;
    bool  willNotDraw()const;
    void  setWillNotDraw(bool willNotDraw);
    const Rect getClientRect()const;
    bool  hasOnClickListeners()const;
    // android-36 View.hasOnLongClickListeners (View.java:10649): the
    // long-click arm of the listener-presence pair.
    bool  hasOnLongClickListeners()const;
    virtual void setOnClickListener(const OnClickListener& l);
    virtual void setOnLongClickListener(const OnLongClickListener& l);
    void setOnContextClickListener(const OnContextClickListener& l);
    void setOnCreateContextMenuListener(const OnCreateContextMenuListener& l);
    virtual void setOnFocusChangeListener(const OnFocusChangeListener& listtener);
    OnFocusChangeListener getOnFocusChangeListener() const;
    virtual void setOnScrollChangeListener(const OnScrollChangeListener& l);
    void  addOnLayoutChangeListener(const OnLayoutChangeListener& listener);
    void  removeOnLayoutChangeListener(const OnLayoutChangeListener& listener);
    void  addOnAttachStateChangeListener(const OnAttachStateChangeListener& listener);
    void  removeOnAttachStateChangeListener(const OnAttachStateChangeListener& listener);
    virtual bool performClick();
    virtual bool performLongClick();
    virtual bool performLongClick(float x,float y);
    bool callOnClick();
    void getHotspotBounds(Rect& outRect);
    void getBoundsOnScreen(Rect& outRect, bool clipToParent=false);
    void cancelPendingInputEvents();
    virtual void cancelLongPress();
    void setTouchDelegate(TouchDelegate* delegate);
    TouchDelegate* getTouchDelegate()const;
    bool  performContextClick(float x, float y);
    bool  performContextClick();
    virtual bool showContextMenu();
    virtual bool showContextMenu(float x, float y);
    void startActivityForResult(Intent intent, int requestCode);
    virtual bool dispatchActivityResult(const std::string& who, int requestCode, int resultCode, Intent data);
    virtual void onActivityResult(int requestCode, int resultCode, Intent data);
    void setOnKeyListener(const OnKeyListener& l);
    void setOnTouchListener(const OnTouchListener& l);
    void setOnGenericMotionListener(const OnGenericMotionListener& l);
    void setOnHoverListener(const OnHoverListener& l);
    void setOnDragListener(const OnDragListener& l);
    // Foreground color

    //foreground/background
    Drawable* getForeground()const;
    virtual void setForeground(Drawable* foreground);
    bool isForegroundInsidePadding()const;
    int getForegroundGravity()const;
    void setForegroundGravity(int gravity);
    void setForegroundTintList(const RefPtr<ColorStateList>& tint);
    void setForegroundTintMode(int tintMode);
    void setForegroundTintBlendMode(int blendMode);
    const RefPtr<ColorStateList> getForegroundTintList();
    virtual void onResolveDrawables(int layoutDirection);

    virtual void jumpDrawablesToCurrentState();
    Drawable*getBackground()const;
    virtual void setBackground(Drawable*background);
    virtual void setBackgroundColor(int color);
    void setBackgroundResource(int resId);
    void setBackgroundTintList(const RefPtr<ColorStateList>& tint);
    void setBackgroundTintMode(int tintMode);
    int getBackgroundTintMode() const;
    const RefPtr<ColorStateList> getBackgroundTintList()const;
    virtual int getSolidColor()const;

    AccessibilityDelegate* getAccessibilityDelegate()const;
    void setAccessibilityDelegate(AccessibilityDelegate* delegate);
    void setAccessibilityDelegate(std::shared_ptr<AccessibilityDelegate> delegate);
    // androidx.core.view.ViewCompat's accessibility-action helpers, collapsed
    // onto View per the Compat-strip rule (android-36 View itself has none).
    bool hasAccessibilityDelegate() const;
    /** Adds a custom action; @return its id, or NO_ID when all 32 slots are
        taken (androidx hands out accessibility_custom_action_0..31). */
    int addAccessibilityAction(const std::string& label, AccessibilityViewCommand* command);
    void removeAccessibilityAction(int actionId);
    /** Replaces an action's behavior/label — label==nullptr && command==nullptr
        removes it (androidx replaceAccessibilityAction semantics). */
    void replaceAccessibilityAction(const AccessibilityNodeInfo::AccessibilityAction& replacedAction,
            const char* label, AccessibilityViewCommand* command);
    virtual AccessibilityNodeProvider* getAccessibilityNodeProvider();
    bool isActionableForAccessibility()const;
    void notifyViewAccessibilityStateChangedIfNeeded(int changeType);
    virtual void notifySubtreeAccessibilityStateChangedIfNeeded();
    bool dispatchNestedPrePerformAccessibilityAction(int action, Bundle* arguments);
    virtual bool performAccessibilityAction(int action, Bundle* arguments);
    virtual bool performAccessibilityActionInternal(int action, Bundle* arguments);
    virtual std::string getIterableTextForAccessibility();
    virtual bool isAccessibilitySelectionExtendable()const;
    virtual int getAccessibilitySelectionStart()const;
    virtual int getAccessibilitySelectionEnd()const;
    virtual void setAccessibilitySelection(int start, int end);
    virtual void prepareForExtendedAccessibilitySelection();
    virtual TextSegmentIterator* getIteratorForGranularity(int granularity);
    void setTransitionVisibility(int visibility);

    bool isTemporarilyDetached()const;
    virtual void dispatchStartTemporaryDetach();
    virtual void dispatchFinishTemporaryDetach();
    virtual void onFinishTemporaryDetach();
    virtual void onStartTemporaryDetach();
    virtual bool hasTransientState()const;
    void setHasTransientState(bool hasTransientState);

    static int generateViewId();
    static bool isViewIdGenerated(int id);
    void setId(int id);
    int  getId()const;
    /** android-36 View.java:27229 - the layout resource this view was
     *  inflated from, or ID_NULL. (The AttributeSet source-res plumbing
     *  36 uses at :6001 is not ported - binary-XML seam, ledgered.) */
    int  getSourceLayoutResId()const{return mSourceLayoutId;}
    void setLabelFor(int);
    int  getLabelFor()const;
    int  getAccessibilityViewId();
    int getAutofillViewId();
    int getAccessibilityWindowId()const;
    void setAccessibilityTraversalBefore(int beforeId);
    int getAccessibilityTraversalBefore()const;
    void setAccessibilityTraversalAfter(int afterId);
    int getAccessibilityTraversalAfter()const;
    int  getAutoFillViewId();
    void setTag(void*);
    void* getTag()const;
    void setTag(int key,void*tag);
    // Set a key tag whose payload this View owns: ~View invokes dtor(tag). Use for heap payloads
    // (SEC cache / SparseArray<Scene*> / int[2]) that java would GC.
    void setTag(int key,void*tag, std::function<void(void*)> dtor);
    void* getTag(int key)const;
    void setTagInternal(int key,void* tag);
    void setContentDescription(const std::string&);
    virtual std::string getContentDescription()const;
    virtual void setStateDescription(const std::string& stateDescription);
    std::string getStateDescription() const;
    /** AOSP View.announceForAccessibility: send a TYPE_ANNOUNCEMENT event
     *  carrying the given text — screen readers speak it immediately. */
    void announceForAccessibility(const std::string& text);
    void setIsRootNamespace(bool);
    bool isRootNamespace()const;
    cdroid::Context*getContext()const;

    /** 启动一个 ActionMode (浮窗/popup 式), 锚定本 View。返回的 mode 由调用方 finish()/管理。 */
    ActionMode* startActionMode(const ActionMode::Callback& callback);
    ActionMode* startActionMode(const ActionMode::Callback& callback, int type);
    virtual void scrollTo(int x,int y);
    virtual void scrollBy(int dx,int dy);
    void setScrollX(int x);
    void setScrollY(int y);
    int getScrollX()const;
    int getScrollY()const;
    static View*inflate(Context*,int, ViewGroup* root);
    int getOverScrollMode()const;
    virtual void setOverScrollMode(int overScrollMode);
    int getVerticalFadingEdgeLength()const;
    int getHorizontalFadingEdgeLength()const;
    void setFadingEdgeLength(int length);
    int getFadingEdgeLength() const;
    void transformFromViewToWindowSpace(int*);
    void mapRectFromViewToScreenCoords(RectF& rect, bool clipToParent);
    void getLocationOnScreen(int*);
    void getLocationInWindow(int*);
    bool startNestedScroll(int axes);
    void stopNestedScroll();
    void setNestedScrollingEnabled(bool benabled);
    bool isNestedScrollingEnabled()const;
    bool hasNestedScrollingParent()const;
    virtual bool dispatchNestedScroll(int dxConsumed, int dyConsumed,
            int dxUnconsumed, int dyUnconsumed,int* offsetInWindow);
    virtual bool dispatchNestedPreScroll(int dx, int dy,int* consumed,int* offsetInWindow);
    virtual bool dispatchNestedFling(float velocityX, float velocityY, bool consumed);
    virtual bool dispatchNestedPreFling(float velocityX, float velocityY);
    int  getRawTextDirection()const;
    void setTextDirection(int textDirection);
    int  getTextDirection()const;
    bool canResolveTextAlignment()const;
    virtual void resetResolvedTextAlignment();
    bool isTextAlignmentInherited()const;
    bool isTextAlignmentResolved()const;
    virtual bool resolveTextAlignment();
    int  getRawTextAlignment()const;
    void setTextAlignment(int textAlignment);
    int  getTextAlignment()const;

    //Pointer
    virtual bool hasPointerCapture()const;
    void requestPointerCapture();
    void releasePointerCapture();
    virtual void onPointerCaptureChange(bool hasCapture);
    virtual void dispatchPointerCaptureChanged(bool hasCapture);
    virtual bool onCapturedPointerEvent(MotionEvent& event);
    void setOnCapturedPointerListener(const OnCapturedPointerListener& l);
    virtual PointerIcon* onResolvePointerIcon(MotionEvent& event, int pointerIndex);
    void setPointerIcon(PointerIcon* pointerIcon);
    PointerIcon*getPointerIcon();
    int getImportantForAutofill()const;
    void setImportantForAutofill(int mode);
    bool isImportantForAutofill()const;
    bool canNotifyAutofillEnterExitEvent();

    // Attribute
    virtual void clearFlag(int flag);
    bool isAccessibilityFocused()const;
    void notifyEnterOrExitForAutoFillIfNeeded(bool enter);
    void setAccessibilityPaneTitle(const std::string& accessibilityPaneTitle);
    std::string getAccessibilityPaneTitle() const;
    virtual std::string getAccessibilityClassName() const;
    virtual void sendAccessibilityEvent(int eventType);
    virtual void sendAccessibilityEventInternal(int eventType);
    virtual void sendAccessibilityEventUnchecked(AccessibilityEvent& event);
    virtual void sendAccessibilityEventUncheckedInternal(AccessibilityEvent& event);
    virtual bool dispatchPopulateAccessibilityEvent(AccessibilityEvent& event);
    virtual bool dispatchPopulateAccessibilityEventInternal(AccessibilityEvent& event);
    virtual void onPopulateAccessibilityEvent(AccessibilityEvent& event);
    virtual void onPopulateAccessibilityEventInternal(AccessibilityEvent& event);
    virtual void onInitializeAccessibilityEvent(AccessibilityEvent& event);
    virtual void onInitializeAccessibilityEventInternal(AccessibilityEvent& event);
    virtual AccessibilityNodeInfo* createAccessibilityNodeInfo();
    AccessibilityNodeInfo* createAccessibilityNodeInfoInternal();
    virtual void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo& info);
    virtual void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info);
    void addExtraDataToAccessibilityNodeInfo(AccessibilityNodeInfo& info,const std::string& extraDataKey,Bundle* arguments);
    bool isVisibleToUserForAutofill(int virtualId)const;
    bool isVisibleToUser();
    bool requestAccessibilityFocus();
    void clearAccessibilityFocus();
    void clearAccessibilityFocusNoCallbacks(int action);
    bool isAccessibilityFocusedViewOrHost();
    virtual bool isFocused()const;
    virtual bool isInEditMode()const;
    bool isFocusedByDefault()const;
    void setFocusedByDefault(bool isFocusedByDefault);
    // Enable & Visible
    virtual void setVisibility(int visable);
    virtual int getVisibility() const;
    bool isAggregatedVisible()const;
    int  getWindowVisibility()const;
    void getWindowVisibleDisplayFrame(Rect& outRect);
    void getWindowDisplayFrame(Rect& outRect);
    virtual void dispatchConfigurationChanged(Configuration& newConfig);
    bool isShown()const;
    virtual WindowInsets onApplyWindowInsets(const WindowInsets& insets);
    void setOnApplyWindowInsetsListener(const OnApplyWindowInsetsListener& listener);
    WindowInsets dispatchApplyWindowInsets(const WindowInsets& insets);
    WindowInsets computeSystemWindowInsets(const WindowInsets& in, Rect& outLocalInsets)const;
    void setFitsSystemWindows(bool fitSystemWindows);
    bool getFitsSystemWindows()const;
    bool fitsSystemWindows();
    void requestFitSystemWindows();
    void requestApplyInsets();
    void makeOptionalFitsSystemWindows();
    virtual void setEnabled(bool enable);
    virtual bool isEnabled() const;
    uint64_t getUniqueDrawingId() const;
    void setSaveEnabled(bool enabled);
    bool isSaveEnabled() const;
    // @Deprecated upstream (android-36 View.java:12315-12355) — quality bits
    // still ride the flag word even though the cache system is stubbed.
    void setDrawingCacheQuality(int quality);
    int getDrawingCacheQuality() const;
    virtual void setSelected(bool);
    bool isSelected()const;
    bool fitSystemWindowsInt(Rect& insets);
    void setPressed(bool);
    bool isPressed()const;
    void setActivated(bool activated);
    bool isActivated()const;
    bool isHovered()const;
    void setHovered(bool hovered);
    bool isAutofilled()const;
    void setAutofilled(bool);
    //void setAutofillId(AutoillId);
    int getAutofillType()const;

    bool isClickable()const;
    void setClickable(bool clickable);
    bool isLongClickable()const;
    void setLongClickable(bool longClickable);
    bool isContextClickable()const;
    void setContextClickable(bool contextClickable);
    bool getContextClickable() const;
    // AOSP requireViewById (API 26): findViewById that throws when missing.
    View* requireViewById(int id);
    void setAllowClickWhenDisabled(bool clickableWhenDisabled);
    bool isAllowedClickWhenDisabled()const;

    bool isInScrollingContainer()const;
    virtual bool isInTouchMode()const;
    bool isFocusable()const;
    void setFocusable(bool);
    int  getFocusable()const;
    void notifyGlobalFocusCleared(View* oldFocus);
    bool rootViewRequestFocus();
    virtual void unFocus(View*);
    virtual bool hasFocus()const;
    virtual bool restoreFocusInCluster(int direction);
    virtual bool restoreFocusNotInCluster();
    virtual bool restoreDefaultFocus();
    bool requestRectangleOnScreen(Rect& rectangle, bool immediate=false);
    /* android-37.1 View.java:5974-5993 — the rectangle-request sources. */
    static constexpr int RECTANGLE_ON_SCREEN_REQUEST_SOURCE_UNDEFINED  = 0x00000000;
    static constexpr int RECTANGLE_ON_SCREEN_REQUEST_SOURCE_SCROLL_ONLY = 0x00000001;
    static constexpr int RECTANGLE_ON_SCREEN_REQUEST_SOURCE_TEXT_CURSOR  = 0x00000002;
    static constexpr int RECTANGLE_ON_SCREEN_REQUEST_SOURCE_INPUT_FOCUS  = 0x00000003;
    /* The source-bearing walk (View.java:8714-8738): every ancestor's 4-arg
     * requestChildRectangleOnScreen sees the source. */
    virtual bool requestRectangleOnScreen(Rect& rectangle, bool immediate, int source);
    /* aconfig FLAG_REQUEST_RECTANGLE_WITH_SOURCE fold (default off, the
     * 37.1 ship state) — gates the onFocusChanged INPUT_FOCUS arm; the
     * flag-on CTS flavor flips it out-of-band. */
    static bool sRequestRectangleWithSource;
    virtual void clearFocus();
    virtual View*findFocus();
    bool requestFocus(int direction=FOCUS_DOWN);
    bool requestFocusFromTouch();
    int getImportantForAccessibility()const;
    void setImportantForAccessibility(int mode);
    bool isImportantForAccessibility();
    ViewGroup* getParentForAccessibility();
    View*getSelfOrParentImportantForA11y();
    virtual void addChildrenForAccessibility(std::vector<View*>& outChildren);
    bool includeForAccessibility();
    void setAccessibilityLiveRegion(int mode);
    int  getAccessibilityLiveRegion() const;
    virtual bool requestFocus(int direction,Rect* previouslyFocusedRect);
    bool hasFocusable()const{ return hasFocusable(true, false); }
    virtual bool hasFocusable(bool allowAutoFocus, bool dispatchExplicit)const;
    bool hasExplicitFocusable()const;
    virtual View*keyboardNavigationClusterSearch(View* currentCluster,int direction);
    // Parent and children views
    virtual ViewGroup*getParent()const;
    Handler* getHandler() const;
    ViewTreeObserver* getViewTreeObserver();
    ViewGroup* getRootView()const;
    bool toGlobalMotionEvent(MotionEvent& ev);
    bool toLocalMotionEvent(MotionEvent& ev);
    void transformMatrixToGlobal(Matrix& matrix);
    void transformMatrixToLocal(Matrix& matrix);
    void bringToFront();

    virtual View* findViewById(int id);
    virtual View* findViewWithTag(void*);
    virtual View* findViewTraversal(int);
    virtual void findNamedViews(std::unordered_map<std::string, View*>& namedElements)const;
    virtual View* findViewByAccessibilityId(int accessibilityId);
    virtual View* findViewByAccessibilityIdTraversal(int accessibilityId);
    virtual View* findViewByPredicateTraversal(const Predicate<View*>&predicate,View* childToSkip);
    virtual View* findViewWithTagTraversal(void* tag);
    View* findViewByPredicate(const Predicate<View*>&predicate);
    View* findViewByPredicateInsideOut(View*start,const Predicate<View*>&predicate);

    virtual View*focusSearch(int direction)const;
    View*findUserSetNextFocus(View*root,int direction)const;
    View*findUserSetNextKeyboardNavigationCluster(View*root,int direction)const;
    View*findKeyboardNavigationCluster()const;
    virtual void addTouchables(std::vector<View*>& views) const;
    std::vector<View*> getTouchables() const;
    virtual void addFocusables(std::vector<View*>& views,int direction);
    virtual void addFocusables(std::vector<View*>& views,int direction,int focusableMode);

    std::vector<View*>getFocusables(int direction);
    void setKeyboardNavigationCluster(bool);
    bool isKeyboardNavigationCluster()const;
    virtual void addKeyboardNavigationClusters(std::vector<View*>&views,int drection);
    virtual bool dispatchTouchEvent(MotionEvent& event);
    virtual bool dispatchGenericMotionEvent(MotionEvent& event);
    virtual bool dispatchPointerEvent(MotionEvent& event);

    KeyEvent::DispatcherState* getKeyDispatcherState()const;
    virtual bool dispatchKeyEvent(KeyEvent&event);
    /* AOSP View.dispatchKeyEventPreIme (View.java:16518): the ViewRootImpl
       ViewPreImeInputStage hands the key to the focused path BEFORE normal
       dispatch (AutoCompleteTextView's BACK/ESCAPE dropdown dismissal rides
       onKeyPreIme). */
    virtual bool dispatchKeyEventPreIme(KeyEvent& event);
    virtual bool dispatchKeyShortcutEvent(KeyEvent&);
    virtual View* dispatchUnhandledKeyEvent(KeyEvent& evt);
    virtual bool dispatchUnhandledMove(View* focused,int direction);
    virtual bool onKeyPreIme(int keyCode, KeyEvent& event);
    virtual bool onKeyShortcut(int keyCode, KeyEvent& event);
    bool onKeyUp(int keycode,KeyEvent& evt)override;
    bool onKeyDown(int keycode,KeyEvent& evt)override;
    bool onKeyLongPress(int keyCode, KeyEvent& event)override;
    bool onKeyMultiple(int keyCode, int count, KeyEvent& event)override;
    virtual bool onCheckIsTextEditor() const;
    virtual bool onUnhandledKeyEvent(KeyEvent& event);
    virtual bool hasUnhandledKeyListener()const;
    void addOnUnhandledKeyEventListener(const OnUnhandledKeyEventListener& listener);
    void removeOnUnhandledKeyEventListener(const OnUnhandledKeyEventListener& listener);
    void setFrameContentVelocity(float pixelsPerSecond);
    float getFrameContentVelocity()const;
    /* android-36 View.java:5837-5845 (@FlaggedApi FLAG_TOOLKIT_SET_FRAME_RATE_
     * READ_ONLY). Gate: the static aconfig fold above (flag-off CTS flavor
     * flips it). ViewGroup overrides setRequestedFrameRate to clear the
     * propagation flag (ViewGroup.java:9535). */
    static constexpr float REQUESTED_FRAME_RATE_CATEGORY_DEFAULT =
            std::numeric_limits<float>::quiet_NaN();
    static constexpr float REQUESTED_FRAME_RATE_CATEGORY_NO_PREFERENCE = -1;
    static constexpr float REQUESTED_FRAME_RATE_CATEGORY_LOW = -2;
    static constexpr float REQUESTED_FRAME_RATE_CATEGORY_NORMAL = -3;
    static constexpr float REQUESTED_FRAME_RATE_CATEGORY_HIGH = -4;
    virtual void setRequestedFrameRate(float frameRate);
    float getRequestedFrameRate() const;
    /* android-36 aconfig Flags.enableArrowIconOnHoverWhenClickable() — the
     * arrow-vs-hand hover semantics of Button/ImageButton/Spinner/TabWidget.
     * Folded to a public static defaulting flag-on (aconfig default); the
     * flag-off CTS flavors flip it out-of-band, as their runners do. */
    static bool sEnableArrowIconOnHoverWhenClickable;

    virtual void createContextMenu(ContextMenu& menu);
    virtual void createContextMenu(ContextMenu* menu);
    virtual int  commitText(const std::wstring&);
    virtual void dispatchDisplayHint(/*Visibility*/int hint);
    virtual void dispatchWindowVisibilityChanged(int visibility);
    virtual void onWindowVisibilityChanged(int);
    virtual void onVisibilityAggregated(bool isVisible);
    virtual bool onInterceptTouchEvent(MotionEvent& evt);
    virtual bool onTouchEvent(MotionEvent& evt);
    virtual bool onHoverEvent(MotionEvent& evt);
    virtual bool onTrackballEvent(MotionEvent& event);
    virtual bool onGenericMotionEvent(MotionEvent& event);
    virtual void onHoverChanged(bool hovered);
	
    void postOnAnimation(const Runnable& action);
    void postOnAnimationDelayed(const Runnable& action, long delayMillis);
    bool post(const Runnable& what);
    virtual bool postDelayed(const Runnable& what,long delay=0);
    virtual bool removeCallbacks(const Runnable& what);

    virtual int getBaseline();
    static bool isLayoutModeOptical(View*);
    virtual bool resolveRtlPropertiesIfNeeded();
    virtual void resetRtlProperties();
    
    virtual void dispatchScreenStateChanged(int screenState);
    virtual void onScreenStateChanged(int screenState);
    virtual void dispatchMovedToDisplay(Display& display, Configuration& config);
    virtual void onMovedToDisplay(int displayId, Configuration& config);

    virtual void resetResolvedTextDirection();
    virtual void resetResolvedLayoutDirection();
    virtual void resetResolvedPaddingInternal();
    virtual void resetResolvedPadding();
    const Display* getDisplay()const;
    void measure(int widthMeasureSpec, int heightMeasureSpec);
    int  getMeasuredWidth()const;
    int  getMeasuredWidthAndState()const;
    int  getMeasuredHeight()const;
    int  getMeasuredState()const;
    int  getMeasuredHeightAndState()const;

    Matrix& getMatrix();
    Matrix& getInverseMatrix();
    bool hasIdentityMatrix()const;
    void setAnimationMatrix(const Cairo::Matrix* matrix);
    bool hasAnimationMatrix() const;
    const Cairo::Matrix& getAnimationMatrix() const;

    void setX(float);
    void setY(float);
    void setZ(float);
    float getX()const;//x pos to screen
    float getY()const;//y pos to screen
    float getZ()const;
    virtual float getElevation()const;
    virtual void setElevation(float elevation);
    float getTranslationX()const;
    float getTranslationY()const;
    float getTranslationZ()const;
    virtual void setTranslationX(float x);
    virtual void setTranslationY(float y);
    virtual void setTranslationZ(float z);

    float getScaleX()const;
    virtual void  setScaleX(float);
    float getScaleY()const;
    virtual void  setScaleY(float);
    float getPivotX()const;
    virtual void  setPivotX(float);
    float getPivotY()const;
    virtual void  setPivotY(float);
    bool  isPivotSet()const;
    void  resetPivot();
    float getAlpha()const;
    virtual void setAlpha(float);
    bool setAlphaNoInvalidation(float);
    float getTransitionAlpha()const;
    void setTransitionAlpha(float);
    const std::string& getTransitionName()const;
    void setTransitionName(const std::string&);
    // Whether this view may have overlapping content needing an offscreen layer
    // when alpha-animated. Default true per android-36 View.hasOverlappingRendering
    // (widget subclasses refine it). With cairo software 2D there is no GPU layer,
    // so consumers of a true value (e.g. Fade's temporary setLayerType(HARDWARE))
    // degrade to per-frame cache invalidation instead of an offscreen layer.
    virtual bool hasOverlappingRendering()const{return true;}
    // Effective value used internally: the forced value when
    // forceHasOverlappingRendering() was called, hasOverlappingRendering() otherwise.
    bool getHasOverlappingRendering()const;
    void forceHasOverlappingRendering(bool hasOverlappingRendering);
    // Stable per-window handle used by TransitionManager to group running
    // transitions. Single-process: a window-level pointer suffices (no real WindowId type).
    void* getWindowId()const;

    float getRotation()const;
    virtual void  setRotation(float rotation);
    float getRotationX()const;
    virtual void  setRotationX(float);
    float getRotationY()const;
    virtual void  setRotationY(float);
    StateListAnimator* getStateListAnimator()const;
    void setStateListAnimator(StateListAnimator*);
    bool getClipToOutline()const;
    void setClipToOutline(bool clip2Outline);
    /* android-36 View.java:20437-20481 — outline shadow colors. The
     * RenderNode storage folds onto two View fields (no RenderNode port);
     * BLACK defaults per the doc ("or black if nothing was set"). */
    void setOutlineSpotShadowColor(int color);
    int getOutlineSpotShadowColor() const;
    void setOutlineAmbientShadowColor(int color);
    int getOutlineAmbientShadowColor() const;
    void setOutlineProvider(ViewOutlineProvider provider);
    ViewOutlineProvider getOutlineProvider()const;
    void invalidateOutline();
    ViewPropertyAnimator& animate();
    LayoutParams*getLayoutParams()const;
    int getRawLayoutDirection()const;
    bool isLayoutDirectionInherited()const;
    void setLayoutParams(LayoutParams*lp);
    virtual ViewOverlay*getOverlay();
    /** The existing overlay, or null — unlike getOverlay() this never creates
     *  one. Teardown-time animator sweeps must not allocate (and the host may
     *  already be mid-destruction). */
    ViewOverlay*peekOverlay()const{ return mOverlay; }
    /** Liveness handle: the shared bool flips false at the TOP of ~View.
     *  Animation/transition end-listeners hold a weak_ptr and no-op when the
     *  target view is gone — the no-GC counterpart of the animator target
     *  reference keeping the view reachable in Java. */
    std::weak_ptr<bool> getAliveFlag() {
        if (!mAliveFlag) mAliveFlag = std::make_shared<bool>(true);
        return mAliveFlag;
    }
    /* AOSP View.java (36:5672, greylisted @UnsupportedAppUsage): public field,
     * read cross-instance by ListView.drawChild (ListView.java:3612). */
    bool mCachingFailed;
    virtual bool isLayoutRequested()const;
    virtual bool isInLayout()const;
    bool isLayoutValid()const;
    bool hasRtlSupport()const;
    bool isRtlCompatibilityMode()const;
    bool isTextDirectionInherited()const;
    bool isTextDirectionResolved()const;
    virtual bool resolveTextDirection();
    virtual void requestLayout();
    void forceLayout();
    // AOSP public static size resolution helpers.
    static int resolveSize(int size, int measureSpec);
    static int resolveSizeAndState(int size, int measureSpec, int childMeasuredState);
    static int getDefaultSize(int size, int measureSpec);
    virtual void resolveLayoutParams();
    virtual void layout(int l, int t, int w, int h);
public:
    static const FloatProperty*const ALPHA;
    static const FloatProperty*const TRANSLATION_X;
    static const FloatProperty*const TRANSLATION_Y;
    static const FloatProperty*const TRANSLATION_Z;
    static const FloatProperty*const X;
    static const FloatProperty*const Y;
    static const FloatProperty*const Z;
    static const FloatProperty*const ROTATION;
    static const FloatProperty*const ROTATION_X;
    static const FloatProperty*const ROTATION_Y;
    static const FloatProperty*const SCALE_X;
    static const FloatProperty*const SCALE_Y;
    static const FloatProperty*const TRANSITION_ALPHA;

    /* By-name property lookup, keyed on the TARGET's runtime class — the
     * no-reflection stand-in for AOSP's per-Class reflection resolution
     * (PVH.java:102; ObjectAnimator::initAnimation → setupSetter(target)).
     * The base queries View's own registry; subclasses owning extra
     * properties (TextView/ViewGroup/...) override, probe their registry,
     * then fall back to View::ofProperty — the derived-first inheritance
     * walk of Class.getMethod. A name the target's class chain does not
     * declare returns null (AOSP: "not found on target class"). */
    virtual const Property* ofProperty(const std::string& propertyName) const;
    /* App-facing registrar: REGISTER_APP_PROPERTY's compile-time twin of the
     * old runtime reigsterProperty — custom properties join the View base
     * registry, so every View-family target resolves them (CDROID extension:
     * AOSP apps pass typed Property objects instead). Returns false on a
     * name collision. */
    static bool registerPropertyForName(const std::string& key,
            const std::function<Property*()>& factory);
};

class Handler;  // core/handler.h (AttachInfo.mHandler)
class CDROID_PUBLIC_API View::AttachInfo{
public:
    class InvalidateInfo{
    public:
        View* target;
        nsecs_t time;
        Rect rect;
        static InvalidateInfo*obtain();
        InvalidateInfo();
        void recycle();
    };
    Display*mDisplay;
    ViewGroup*mRootView;
    float mApplicationScale;
    int mWindowLeft;
    int mWindowTop;
    int mAccessibilityWindowId = AccessibilityWindowInfo::UNDEFINED_WINDOW_ID;   // AOSP NSDMI (View.java:32372)
    int mAccessibilityFetchFlags;
    int mSystemUiVisibility = 0;
    int mDisabledSystemUiVisibility = 0;   // Java int default (View.java:32242 has no initializer)
    int mGlobalSystemUiVisibility;
    int mDisplayState;
    int mWindowVisibility;
    int64_t mDrawingTime;
    Drawable*mAccessibilityFocusDrawable;
    Rect mOverscanInsets;
    Rect mContentInsets;
    Rect mVisibleInsets;
    Rect mStableInsets;
    Rect mOutsets;
    KeyEvent::DispatcherState mKeyDispatchState;
    bool mHardwareAccelerated;
    bool mOverscanRequested;
    bool mAlwaysConsumeNavBar;
    bool mAlwaysConsumeSystemBars;
    bool mHasWindowFocus;
    bool mScalingRequired;
    bool mUse32BitDrawingCache;
    bool mViewVisibilityChanged;
    bool mViewScrollChanged;
    bool mHandlingPointerEvent;
    bool mIgnoreDirtyState;
    bool mInTouchMode;
    bool mUnbufferedDispatchRequested;
    bool mRecomputeGlobalAttributes;
    bool mKeepScreenOn;
    bool mHasSystemUiListeners;
    bool mDebugLayout;
    bool mNextFocusLooped;
    bool mViewVelocityApi;
    Handler*mHandler;   // 主 looper 的 Handler: View::post/postDelayed 走它 (MQ), 使阻塞主循环 next() 能计时
    std::function<void(int)>mPlaySoundEffect;
    std::function<bool(int,bool)>mPerformHapticFeedback;
    Cairo::RefPtr<Canvas> mCanvas;
    Drawable*mAutofilledDrawable;
    void*mDragToken;
    Cairo::RefPtr<Cairo::ImageSurface>mDragSurface;
    View* mTooltipHost;
    View* mViewRequestingLayout;
    ViewTreeObserver* mTreeObserver;
    std::vector<View*> mScrollContainers;
    AttachInfo(Context*ctx);
    ~AttachInfo();
};

class CDROID_PUBLIC_API View::TransformationInfo{
public:
    Matrix mMatrix;
    Matrix mInverseMatrix;
    float mAlpha = 1.f;
    float mTransitionAlpha = 1.f;
    TransformationInfo();
};

class CDROID_PUBLIC_API View::TintInfo{
public:
    RefPtr<ColorStateList>mTintList;
    int mBlendMode = -1;   // -1 == null; read chain (View.java:26699+) not ported
    int mTintMode;
    bool mHasTintMode;
    bool mHasTintList;
    TintInfo();
    ~TintInfo();
};
class CDROID_PUBLIC_API View::ForegroundInfo {
public:
    Drawable* mDrawable;
    TintInfo* mTintInfo;
    int mGravity;
    bool mInsidePadding;
    bool mBoundsChanged;
    Rect mSelfBounds;
    Rect mOverlayBounds;
public:
    ForegroundInfo();
    ~ForegroundInfo();
};

class CDROID_PUBLIC_API View::ListenerInfo{
public:
    bool mPreferKeepClear;
    std::vector<Rect> mSystemGestureExclusionRects;
    std::vector<Rect> mKeepClearRects;
    std::vector<Rect> mUnrestrictedKeepClearRects;
    View::OnFocusChangeListener mOnFocusChangeListener;
    std::vector<View::OnLayoutChangeListener> mOnLayoutChangeListeners;
    std::vector<View::OnAttachStateChangeListener> mOnAttachStateChangeListeners;
    View::OnScrollChangeListener mOnScrollChangeListener;
    View::OnClickListener mOnClickListener;
    View::OnLongClickListener mOnLongClickListener;
    View::OnContextClickListener mOnContextClickListener;
    OnCreateContextMenuListener mOnCreateContextMenuListener;
    View::OnKeyListener mOnKeyListener;
    View::OnTouchListener mOnTouchListener;
    View::OnHoverListener mOnHoverListener;
    View::OnCapturedPointerListener mOnCapturedPointerListener;
    View::OnGenericMotionListener mOnGenericMotionListener;
    std::vector<View::OnUnhandledKeyEventListener> mUnhandledKeyListeners;
    View::OnDragListener mOnDragListener;
    OnSystemUiVisibilityChangeListener mOnSystemUiVisibilityChangeListener;
    OnApplyWindowInsetsListener mOnApplyWindowInsetsListener;
};

class CDROID_PUBLIC_API View::ViewRunnable{
protected:
    friend View;
    View*mView;
    Runnable mRunnable;
public:
    ViewRunnable(View*v);
    virtual ~ViewRunnable()=default;
    virtual void run();
    void post();
    void postDelayed(long);
    void removeCallbacks();
    void postOnAnimation();
    void postOnAnimationDelayed(long);
};

class CDROID_PUBLIC_API View::CheckForTap:public View::ViewRunnable{
protected:
    float mX,mY;
public:
    CheckForTap(View*v);
    void setAnchor(float,float);
    void run()override;
    void postDelayed(long);
    void removeCallbacks();
};

class CDROID_PUBLIC_API View::CheckForLongPress:public CheckForTap{
private:
    int mOriginalWindowAttachCount;
    bool mOriginalPressedState;
public:
    CheckForLongPress(View*v);
    void run()override;
    void rememberWindowAttachCount();
    void rememberPressedState();
};

class CDROID_PUBLIC_API View::SendViewScrolledAccessibilityEvent{
private:
    friend View;
    View*mView;
    Runnable mRunnable;
    void reset();
public:
    int mDeltaX;
    int mDeltaY;
    bool mIsPending;
    SendViewScrolledAccessibilityEvent(View*v);
    void post(int dx, int dy);
    void run();
};

class CDROID_PUBLIC_API View::TooltipInfo{
public:
    ~TooltipInfo();   // frees the popup (AOSP GC)
    std::string mTooltipText;
    int mAnchorX,mAnchorY;
    TooltipPopup* mTooltipPopup = nullptr;   // AOSP :5224 (was void* while the class was unported)
    bool mTooltipFromLongClick;
    Runnable mShowTooltipRunnable;
    Runnable mHideTooltipRunnable;
    int mHoverSlop;
public:
    bool updateAnchorPos(MotionEvent&event);
    void clearAnchorPos();
};

class CDROID_PUBLIC_API View::ScrollabilityCache:public Runnable{
private:
    static constexpr float OPAQUE[] = { 255 };
    static constexpr float TRANSPARENT[] = { 0.0f };
public:
    static constexpr int OFF =0;
    static constexpr int ON  =1;
    static constexpr int FADING=2;

    static constexpr int NOT_DRAGGING = 0;
    static constexpr int DRAGGING_VERTICAL_SCROLL_BAR = 1;
    static constexpr int DRAGGING_HORIZONTAL_SCROLL_BAR = 2;

    bool fadeScrollBars;
    int fadingEdgeLength;
    int scrollBarDefaultDelayBeforeFade;
    int scrollBarFadeDuration;

    int scrollBarSize;
    int scrollBarMinTouchTarget;

    ScrollBarDrawable*scrollBar;
    View* host;
    Runnable mRunner;
    int64_t fadeStartTime;
    int state;
    int mLastColor;
    Rect mScrollBarBounds;
    Rect mScrollBarTouchBounds;

    int mScrollBarDraggingState = NOT_DRAGGING;
    int mScrollBarDraggingPos;
    Cairo::RefPtr<Cairo::LinearGradient> shader;
public:
    ScrollabilityCache(ViewConfiguration&configuration,View*host);
    virtual ~ScrollabilityCache();
    void run();
};

class CDROID_PUBLIC_API View::MeasureSpec{
public:
    enum{
        MODE_SHIFT = 30,
        MODE_MASK  = 3 << MODE_SHIFT,
        UNSPECIFIED= 0,
        EXACTLY = 1 << MODE_SHIFT,
        AT_MOST = 2 << MODE_SHIFT
    };
public:
    static int makeMeasureSpec(int size,int mode);
    static int makeSafeMeasureSpec(int size, int mode);
    static int getMode(int measureSpec);
    static int getSize(int measureSpec);
    static int adjust(int measureSpec, int delta);
    static const std::string toString(int measureSpec) ;
};
using MeasureSpec= View::MeasureSpec;

class CDROID_PUBLIC_API View::BaseSavedState:public AbsSavedState {
public:
    static constexpr int START_ACTIVITY_REQUESTED_WHO_SAVED = 0b1;
    static constexpr int IS_AUTOFILLED = 0b10;
    static constexpr int AUTOFILL_ID = 0b100;
public:
    // Flags that describe what data in this state is valid
    int mSavedData;
    std::string* mStartActivityRequestWhoSaved = nullptr;
    ~BaseSavedState() override { delete mStartActivityRequestWhoSaved; }
    // Owned pointer: default copies would double-delete — copying a
    // BaseSavedState is meaningless (identity is the Parcelable itself).
    BaseSavedState(const BaseSavedState&) = delete;
    BaseSavedState& operator=(const BaseSavedState&) = delete;
    bool mIsAutofilled;
    bool mHideHighlight;
    int mAutofillViewId;
public:
    BaseSavedState(Parcel& source);
    BaseSavedState(Parcelable* superState);
    BaseSavedState(Parcel* source);
    template<typename LoaderT>
    BaseSavedState(Parcel* source, LoaderT* /*loader*/) : BaseSavedState(source) {}
    void writeToParcel(Parcel& out, int flags)override;
};

class CDROID_PUBLIC_API View::AccessibilityDelegate {
public:
    virtual void sendAccessibilityEvent(View& host, int eventType);

    virtual bool performAccessibilityAction(View& host, int action,Bundle* args);

    virtual void sendAccessibilityEventUnchecked(View& host,AccessibilityEvent& event);

    virtual bool dispatchPopulateAccessibilityEvent(View& host,AccessibilityEvent& event);

    virtual void onPopulateAccessibilityEvent(View& host,AccessibilityEvent& event);

    virtual void onInitializeAccessibilityEvent(View& host,AccessibilityEvent& event);

    virtual void onInitializeAccessibilityNodeInfo(View& host,AccessibilityNodeInfo& info);

    virtual void addExtraDataToAccessibilityNodeInfo(View& host,AccessibilityNodeInfo& info,
            const std::string& extraDataKey,Bundle* arguments);

    virtual bool onRequestSendAccessibilityEvent(ViewGroup& host, View& child,AccessibilityEvent& event);

    virtual AccessibilityNodeProvider* getAccessibilityNodeProvider(View& host);
    virtual AccessibilityNodeInfo* createAccessibilityNodeInfo(View& host);
};

class CDROID_PUBLIC_API View::DragShadowBuilder {
private:
    View* mView;
public:
    DragShadowBuilder();
    DragShadowBuilder(View* view);
    virtual ~DragShadowBuilder()=default;
    View* getView()const;
    virtual void onProvideShadowMetrics(Point& outShadowSize, Point& outShadowTouchPoint);
    virtual void onDrawShadow(Canvas& canvas);
};
}//endof namespace cdroid

#endif
