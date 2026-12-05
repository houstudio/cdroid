#ifndef __ACCESSBILITY_NODEINFO_H__
#define __ACCESSBILITY_NODEINFO_H__
#include <core/cdroidefs.h>
#include <string>
#include <vector>
#include <set>
#include <climits>
#include <core/rect.h>
#include <core/parcel.h>
#include <core/parcelable.h>
#include <view/accessibility/accessibilitynodeprovider.h>
#include <view/accessibility/accessibilitywindowinfo.h>
namespace cdroid{
class View;
class AccessibilityViewCommand;
class AccessibilityWindowInfo;
class CDROID_PUBLIC_API AccessibilityNodeInfo{// implements Parcelable {
private:
    static constexpr bool Debug = false;
public:
    class RangeInfo;
    class CollectionInfo;
    class CollectionItemInfo;
    class AccessibilityAction;
public:
    static constexpr int VIRTUAL_DESCENDANT_ID_SHIFT = 32;
    static constexpr int UNDEFINED_CONNECTION_ID = -1;

    static constexpr int UNDEFINED_SELECTION_INDEX = -1;

    static constexpr int UNDEFINED_ITEM_ID = INT_MAX;

    static constexpr int ROOT_ITEM_ID = INT_MAX - 1;

    static constexpr int64_t UNDEFINED_NODE_ID = (int64_t(UNDEFINED_ITEM_ID)<<VIRTUAL_DESCENDANT_ID_SHIFT)|UNDEFINED_ITEM_ID;//makeNodeId(UNDEFINED_ITEM_ID, UNDEFINED_ITEM_ID);

    static constexpr int64_t ROOT_NODE_ID = (int64_t(ROOT_ITEM_ID)<<VIRTUAL_DESCENDANT_ID_SHIFT)|AccessibilityNodeProvider::HOST_VIEW_ID;//makeNodeId(ROOT_ITEM_ID,AccessibilityNodeProvider::HOST_VIEW_ID);

    static constexpr int FLAG_PREFETCH_PREDECESSORS = 0x00000001;

    static constexpr int FLAG_PREFETCH_SIBLINGS = 0x00000002;

    static constexpr int FLAG_PREFETCH_DESCENDANTS = 0x00000004;

    static constexpr int FLAG_INCLUDE_NOT_IMPORTANT_VIEWS = 0x00000008;

    static constexpr int FLAG_REPORT_VIEW_IDS = 0x00000010;

    static constexpr int ACTION_FOCUS =  0x00000001;

    static constexpr int ACTION_CLEAR_FOCUS = 0x00000002;

    static constexpr int ACTION_SELECT = 0x00000004;

    static constexpr int ACTION_CLEAR_SELECTION = 0x00000008;

    static constexpr int ACTION_CLICK = 0x00000010;

    static constexpr int ACTION_LONG_CLICK = 0x00000020;

    static constexpr int ACTION_ACCESSIBILITY_FOCUS = 0x00000040;

    static constexpr int ACTION_CLEAR_ACCESSIBILITY_FOCUS = 0x00000080;

    static constexpr int ACTION_NEXT_AT_MOVEMENT_GRANULARITY = 0x00000100;

    static constexpr int ACTION_PREVIOUS_AT_MOVEMENT_GRANULARITY = 0x00000200;

    static constexpr int ACTION_NEXT_HTML_ELEMENT = 0x00000400;

    static constexpr int ACTION_PREVIOUS_HTML_ELEMENT = 0x00000800;

    static constexpr int ACTION_SCROLL_FORWARD = 0x00001000;

    static constexpr int ACTION_SCROLL_BACKWARD = 0x00002000;

    static constexpr int ACTION_COPY = 0x00004000;

    static constexpr int ACTION_PASTE = 0x00008000;

    static constexpr int ACTION_CUT = 0x00010000;

    static constexpr int ACTION_SET_SELECTION = 0x00020000;

    static constexpr int ACTION_EXPAND = 0x00040000;

    static constexpr int ACTION_COLLAPSE = 0x00080000;

    static constexpr int ACTION_DISMISS = 0x00100000;

    static constexpr int ACTION_SET_TEXT = 0x00200000;

