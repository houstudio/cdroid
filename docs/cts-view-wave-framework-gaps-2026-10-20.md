# CTS View 波:框架改动需求记录(候统一讨论,未动框架)

> 规则(用户令 2026-10-20):测试用例尽量不动框架;真需要动的先记录,统一讨论后决定。
> 每项格式:测试需要什么 | 框架现状 | 候选改法 | 影响面。全部**未实施**。

## A. 小改(现有 API 的缝,改法明确、影响面窄)

| # | 测试需要 | 框架现状 | 候选改法 | 影响面 |
|---|---|---|---|---|
| A1 | SearchAutoComplete 覆写 `setThreshold`/`performCompletion` 走多态(AOSP Java public 方法天然虚) | ACTV 两方法非虚,SAC 只能 hiding | ACTV 头加 `virtual`(签名不变) | ACTV 一处;隔壁正施工该文件,须错峰 |
| A2 | `forceSuggestionQuery` 调 ACTV 包私有 `doBefore/doAfterTextChanged` | 两方法 ACTV private | 移 public(注释注明包私有语义) | ACTV 一处,同上错峰 |

## B. 行为面(API 在,实测裁决 —— E 路已锤实)

| # | 测试需要 | 框架现状(实锤) | 候选修法 |
|---|---|---|---|
| B1 | PointerCapture 6 案 | **空桩链**:`ViewGroup::requestPointerCapture(bool)`=//TODO(viewgroup.cc:3145)不置 mPointerCapture 不派发;`handlePointerCaptureChanged`(viewgroup.cc:3149,ViewRootImpl 侧状态机+树派发)**全库零调用者**;hasPointerCapture 恒 false。**已证忠实的部分**:dispatchPointerCaptureChanged 树递归+焦点路由(viewgroup.cc:4076/4091,E 路 2 执行臂验证) | ViewGroup 桩补真:置位+调 handlePointerCaptureChanged;注入层(requestPointerCapture 请求上行)候窗口面 |
| B2 | GestureExclusion 7 案 | **空到连 round-trip 都失败**:`setSystemGestureExclusionRects` 空体(view.cc:2006);get 返回从未被写的成员;updateSystemGestureExclusionRects 的根聚合调用被注释(view.cc:2000);VTO 无 OnSystemGestureExclusionRectsChanged;Window 无对应面、无 getDecorView(root 族结构性堵死) | 最小修=存取真实化+根聚合;完整修=VTO 监听+Window 面 |
| B3 | Hover/Tooltip 悬停族 40 案(16 案已 park 于 `9d46ace46`) | **已知缺陷簇**:ViewGroup::dispatchHoverEvent 老目标遍历确定性 SEGV(viewgroup.cc:4372,freed HoverTarget——ENTER/EXIT 递归+目标生命周期机制从未被跑过)+ ScrollView 中链吞 hover | 修 dispatchHoverEvent 的 HoverTarget 生命周期(候选 P1);修后逐案 un-park;注入配方=MotionEvent::obtain → stage()->superDispatchGenericMotionEvent(`1dc9c079e`);复现件 /tmp/rev1c-ag-verifier/hover_probe{,2,3}.cc |
| B4 | ViewUnbuffered 8 案 | **API 整体缺**:requestUnbufferedDispatch 两重载全库无声明;仅存休眠成员 AttachInfo::mUnbufferedDispatchRequested(view.h:1761)零读写;无 VSYNC 输入批,buffered 基线也不可观测 | 需先定无 VSYNC 世界的 unbuffered 语义(讨论项) |

## C. 类缺(API 整体不存在,~92 案 —— 测试无法先于类,需按暂停令授权移植类后测试跟进)

PixelCopy(41)、ScrollCapture 四件套(27)、TextureView+Camera(18)、Handwriting 双件(10)、
OrientationListener/EventListener(8)、ViewReceiveContent/OnReceiveContentListener(7)、
OnBackInvokedDispatcher(4)、FrameMetricsListener(3)、ContentPaneFocus(2)、
DisplayRefreshRate(1)、InputQueue(1)。
另:SurfaceOOM(1) 依赖 Surface 类;Toast a11y 案属 Toast 模块(类在,候单独批)。

