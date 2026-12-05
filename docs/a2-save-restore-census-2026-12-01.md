# A2 save/restore 全量扫描底账(2026-12-01 收官)

扫描范围:src/gui/widget + widgetEx + menu,对照 ~/Android/Sdk/sources/android-36(android 基准)+ ~/research/androidx + ~/research/material-components-android + ~/research/androidx/flexbox-layout(最新 androidx/Material),android-12 全量树仅兜底。方法:4-agent 扫描+widgetEx/constraintlayout/tablayout/wear 盲区独立复核(census 报告全文随 f7d09e74 会话存档)。

## 总量

- **29 件已对齐**(双向有面,抽查 body 真实):AbsListView/AbsSpinner/Spinner/AdapterViewAnimator/ExpandableListView/DatePicker+两 delegate/TimePicker+两 delegate/ProgressBar/ScrollView/HorizontalscrollView/SearchView/LockPatternView/NestedScrollView/ViewPager/ViewPager2/RecyclerView/LinearLayoutManager/StaggeredGridLayoutManager/FlexboxLayoutManager/NavigationView+两 presenter/CarouselLayoutManager(census 项 9-29)
- **8 件缺口** → 本轮全部移植(下表)
- **零状态类**(双向一致,无动作):NumberPicker/CalendarView/Chronometer/TextClock/StackView/AdapterViewFlipper/ViewFlipper/ViewAnimator/AutoCompleteTextView(+Multi)/RadioGroup/DateTimeView/TabWidget/MediaController/analog 族/ConstraintLayout/TabLayout/wear 域;TabHost/VideoView/TextInputLayout/FloatingActionButton/BottomAppBar=类级缺口(类未移植,非 save/restore 缺口)

## 本轮移植(8 件 + 2 顺手)

| # | 类 | AOSP 锚 | 状态 |
|---|---|---|---|
| 1 | CompoundButton.SavedState | CompoundButton.java:626/673/683 | ✅ checked 往返+requestLayout;家族 CheckBox/Switch/RadioButton/ToggleButton 全继承 |
| 2 | CheckedTextView.SavedState | CheckedTextView.java:505/549/559 | ✅ 同形 |
| 3 | TextView.SavedState + set/getFreezesText | TextView.java:16215/7055/7125/7197/7210 | ✅ selStart/selEnd/text/frozenWithFocus;error/editorState=null 哨兵(Editor 状态面未移植,a11y #if 0 死码块为同 seam 证据);EditText.getFreezesText 硬真(EditText.java:154) |
| 4 | Toolbar.SavedState | Toolbar.java:2366/1542/1555 | ✅ expandedMenuItemId/isOverflowOpen |
| 5 | DrawerLayout.SavedState | androidx DrawerLayout.java:2093/2032/1999 | ✅ openDrawerGravity+四 lockMode(端口含 Top/Bottom lock 字段但 AOSP 状态只存四向,忠实) |
| 6 | SlidingPaneLayout.SavedState | (Kotlin) SlidingPaneLayout.kt:2065/1954/1963 | ✅ 桩解封;isOpen+mLockMode 写读自洽;splitDividerPosition 挂账(divider 特性整条未移植) |
| 7 | CoordinatorLayout.SavedState | CoordinatorLayout.java:3537/3473/3481 | ✅ #if 0 桩全清创;behaviorStates: SparseArray<Parcelable*>(端口持所有权);线序 {id,parcelable} 对(writeParcelableArray 无面适配,行为等价) |
| 8 | AppBarLayout.Behavior.SavedState | material AppBarLayout.java:2404/2355/2362/2382 | ✅ 5 字段全;onLayoutChild 消费臂按端口 setOffset 形状适配(inset/pendingAction 机器未移植);mSavedState 深拷贝持有(免 SparseArray 别名双删) |
| 9 | ActionMenuPresenter.SavedState | ActionMenuPresenter.java:814/774/782 | ✅ bare Parcelable(无 super 链,忠实);嵌套类名 public 化(注册宏需要) |
| 10 | ViewPager2 restore 补 super-state 调用 | ViewPager2.java:341 | ✅ parity nit(注释行解封) |

### 顺手修的真雷

- **CoordinatorLayout::Behavior::onSaveInstanceState 漏 virtual**(onRestore 有 virtual 不对称):修复前所有 Behavior 子类的 save 是静态调用,CL 的 behaviorStates 永远空——AppBar 刀的 dispatch 依赖此修复
- **AbsListView::SavedState 注册缺**(前会话只 setParcelName 没注册 creator,read 侧查不到):补 REGISTER_PARCEL_CREATOR_NESTED

### 注册模式统一(parcelable.h)

- `REGISTER_PARCEL_CREATOR(CLS, NAME)` — 顶层类,createFromParcel 路径
- `REGISTER_PARCEL_CREATOR_NESTED(CLS, TAG, NAME)` — 嵌套类(限定名不能 token-paste,TAG 独立给登记器名),Parcel ctor 路径(AOSP CREATOR: new SavedState(in))
- 两宏均 **.cc-only**(头文件展开=每 TU 一次注册);view.cc 手写 BaseSavedStateCreatorRegistration 一并收编,12 站点无手写形态

## 验证

- 套件:CompoundButtonCts.AccessInstanceState/CheckedTextViewCts.AccessInstanceState/EditTextCts.OnSaveInstanceState_* 4 案 解禁全绿;ParcelCreatorRegistry 4 案;ListViewCts.SaveAndRestoreInstanceStatePositionIsRestored;17/17 家族绿
- app 实测(演示代码,不提交):deskclock --cities(list selection 3→3 ✓,真行 CheckBox 1→0 ✓);widgetsDemo Views/Adapter(list 0→5 ✓,补 traversal 后);printerdemo scan Spinner demo 在库(导航不可直达,构建绿);preferencedemo root 页无 CompoundButton(子页有,walk 无绑定——不伪造)
- 真雷证据:CTextView a11y mError 死码块(#if 0)=Editor 状态面未移植的直接证据
- 挂账:SlidingPaneLayout splitDividerPosition(divider 特性);TextView error/editorState 哨兵(Editor.saveInstanceState);ViewRoot 级 activity recreation 端口无(演示用 save/restore 手动驱动等价)

## 后续(不在本轮)

- vg 5app 全套(deskclock/widgetsDemo/preferencedemo/printerdemo + gui_test 家族)按 13 的并集协议合并跑
- gui_test 全量门待 13 的 harness 在途件(guienvironment.h:165 LayoutParams 两参 ctor)落地后跑