    static constexpr int LAST_LEGACY_STANDARD_ACTION = ACTION_SET_TEXT;

     static constexpr int ACTION_TYPE_MASK = 0xFF000000;

    static constexpr const char* ACTION_ARGUMENT_MOVEMENT_GRANULARITY_INT ="ACTION_ARGUMENT_MOVEMENT_GRANULARITY_INT";

    static constexpr const char* ACTION_ARGUMENT_HTML_ELEMENT_STRING = "ACTION_ARGUMENT_HTML_ELEMENT_STRING";

    static constexpr const char* ACTION_ARGUMENT_EXTEND_SELECTION_BOOLEAN = "ACTION_ARGUMENT_EXTEND_SELECTION_BOOLEAN";

    static constexpr const char* ACTION_ARGUMENT_SELECTION_START_INT = "ACTION_ARGUMENT_SELECTION_START_INT";

    static constexpr const char* ACTION_ARGUMENT_SELECTION_END_INT = "ACTION_ARGUMENT_SELECTION_END_INT";

    static constexpr const char* ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE = "ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE";

    static constexpr const char* ACTION_ARGUMENT_ROW_INT = "android.view.accessibility.action.ARGUMENT_ROW_INT";

    static constexpr const char* ACTION_ARGUMENT_COLUMN_INT = "android.view.accessibility.action.ARGUMENT_COLUMN_INT";

    static constexpr const char* ACTION_ARGUMENT_PROGRESS_VALUE = "android.view.accessibility.action.ARGUMENT_PROGRESS_VALUE";

    static constexpr const char* ACTION_ARGUMENT_MOVE_WINDOW_X = "ACTION_ARGUMENT_MOVE_WINDOW_X";

    static constexpr const char* ACTION_ARGUMENT_MOVE_WINDOW_Y = "ACTION_ARGUMENT_MOVE_WINDOW_Y";

    static constexpr const char* ACTION_ARGUMENT_SCROLL_AMOUNT_FLOAT =
            "android.view.accessibility.action.ARGUMENT_SCROLL_AMOUNT_FLOAT";

    static constexpr const char* ACTION_ARGUMENT_ACCESSIBLE_CLICKABLE_SPAN = "android.view.accessibility.action.ACTION_ARGUMENT_ACCESSIBLE_CLICKABLE_SPAN";

    static constexpr int FOCUS_INPUT = 1;

    static constexpr int FOCUS_ACCESSIBILITY = 2;

    // Movement granularities

    static constexpr int MOVEMENT_GRANULARITY_CHARACTER = 0x00000001;

    static constexpr int MOVEMENT_GRANULARITY_WORD = 0x00000002;

    static constexpr int MOVEMENT_GRANULARITY_LINE = 0x00000004;

    static constexpr int MOVEMENT_GRANULARITY_PARAGRAPH = 0x00000008;

    static constexpr int MOVEMENT_GRANULARITY_PAGE = 0x00000010;

    static constexpr const char* EXTRA_DATA_TEXT_CHARACTER_LOCATION_KEY = "android.view.accessibility.extra.DATA_TEXT_CHARACTER_LOCATION_KEY";

    static constexpr const char* EXTRA_DATA_TEXT_CHARACTER_LOCATION_ARG_START_INDEX = "android.view.accessibility.extra.DATA_TEXT_CHARACTER_LOCATION_ARG_START_INDEX";

    static constexpr const char* EXTRA_DATA_TEXT_CHARACTER_LOCATION_ARG_LENGTH = "android.view.accessibility.extra.DATA_TEXT_CHARACTER_LOCATION_ARG_LENGTH";

    static constexpr const char* EXTRA_DATA_REQUESTED_KEY = "android.view.accessibility.AccessibilityNodeInfo.extra_data_requested";
private:
    // Boolean attributes.
    static constexpr int BOOLEAN_PROPERTY_CHECKABLE = 0x00000001;

    static constexpr int BOOLEAN_PROPERTY_CHECKED = 0x00000002;

    static constexpr int BOOLEAN_PROPERTY_FOCUSABLE = 0x00000004;

    static constexpr int BOOLEAN_PROPERTY_FOCUSED = 0x00000008;

    static constexpr int BOOLEAN_PROPERTY_SELECTED = 0x00000010;