## D. agent 回报追加区(六路施工中,回报后填)

- KeyEventTest 46 案(✅ 37 执行 + 9 DISABLED,`tests/gui/view/keyevent_cts_tests.cc`):
  1. `KeyEvent::getCharacters()` + ACTION_MULTIPLE characters 构造臂缺(obtain 的 characters 参数为注释残迹,keyevent.cc:85/99)
  2. `getDeadChar()`/KCM 死键表缺(qwertykeylistener.cc:76 同源记录)
  3. `isSystem()` 缺
  4. `isPrintingKey()`(含 KCM 面)缺 —— keycharactermap_cts_tests.cc 同缺口
  5. `isMediaSessionKey()` 缺
  6. **KeyEvent 无 Parcelable 面**(writeToParcel/CREATOR/describeContents;InputEvent 非 Parcelable)
  7. `changeAction/changeFlags/changeTimeRepeat` 静态缺(espresso 自持本地替身,uicontrollerimpl.h:88 同源)
  8. `isSymPressed()` inline 缺(五个姊妹谓词在)
  9. `getMaxKeyCode()/getModifierMetaStateMask()` 静态缺(值以 LAST_KEYCODE/META_MODIFIER_MASK 常量暴露,测试走 shim)
  10. 行为分歧:`metaStateHasModifiers()` 对 18 个非法 modifier 掩码不抛 IllegalArgumentException(LOGE+返 false,keyevent.cc:350)
- MotionEvent 43 案(✅ 30 执行 + 13 SKIP,`93a449094` 已补齐 43 臂、本波修测试 bug+正证据;0 fail):
  1. `FLAG_CANCELED`(0x20)常量缺;setAction(ACTION_CANCEL) 不置该 flag
  2. MotionEvent 无 Parcel 面(writeToParcel/CREATOR;core/parcel.h 在,事件未接)
  3. `getPointerCoords/getHistoricalPointerCoords` 返**未变换**原始坐标(motionevent.cc:925/929 直通 raw;android-16 施加 mTransform;getX/getY 已施加 —— 两 transform 臂 SKIP 的根)
  4. `transform()` 惰性合成 mTransform → transform 后 addBatch 读回已变换值,CTS r4 要求 raw(修向:transform 时烘死,或 addSample 逆映射)
  5. 弃用 int[] pointerIds obtain(MotionEvent.java:2135)未移植
  6. 附记 footgun:vendored Cairo::Matrix 默认构造=全零非单位阵(测试侧已记)
- 五小套件 17 案:
- 五小套件 20 臂(✅ 11 执行 + 9 DISABLED;InitialFocus 四案经真 XML 资产全绿):
  14. ~~P1·`requestFocusFromTouch` 反逻辑~~ **已当场修正**(用户令;view.cc 现= AOSP `if (isInTouchMode()) ensureTouchMode(false)`)。解封跑出两条后续真发现,随 SetFocus 回 park 待 harness 稳定再裁:
      a. TearDown 确定性 SEGV:content 面板 removeView 走 viewgroup.cc:2305 `if(mTransition)->removeChild` 野指针 vtable 追踪(vg 首错;gui_test 框架隔壁在改)
      b. 监听器过触发:leave-touch-mode 焦点巡访把 cancel/symbol 各多打 1 次(AOSP 期望 0)—— 焦点链行为分歧
  15. `setDrawingCacheEnabled` 刻意桩(view.cc:3317-3321"Do not uncomment"盖住 setFlags;flag 永不落,isDrawingCacheEnabled 恒 false)
  16. `set/getDrawingCacheQuality` 缺(仅枚举 view.h:322-327)
  17. 属性溯源三 API 缺:getExplicitStyle/getAttributeResolutionStack/getAttributeSourceResourceMap
  18. ViewDebug 类整缺(无 viewdebug.{h,cc})
  19. AbsSavedState:无 CREATOR 面、无 (Parcel,ClassLoader) 构造、Parcel 无 setDataPosition(往返臂留账)
  - 附记:共享舞台焦点奇偶性(结果面板在 content 之前且 setFocusable)—— 测试侧已用 FOCUS_BLOCK_DESCENDANTS 修复对齐 AOSP 舞台