    static constexpr int BOOLEAN_PROPERTY_CLICKABLE = 0x00000020;

    static constexpr int BOOLEAN_PROPERTY_LONG_CLICKABLE = 0x00000040;

    static constexpr int BOOLEAN_PROPERTY_ENABLED = 0x00000080;

    static constexpr int BOOLEAN_PROPERTY_PASSWORD = 0x00000100;

    static constexpr int BOOLEAN_PROPERTY_SCROLLABLE = 0x00000200;

    static constexpr int BOOLEAN_PROPERTY_ACCESSIBILITY_FOCUSED = 0x00000400;

    static constexpr int BOOLEAN_PROPERTY_VISIBLE_TO_USER = 0x00000800;

    static constexpr int BOOLEAN_PROPERTY_EDITABLE = 0x00001000;

    static constexpr int BOOLEAN_PROPERTY_OPENS_POPUP = 0x00002000;

    static constexpr int BOOLEAN_PROPERTY_DISMISSABLE = 0x00004000;

    static constexpr int BOOLEAN_PROPERTY_MULTI_LINE = 0x00008000;

    static constexpr int BOOLEAN_PROPERTY_CONTENT_INVALID = 0x00010000;

    static constexpr int BOOLEAN_PROPERTY_CONTEXT_CLICKABLE = 0x00020000;

    static constexpr int BOOLEAN_PROPERTY_IMPORTANCE = 0x0040000;

    static constexpr int BOOLEAN_PROPERTY_SCREEN_READER_FOCUSABLE = 0x0080000;

    static constexpr int BOOLEAN_PROPERTY_IS_SHOWING_HINT = 0x0100000;

    static constexpr int BOOLEAN_PROPERTY_IS_HEADING = 0x0200000;

    static constexpr int64_t VIRTUAL_DESCENDANT_ID_MASK = 0xffffffff00000000L;
    
    static int sNumInstancesInUse;
private:
    static constexpr int MAX_POOL_SIZE = 50;
    static Pools::SimplePool<AccessibilityNodeInfo> sPool;

    static const AccessibilityNodeInfo DEFAULT;// = new AccessibilityNodeInfo();

    bool mSealed = false;

    // Data.
    int mWindowId = AccessibilityWindowInfo::UNDEFINED_WINDOW_ID;
    int64_t mSourceNodeId = UNDEFINED_NODE_ID;
    int64_t mParentNodeId = UNDEFINED_NODE_ID;
    int64_t mLabelForId = UNDEFINED_NODE_ID;
    int64_t mLabeledById = UNDEFINED_NODE_ID;
    int64_t mTraversalBefore = UNDEFINED_NODE_ID;
    int64_t mTraversalAfter = UNDEFINED_NODE_ID;

    int mBooleanProperties = 0;   // AOSP: JVM zero-init
    Rect mBoundsInParent;
    Rect mBoundsInScreen;
    int mDrawingOrderInParent = 0;

    std::string mPackageName;
    std::string mClassName;
    // Hidden, unparceled value used to hold the original value passed to setText
    std::string mOriginalText;
    std::string mText;
    std::string mHintText;
    std::string mError;
    std::string mPaneTitle;
    std::string mContentDescription;
    std::string mTooltipText;
    std::string mStateDescription;
    std::string mViewIdResourceName;
    std::vector<std::string> mExtraDataKeys;

    /* AOSP long (always 64-bit in Java); C++ long is 32-bit on ILP32 boards
     * (rk3506 armhf), where it truncated makeNodeId's viewId|virtualId pair
     * to the low word — every getChild/getParent resolution then read
     * virtualId==0 != HOST_VIEW_ID and returned null (auto-test dead). */
    std::vector<int64_t> mChildNodeIds;
    std::vector<AccessibilityAction*> mActions;

    int mMaxTextLength = -1;
    int mMovementGranularities = 0;   // AOSP: JVM zero-init

    int mTextSelectionStart = UNDEFINED_SELECTION_INDEX;
    int mTextSelectionEnd = UNDEFINED_SELECTION_INDEX;
    int mInputType = 0;   // InputType::TYPE_NULL
    int mLiveRegion = 0;  // View::ACCESSIBILITY_LIVE_REGION_NONE
    int mConnectionId = UNDEFINED_CONNECTION_ID;

    Bundle* mExtras = nullptr;   // AOSP: JVM null default

    RangeInfo *mRangeInfo;
    CollectionInfo* mCollectionInfo;
    CollectionItemInfo* mCollectionItemInfo;
private:
    AccessibilityNodeInfo();
    void addChildInternal(View* root, int virtualDescendantId, bool checked);
    void addActionUnchecked(AccessibilityAction* action);
    bool getBooleanProperty(int property) const;

    void setBooleanProperty(int property, bool value);
    void enforceValidFocusDirection(int direction);
    void enforceValidFocusType(int focusType);

    void init(const AccessibilityNodeInfo& other);

    void initFromParcel(Parcel parcel);

    void clear();

    static bool isDefaultStandardAction(const AccessibilityAction* action);

    static AccessibilityAction* getActionSingleton(int actionId);

    static AccessibilityAction* getActionSingletonBySerializationFlag(long flag);

    void addStandardActions(long serializationIdMask);

    static std::string getActionSymbolicName(int action);

    static std::string getMovementGranularitySymbolicName(int granularity);

    bool canPerformRequestOverConnection(int64_t accessibilityNodeId);
    AccessibilityNodeInfo* getNodeForAccessibilityId(int64_t accessibilityId);
    static std::string idItemToString(int item);

protected:
    void enforceSealed();
    void enforceNotSealed();
public:
    static int getAccessibilityViewId(int64_t accessibilityNodeId);
    static int getVirtualDescendantId(int64_t accessibilityNodeId);
    static int64_t makeNodeId(int accessibilityViewId, int virtualDescendantId);

    void setSource(View* source);

    void setSource(View* root, int virtualDescendantId);

    AccessibilityNodeInfo* findFocus(int focus);

    AccessibilityNodeInfo* focusSearch(int direction);

    int getWindowId() const;

    bool refresh(Bundle* arguments, bool bypassCache);

    bool refresh();

    bool refreshWithExtraData(const std::string& extraDataKey, Bundle* args);

    std::vector<int64_t> getChildNodeIds() const;

    int64_t getChildId(int index)const;

    int getChildCount() const;

    AccessibilityNodeInfo* getChild(int index);

    void addChild(View* child);

    void addChildUnchecked(View* child);

    bool removeChild(View* child);

    void addChild(View* root, int virtualDescendantId);

    bool removeChild(View* root, int virtualDescendantId);

    std::vector<AccessibilityAction*> getActionList();

    int getActions();

    void addAction(AccessibilityAction* action);

    void addAction(int action);

    void removeAction(int action);

    bool removeAction(AccessibilityAction* action);

    void removeAllActions();

    AccessibilityNodeInfo* getTraversalBefore();

    void setTraversalBefore(View* view);

    void setTraversalBefore(View* root, int virtualDescendantId);

    AccessibilityNodeInfo* getTraversalAfter();

    void setTraversalAfter(View* view);

    void setTraversalAfter(View* root, int virtualDescendantId);

    std::vector<std::string> getAvailableExtraData();

    void setAvailableExtraData(const std::vector<std::string>& extraDataKeys);

    void setMaxTextLength(int max);

    int getMaxTextLength() const;

    void setMovementGranularities(int granularities);

    int getMovementGranularities()const;

    bool performAction(int action);

    virtual bool performAction(int action, Bundle* arguments);

    std::vector<AccessibilityNodeInfo*> findAccessibilityNodeInfosByText(const std::string& text);

    std::vector<AccessibilityNodeInfo*> findAccessibilityNodeInfosByViewId(const std::string& viewId);

    AccessibilityWindowInfo* getWindow();

    AccessibilityNodeInfo* getParent();

    int64_t getParentNodeId() const;

    void setParent(View* parent);

    void setParent(View* root, int virtualDescendantId);

    void getBoundsInParent(Rect& outBounds)const;

    void setBoundsInParent(const Rect& bounds);

    void getBoundsInScreen(Rect& outBounds)const;

    Rect getBoundsInScreen() const;

    void setBoundsInScreen(const Rect& bounds);

    bool isCheckable() const;