- Hover/Tooltip 族(✅ HoverTest 9=2 执行+7 park;Tooltip 悬停真实普查 27 法=16 wave-1 park+11 新 park;vg 证明可执行臂 0 非法):
  20. **dispatchHoverEvent 老目标遍历内存不健全(vg 实锤)**:viewgroup.cc:4361 `firstOldHoverTarget->child` 每次根级遍历派发都野读(读地址=ASCII 文本=野指针进复用内存);walk 逻辑逐行对齐 android-35(ViewGroup.java:2244-2290)、HoverTarget 池(viewgroup.cc:85-131)从不释放 → **腐化源在别处**,候选:①合成事件 action 变异别名(historySize==0 时 eventNoHistory==event)②mFirstHoverTarget 跨嵌套派发生存期。裸分配器下 6/9 臂曾偶绿=堆布局运气,故全部 walk 级臂 park(绿跑会藏缺陷)
  21. ScrollView 中链 tooltip 丢失可复现(probe3:Window→Frame→ScrollView→View 永不显示;1/2 级链通过)
  22. **新:detach 路径未初始化值分支**:hover 触过的树 removeView → dispatchDetachedFromWindow(viewgroup.cc:4492)→exitHoverTargets(:632)→合成 HOVER_EXIT→View::onHoverEvent(view.cc:9100)分支于未初始化值(vg 单上下文,绿臂 teardown 命中)
  23. 基线:256+97B definite 泄=cairo/fontconfig(FcPatternObjectInsertElt),存量与本波无关
- 审校修复波新增(KeyEvent/MotionEvent/小件三路):
  24. **`InputEvent::recycle()` 无"已回收"守卫**(AOSP 抛 "already recycled once";端口 PooledInputEventFactory inputevent.cc:206 容量 20 直推 FIFO)→ 二次回收=同指针双入队(他处 obtain 发同一对象两主=跨套件别名)或池满删除在队对象(悬垂条目)。AOSP 修向:recycle 置 mRecycled 标记/抛异常。测试侧暂以排空+去重单删收容(motionevent testRecycle)
  25. MotionEvent 6 参 obtain 的 source 默认 0(AOSP 委托 SOURCE_CLASS_POINTER 0x2,motionevent.cc:268-271)—— 注释已如实记录的框架偏差(现无断言面差异)
  26. KeyEvent 5/6 参构造臂 deviceId 曾误 0(AOSP 委托 VIRTUAL_KEYBOARD=-1)—— 测试侧已修;潜伏条件:若注册 id=0 设备则 getUnicodeChar/getNumber 走错 KCM
  27. ~~setFocusedByDefault 只登记不授予~~ **更正:方法完整移植且与 AOSP 同形**(AOSP 本体同样只置位+父登记;授予线端口六处在,cdwindow.cc:711/:1374=ViewRootImpl 等价)。ViewUnbuffered Joystick 案红=舞台时序(窗焦点事件先于挂载,无重授予事件)—— **测试侧修**:设 default-focus 后补一次授予事件(ensureTouchMode(false) 走 cdwindow:711 线)。教训:agent 报告的"框架缺口"须对码复核后再入册
  28. focus-loss→capture-release 未接线(AOSP ViewRootImpl.java:4799-4801;端口 cdwindow.cc:962 无 capture 臂)—— 与 B1 空桩同族,EventDispatch un-park 依赖