    void setCheckable(bool checkable);

    bool isChecked() const;

    void setChecked(bool checked);

    bool isFocusable() const;

    void setFocusable(bool focusable);

    bool isFocused() const;

    void setFocused(bool focused);

    bool isVisibleToUser() const;

    void setVisibleToUser(bool visibleToUser);

    bool isAccessibilityFocused() const;

    void setAccessibilityFocused(bool focused);

    bool isSelected() const;

    void setSelected(bool selected);

    bool isClickable() const;

    void setClickable(bool clickable);

    bool isLongClickable() const;

    void setLongClickable(bool longClickable);

    bool isEnabled() const;

    void setEnabled(bool enabled);

    bool isPassword() const;

    void setPassword(bool password);

    bool isScrollable() const;

    void setScrollable(bool scrollable);

    bool isEditable() const;

    void setEditable(bool editable);

    void setPaneTitle(const std::string& paneTitle);

    std::string getPaneTitle() const;

    int getDrawingOrder() const;

    void setDrawingOrder(int drawingOrderInParent);

    CollectionInfo* getCollectionInfo() const;

    void setCollectionInfo(CollectionInfo* collectionInfo);

    CollectionItemInfo* getCollectionItemInfo() const;

    void setCollectionItemInfo(CollectionItemInfo* collectionItemInfo);

    RangeInfo* getRangeInfo() const;

    void setRangeInfo(RangeInfo* rangeInfo);

    bool isContentInvalid()const;

    void setContentInvalid(bool contentInvalid);

    bool isContextClickable()const;

    void setContextClickable(bool contextClickable);

    int getLiveRegion()const;

    void setLiveRegion(int mode);

    bool isMultiLine()const;

    void setMultiLine(bool multiLine);

    bool canOpenPopup()const;

    void setCanOpenPopup(bool opensPopup);

    bool isDismissable()const;

    void setDismissable(bool dismissable);

    bool isImportantForAccessibility()const;

    void setImportantForAccessibility(bool important);

    bool isScreenReaderFocusable()const;

    void setScreenReaderFocusable(bool screenReaderFocusable);

    bool isShowingHintText()const;

    void setShowingHintText(bool showingHintText);

    bool isHeading()const;

    void setHeading(bool isHeading);

    std::string getPackageName()const;

    void setPackageName(const std::string& packageName);

    std::string getClassName()const;

    void setClassName(const std::string& className);

    std::string getText()const;

    std::string getOriginalText() const;

    void setText(const std::string& text);

    std::string getHintText()const;

    void setHintText(const std::string& hintText);

    void setError(const std::string& error);

    std::string getError()const;

    std::string getContentDescription()const;

    void setContentDescription(const std::string& contentDescription);

    std::string getTooltipText() const;

    void setTooltipText(const std::string& tooltipText);

    std::string getStateDescription() const;
    void setStateDescription(const std::string& stateDescription);

    void setLabelFor(View* labeled);

    void setLabelFor(View* root, int virtualDescendantId);

    AccessibilityNodeInfo* getLabelFor();

    void setLabeledBy(View* label);

    void setLabeledBy(View* root, int virtualDescendantId);

    AccessibilityNodeInfo* getLabeledBy();

    void setViewIdResourceName(const std::string& viewIdResName);

    std::string getViewIdResourceName()const;

    int getTextSelectionStart() const;

    int getTextSelectionEnd() const;

    void setTextSelection(int start, int end);

    int getInputType() const;

    void setInputType(int inputType);

    Bundle* getExtras();

    bool hasExtras() const;

    void setConnectionId(int connectionId);

    int getConnectionId()const;

    int describeContents();

    void setSourceNodeId(int64_t sourceId, int windowId);

    int64_t getSourceNodeId()const;

    void setSealed(bool sealed);

    bool isSealed() const;

    static AccessibilityNodeInfo* obtain(View* source);

    static AccessibilityNodeInfo* obtain(View* root, int virtualDescendantId);

    static AccessibilityNodeInfo* obtain();

    static AccessibilityNodeInfo* obtain(const AccessibilityNodeInfo& info);

    void recycle();

    static void setNumInstancesInUseCounter(int counter);

    void writeToParcel(Parcel parcel, int flags);

    void writeToParcelNoRecycle(Parcel parcel, int flags);
    
    bool operator==(const AccessibilityNodeInfo*other) const;

    int hashCode();

    std::string toString();

    static std::string idToString(int64_t accessibilityId);

};/*endof AccessibilityNodeInfo*/
  
class CDROID_PUBLIC_API AccessibilityNodeInfo::AccessibilityAction {
public:
    static std::set<AccessibilityAction*> sStandardActions;

    static AccessibilityAction ACTION_FOCUS;

    static AccessibilityAction ACTION_CLEAR_FOCUS;

    static AccessibilityAction ACTION_SELECT;

    static AccessibilityAction ACTION_CLEAR_SELECTION;

    static AccessibilityAction ACTION_CLICK;

    static AccessibilityAction ACTION_LONG_CLICK;

    static AccessibilityAction ACTION_ACCESSIBILITY_FOCUS;

    static AccessibilityAction ACTION_CLEAR_ACCESSIBILITY_FOCUS;

    static AccessibilityAction ACTION_NEXT_AT_MOVEMENT_GRANULARITY;

    static AccessibilityAction ACTION_PREVIOUS_AT_MOVEMENT_GRANULARITY;

    static AccessibilityAction ACTION_NEXT_HTML_ELEMENT;

    static AccessibilityAction ACTION_PREVIOUS_HTML_ELEMENT;

    static AccessibilityAction ACTION_SCROLL_FORWARD;

    static AccessibilityAction ACTION_SCROLL_BACKWARD;

    static AccessibilityAction ACTION_COPY;

    static AccessibilityAction ACTION_PASTE;

    static AccessibilityAction ACTION_CUT;

    static AccessibilityAction ACTION_SET_SELECTION;

    static AccessibilityAction ACTION_EXPAND;

    static AccessibilityAction ACTION_COLLAPSE;

    static AccessibilityAction ACTION_DISMISS;

    static AccessibilityAction ACTION_SET_TEXT;

    static AccessibilityAction ACTION_SHOW_ON_SCREEN;

    static AccessibilityAction ACTION_SCROLL_TO_POSITION;

    static AccessibilityAction ACTION_SCROLL_UP;

    static AccessibilityAction ACTION_SCROLL_LEFT;

    static AccessibilityAction ACTION_SCROLL_DOWN;

    static AccessibilityAction ACTION_SCROLL_RIGHT;

    static AccessibilityAction ACTION_CONTEXT_CLICK;

    static AccessibilityAction ACTION_SET_PROGRESS;

    static AccessibilityAction ACTION_MOVE_WINDOW;

    static AccessibilityAction ACTION_PAGE_UP;

    static AccessibilityAction ACTION_PAGE_DOWN;

    static AccessibilityAction ACTION_SHOW_TOOLTIP;

    static AccessibilityAction ACTION_HIDE_TOOLTIP;

    /*android-36 singletons CDROID was missing — ids are the frozen public
      framework ids (android.R.id.accessibilityAction*), all already pinned
      in internal_R, so no generated file changes. Defined in android-36
      declaration order; appended after HIDE_TOOLTIP to keep every existing
      serialization flag stable (the flag is bitAt(insertion order)).*/
    static AccessibilityAction ACTION_PRESS_AND_HOLD;
    static AccessibilityAction ACTION_IME_ENTER;
    static AccessibilityAction ACTION_DRAG_START;
    static AccessibilityAction ACTION_DRAG_DROP;
    static AccessibilityAction ACTION_DRAG_CANCEL;
    static AccessibilityAction ACTION_SHOW_TEXT_SUGGESTIONS;
    static AccessibilityAction ACTION_SCROLL_IN_DIRECTION;
    static AccessibilityAction ACTION_PAGE_LEFT;
    static AccessibilityAction ACTION_PAGE_RIGHT;

private:
    int mActionId;
    std::string mLabel;
    // Collapsed from androidx AccessibilityActionCompat: a custom/replacement
    // action installed by View::add/replaceAccessibilityAction may carry the
    // command to run. Borrowed — the command's owner outlives the host view.
    AccessibilityViewCommand* mCommand = nullptr;
    AccessibilityAction(int standardActionId);
public:
    long mSerializationFlag = -1L;