- PointerCapture/Gesture/Unbuffered 21 案(✅ 21 法→23 臂:2 执行+21 DISABLED;B1/B2/B4 锤实;另报 3 条**签名保真债**):
  11. `ViewGroup::requestPointerCapture(bool)`(viewgroup.h:515)对基类公共对发生**名隐藏** —— 任何 Group 调 `requestPointerCapture()` 编译不过(AOSP 无 ViewGroup 级面,那是 ViewRootImpl 的)
  12. `set/getSystemGestureExclusionRects`(view.h:873-874)protected,AOSP public(View.java)
  13. `View::dispatchCapturedPointerEvent`(view.h:910)protected,AOSP public(View.java:16716)
  (测试侧以 MockView using-declaration 再暴露绕过;三条均候选 A 档小改)
- 注入/拦截/Verify 16 案(✅ 4 执行 + 12 DISABLED;注入/事件核对绿,拦截/验证器族候框架):
  1. 无 adb 注入通道(`input keyevent` shell 面;唯一注入面=UiAutomation)
  2. **无 PhoneWindowManager 拦截层**:KEYCODE_HOME/16 个启动键/META+ENTER 快捷重映射全数直投窗口(windowmanager.cc:815 仅 POWER 被拦)—— 拦截 4 案 DISABLED 的根
  3. 无 InputManager/verifyInputEvent/VerifiedInputEvent 族(HMAC 校验器;6 案)
  4. 注入层不把 deviceId 归一为 VIRTUAL_KEYBOARD(inputeventsource.cc:389 逐位 copy)—— 设备伪装守卫缺
  - 语义档案:UiAutomation::injectInputEvent=drain 队列+下轮 looper 投递(本线程阻塞会死锁);交付副本被 recycle,记录器须快照字段


## E. 已落地(2026-10-21 框架对齐批,用户授权"缺失/差异可补")
- ✅ InputEvent 双回收守卫(mRecycled+throw,InputEvent.java:129-141 逐字)+ **MotionEvent::obtain() 漏调 prepareForReuse 的真雷**(KeyEvent:80 有、MotionEvent 侧漏 —— 守卫落地即刻现形并同批修复;LPW 两红系未修期假阳性,已撤回"windowTap 双回收"发现)
- ✅ MotionEvent::FLAG_CANCELED(0x20)+ initialize 置位(:2340-2343)+ setAction 语义(:3649-3661,实现在 .cc)→ testFlagCanceled 转正
- ✅ KeyEvent::isSystem/isSystemKey(全 34 键 switch,首版漏 STEM/亮度/背光/系统导航/PAIRING/WAKEUP 尾段——截读教训)+ changeAction/changeFlags/changeTimeRepeat/getMaxKeyCode/getModifierMetaStateMask 静态 → 测试 shim 全退役、IsSystem 转正
- ✅ MotionEvent 6 参 obtain source 默认 → SOURCE_CLASS_POINTER(:2303-2307)
- ✅ View::set/getSystemGestureExclusionRects + dispatchCapturedPointerEvent protected→public(AOSP public)
- ✅ ACTV setThreshold/performCompletion → virtual;doBefore/doAfterTextChanged → public;SearchView SAC 恢复 override、forceSuggestionQuery 回正典双调
- 计数陷阱第四变体:HSV 9 个宏生成 skip 案对 TEST_F grep 不可见("缺 14"实缺 6)
- 配对污染台账(单跑全绿,候 A 方案解):Actv→AdapterView.AccessOnItemSelectedListener;LPW→TabWidget.SetCurrent/FocusCurrentTab;TimePicker 族内顺序