    AccessibilityAction(int actionId,const std::string& label);
    AccessibilityAction(int actionId,const std::string& label, AccessibilityViewCommand* command);
    int getId() const;
    AccessibilityViewCommand* getCommand() const;

    std::string getLabel() const;

    int hashCode() const;
    bool operator==(const AccessibilityAction*other)const;
    std::string toString()const;
};

class CDROID_PUBLIC_API AccessibilityNodeInfo::RangeInfo {
private:
    static constexpr int MAX_POOL_SIZE = 10;
public:
    static constexpr int RANGE_TYPE_INT = 0;
    static constexpr int RANGE_TYPE_FLOAT = 1;
    static constexpr int RANGE_TYPE_PERCENT = 2;
    /** Range type: indeterminate — API 35+, flag-gated in AOSP. */
    static constexpr int RANGE_TYPE_INDETERMINATE = 3;
    /** AOSP RangeInfo.INDETERMINATE — the shared sentinel for ranges with
        unknown extent. Safe to alias: nodes borrow a RangeInfo without
        owning it (setRangeInfo stores the pointer, clear() only nulls). */
    static RangeInfo INDETERMINATE;

private:
    static Pools::SimplePool<RangeInfo> sPool;

    int mType;
    float mMin;
    float mMax;
    float mCurrent;
private:
    RangeInfo(int type, float min, float max, float current);
    void clear();
public:
    static RangeInfo* obtain(const RangeInfo& other);
    static RangeInfo* obtain(int type, float min, float max, float current);
    int getType() const;

    float getMin() const;

    float getMax() const;

    float getCurrent()const;

    void recycle();
    bool operator==(const RangeInfo*)const;
};

class CDROID_PUBLIC_API AccessibilityNodeInfo::CollectionInfo {
private
    :static constexpr int MAX_POOL_SIZE = 20;
public:
    /** Selection mode where items are not selectable. */
    static constexpr int SELECTION_MODE_NONE = 0;

    /** Selection mode where a single item may be selected. */
    static constexpr int SELECTION_MODE_SINGLE = 1;

    /** Selection mode where multiple items may be selected. */
    static constexpr int SELECTION_MODE_MULTIPLE = 2;

private:
    static Pools::SimplePool<CollectionInfo> sPool;

    int mRowCount;
    int mColumnCount;
    bool mHierarchical;
    int mSelectionMode;
private:
    CollectionInfo(int rowCount, int columnCount, bool hierarchical,int selectionMode);
    void clear();
public:
    static CollectionInfo* obtain(const CollectionInfo& other);

    static CollectionInfo* obtain(int rowCount, int columnCount,bool hierarchical);

    static CollectionInfo* obtain(int rowCount, int columnCount,bool hierarchical, int selectionMode);

    int getRowCount() const;

    int getColumnCount()const;

    bool isHierarchical()const;

    int getSelectionMode()const;

    void recycle();
};

class CDROID_PUBLIC_API AccessibilityNodeInfo::CollectionItemInfo {
private:
    friend AccessibilityNodeInfo;
    static constexpr int MAX_POOL_SIZE = 20;
    static Pools::SimplePool<CollectionItemInfo> sPool;
    bool mHeading;
    int mColumnIndex;
    int mRowIndex;
    int mColumnSpan;
    int mRowSpan;
    bool mSelected;
private:
    CollectionItemInfo(int rowIndex, int rowSpan, int columnIndex, int columnSpan,
            bool heading, bool selected);
    void clear();
public:
    static CollectionItemInfo* obtain(const CollectionItemInfo& other);
    static CollectionItemInfo* obtain(int rowIndex, int rowSpan,
            int columnIndex, int columnSpan, bool heading);

    static CollectionItemInfo* obtain(int rowIndex, int rowSpan,
            int columnIndex, int columnSpan, bool heading, bool selected);
    int getColumnIndex() const;

    int getRowIndex()const;

    int getColumnSpan()const;

    int getRowSpan() const;

    bool isHeading()const;

    bool isSelected()const;

    void recycle();
};
}/*endof namespace*/
#endif/*__ACCESSBILITY_NODEINFO_H__*/