## F. 跨会话裁决案(2026-10-21,LPW Anchoring)
- **LPW AnchoringWithRightGravity/EndGravity @窄显示(1280x720)双树同红**(expected -55 / actual 0):
  机制=popupwindow.cc:945 RIGHT 引力负 x → :953 `tryFitHorizontal` 窄屏判"放不下"夹回 displayFrame.left=0;宽几何(gui_test 无 DISPLAY 默认面)"放得下"保留 -55(故本会话绿)。
  同屏 A/B 证非 17f83ad46 回归。**已结案(2026-10-21 夜,三方数据定谳)**:
  - 决定性并读(PopupWindow.java:1740-1800):AOSP 次序与算术与端口**逐行一致**(gravity 右对齐在前、fit 在后;anchorLeftInScreen<displayFrameLeft 同样夹回);
  - 隔壁 PROBE 三行(w=143 两树同、x=50→0→-55、首分支假→夹 0)坐实:-55 到达 tryFit 被夹,而 **AOSP 同数字同夹** —— CTS 敢期望 -55 只因真机锚布局带边距令该值恒 ≥0,测试在真机永远走不到左溢分支;端口夹具锚位(x≈50)恰好打进 AOSP 从未踩到的分支;
  - 绿红环境差 = 两环境锚落位不同(舞台布局),非语义分歧;
  - **裁决:框架无罪,测试侧补对称左夹持期望**(仿 AOSP 自家 rightmostX 分支);已落地,三种几何(无 DISPLAY/:99@720/全套件)全绿,探针已撤。

## G. ELV 波(2026-10-21 下午)
- ✅ **TwoLineListItem 落地**(99 行小类,twolinelistitem.{h,cc}+注册;连带 RelativeLayout 补 4 参构造 = 签名保真同族)—— simple_list_item_2 家族装载解锁,SimpleExpandableListAdapterCts 31/31 全绿零禁用
- ~~SimpleExpandableListAdapter get*View 越界臂泄~~ **已修(收养缝,用户核准)**:try/catch 内仅对自 inflate 行(inflated 守卫,convertView 归调用者)delete 后重抛;可观察异常不变,vg 复核 definite=256B/1=cairo 基线,TextView 零泄
- ELV 主族 12 文件在飞终审已过(int64_t packed 面/池化契约/两兄弟接缝 virtual 化)

## H. AdapterView 监听族 nullability(2026-10-21,用户问政)
- **族级移植收窄**:onItemClick 与 onItemSelected 的 view 参数 AOSP 均无注解且调用点透传可空源(performItemClick :326-341 体级判空;fireOnSelected :956-958 无守卫透传 getSelectedView(),后者选择已设行未布局时返 null);CDROID 全族收成 View& = NotNull 强加。null=无宿主行参与分发(键盘激活/预布局选择),非"宿主为 null"。
- 候裁修向:typedef(OnItemClickListener/OnItemSelectedListener)与触发点(performItemClick/fireOnSelected 族)改 View*;族级 ABI 迁移,波及全部框架内消费 lambda 与存量测试。未动。
- 关联已修:performItemClick 的 a11y 发送已按 AOSP 解除监听器门(:592,View& 下两分支恒发);ELV expandGroup/collapseGroup 空适配器 NPE 译 runtime_error(3 案转正)。
- 附记:ElvWithHeadersCts 正典跑法 = -ci(结果面板在场改变舞台选择起点,与 InitialFocus 屏蔽面板同族奇偶性,非框架回归)。

## I. 主题驱动装饰 ActionBar(2026-10-24,deskclock 次级屏无栏案)
- **测试/app 需要**:deskclock 的 CitySelection/Settings/RingtonePicker 主题均带 `android:windowActionBar=true`(AOSP 原版即靠 decor 自动栏,布局无 Toolbar),CDROID Window 不消费该旗 → 次级屏无 ActionBar、选项菜单整链不渲染。
- **框架现状**:`Window::setActionBar(Toolbar*)` 是唯一装配路径(cdwindowmenus.cc:36-43);`mActionBar` 初值 nullptr(cdwindow.cc:188);`windowActionBar` 旗纯数据无消费者;decor 布局族(screen_action_bar/screen_toolbar.xml)在库但引用的 ActionBarOverlayLayout/ActionBarContainer/ActionBarView 未移植(LayoutInflater 会抛);decortoolbar.h:8-11 与 cdwindow.h:455-460 明言 FEATURE_ACTION_BAR 装配机制有意不移植。
- **候选修法(AOSP PhoneWindow.generateLayout 等价)**:cdwindow 构造器 loadTheme* 块 + setTheme 重应用处(cdwindow.cc:172-177/:316-330)加 loadThemeActionBar —— 门=window_type 应用窗 + !mIsFloating + windowActionBar&&!windowNoTitle;代码造带主题的 Toolbar(style 走 toolbarStyle)包 ToolbarActionBar 装内容上方;显式 setActionBar 必须优先(防双栏);内容让位需设计(Window 是 FrameLayout 无 setContentView 缝:包一层/插首位+inset/overlay-only 三选)。
- **影响面**:框架 cdwindow 族(增面暂停令辖)——全 app 所有 windowActionBar=true 主题的窗行为改变(music 五死菜单 activity 复活、remusic 显式 false 不受扰);候用户裁定后再动。
- **当前处置**:app 侧已按主屏正典(setActionBar 显式采纳,appcompat 等价路径)全量补齐(cities/settings/ringtone/screensaver 四屏),主题旗继续挂空,等框架路线授权。

## J. View a11y viewIdResourceName 的 package 守卫(2026-11-03 夜,auto-test Invalid ID 洪流案)
- **症状**:板上/x64 auto-test 全量扫,"Invalid ID 0x00000002..0x0000000f" 连续小整数洪流(全量一轮 143 条)。
- **根因**:View::onInitializeAccessibilityNodeInfoInternal(view.cc:7582)激活 AOSP 注释块时丢了 `Resources.resourceHasPackage(mID)` 守卫(当时 CDROID 无此 API 故注释);程序化 `setId(n)`(samples/preference 行内建视图,n<0x1000000 无包位)全数灌进 Resources::getResourceName→FindEntry。
- **修法(AOSP 对齐,已落树候审)**:补 `Resources::resourceHasPackage(int)`(Resources.java:2332,`(resid>>>24)!=0`,resources.h)并在 view.cc:7584 恢复守卫;CDROID getResourceName 返 bool 已当 AOSP try/catch 用。守卫后 x64 全量扫 Invalid ID=0(同窗口旧二进制 109/30s)。真实资源 id(0x7f...)高字节非零不受扰,findAccessibilityNodeInfosByViewId 匹配语义不变。
- **伴案(同夜同屏,app 侧)**:15s 扫描脉冲 lambda `&pulse` 按引用自捕获 → re-arm 从 onResume 死栈帧拷 std::function 的 _M_manager/_M_invoker → 野 PC(LR=_M_invoke,PC=栈垃圾,core 实锤)。
  - 第一刀 shared_ptr<function> 自持:除掉 UAF 但留引用环 —— 隔壁审核 + 对抗工作流双独立定罪,同构代码 vg 实跑 = 48B definite+闭包 indirect **每链终一漏**,破 definite=0 门。
  - 终刀(隔壁背书+A/B vg 实证 0 残留):成员 `cdroid::Runnable mScanPulseFn` 只捕 [this,alive],re-arm 重贴同一 Runnable(CallbackBase 拷贝**共享** Functor,零环零每跳分配);`stopScanPulse()` 幂等 helper,onPause+~SettingsFragment 双点调用(顺治 purge 路径 Handler ~72B 漏+Looper 注册残留)。deskclock PeriodicRunnable 同所有权形状(uidata.h:116)。
- **同族新雷(审核加礼,未动候裁)**:artemishelper.cc postToUi 桥(:721-739)超时 5s 弃单不撤,:757/:871-882/:903-906/:974-988 四调用点捕栈局部(&/局部值)→ UI 停顿>5s 恢复后悬垂写;hisense_62919 page_home.cc:2200/2205 postDelayed([&v]) 死帧读;printerdemo printerportal.cc:706 跨线程 &vm 同款;samples 4 处同 idiom(main 不死帧保命,info 级)。
