# 坐标系统一专题 — 四链测绘总图(2026-11-02)

专题会材料。测绘基线 = dev@97c065821(树净,dialog 局部修已落库)。
生产者:4-agent 只读 workflow(wf_3e012a54-2c8)+ 配置链独立 agent;原始报告在会话档案,本文为合成。

## 0. 校准数字(板上 480×1280,--rotate=90,SITRONIX [0..539]×[0..1279])

| 现象 | 数字 | 破案 |
|---|---|---|
| WM 窗口模型 bound | [0,0 480×186] | 侵蚀点(§1) |
| 视觉绘制位置 | y≈547=(1280−186)/2 | clobber 前 moveWindow 写入的像素滞留 |
| 输入探针 | 注入 (270,636)→"pt(289,72)" | **(289,72)=窗口本地坐标**(探针在 offsetLocation 之后抓);Stage A 输出 (643,240);(643,240)−(354,168)=(289,72),(354,168)=572×144 窗在 1280×480 逻辑空间的居中原点 |
| 旧探针(修前) | 视觉 y~192 / 命中 y613-659 | pre-97c065821 根布局用 getLeft()/getTop() 的双计账,已修 |

**Stage A 私有变换**(链③):`TouchDevice::setAxisValue` inputdevice.cc:691-719 自带旋转+分辨率缩放(90°: x'=(maxY−ty)·screenH/tpH … ),逐事件读 `getRotation()`(:673)。旋转 90 时 (270,636)→逻辑 (643,240) 于 1280×480 空间。

## 1. 根因判定(结构性,一句话)

**Window 的 View 矩形一身二职**:既是根视图的布局原点(97c065821 后必须 (0,0),AOSP ViewRootImpl.java:3753 同义),又是窗口的屏幕 frame(Gravity 算出 (0,547))。一个 Rect 装不下两个真相。

侵蚀时序(密码框实测):
1. `relayoutWindow` windowmanager.cc:476-503:Gravity::apply **算对** frame=(0,547) → `moveWindow`(:502)→ `View::setFrame` 写入 + AttachInfo.mWindowLeft/Top=(0,547)(:542-545)。
2. show 里 setContentView 置过 PFLAG_FORCE_LAYOUT → 下一帧 traversal → `Window::doLayout` cdwindow.cc:1476-1507 → `FrameLayout::layout(0,0,mw,mh)`(:1503,**本身是对的**)→ `View::setFrame(0,0,480,186)` 无条件覆写 → View 矩阵原点归零。
3. 该覆写**不带 damage** → 主表面像素滞留在 547(视觉不动),而合成 blit 原点(graphdevice.cc:404 getBound)、命中测试(windowmanager.cc:758 contains + :768 offsetLocation)从此读 (0,0) —— 视觉与输入长期分裂共存;只有 AttachInfo(0,547) 供 a11y/getLocationOnScreen,于是第三套读数。
4. "字段点得中"= Stage A 输出空间与 (0,0) frame 的误差相互抵消(链③校验:非任何自洽面板常数可产 (289,72),只能反解为窗口本地)。

## 2. 四链数据流(锚点版)

**链① WM frame**:Dialog::show 手测 wrap 尺寸入 attrs(dialog.cc:176-187)→ relayoutWindow(Gravity 唯一数学,:483-501)→ moveWindow(:529-563:setFrame+mWindowLeft/Top+腾空带 damage+flip)。**旁路写手**:`onSoftInputShown/Hidden` 直接 `w->layout(...)`(windowmanager.cc:585/:602)绕过 moveWindow(mWindowLeft/Top 变陈旧、无 attrs 同步、无腾空带);`Window::setPos`/PopupWindow/Toast 喂显式坐标;setAttributes 为裸存零调用者。attrs.x/y 不回写 → WM"窗口模型"记录停在 [0,0]。

**链② 合成器**:composeSurfaces graphdevice.cc:394-560 **纯消费者,无自己的居中**——blit 原点 = getBound()+mSurfaceDx/Dy(:417-423;Dx/Dy=SLIDE 动画平移,"CDROID 的 SurfaceControl::setPosition")。同源消费者:可见区(:312-336)、damage 逆变换(windowmanager.cc:35-49)、fade(:478-485)、ghost(:546-547)、FPS 横幅。**旋转不对称**:主 blit 走 rotateRectInWindow(:500),fade/ghost 明确不旋转;damage/命中永不旋转。

**链③ 输入**:evdev → Stage A(私有旋转+缩放,inputdevice.cc:691-719;屏幕尺寸快照用 **getRealSize 原始 480×1280**,inputdevice.cc:117-118)→ processEvent → onMotion(:726-790:contains 命中+`offsetLocation(-getLeft,-getTop)` 窗口本地化)→ ViewGroup 滚动/矩阵项(viewgroup.cc:333+, 3849-3860——**忠实的 AOSP 项,勿动**)。**双入口方言**:injectInputEvent(:381-398)注入即 WM 空间,不过 Stage A——测试与 evdev 锤子测的不是同一种坐标。checkPointEdges(:1139-1156)硬编码旋转后边界。

**链④(目标契约)AOSP android-12**:INV1 单生产者 `WindowState.computeFrame`(WindowState.java:1286,gravity 落 frame 仅 :4576-4582);INV2 五消费者只读(app 回程 relayout frame/视图树只取尺寸+根 layout(0,0)(ViewRootImpl.java:2657,:3753)/surface 位置=t.setPosition(frame.left,top)(:5659→:866)/输入 touchableRegion=frame 平移 −frame.origin(:2905-2909)/子窗父 frame);INV3 位置每空间恰一份;INV4 渲染与命中同源同事务(Layer::fillInputInfo,Layer.cpp:2199-2294;WindowInfo.h:180-184 原文);INV5 位置只下行(App 尺寸上行)。

## 3. 统一方案(分期,爆炸半径逐期收窄)

### P1 单一生产者 + 独立 frame 存储(核心,治 §1 的角色冲突)
- `Window::mWindowFrame`(Rect,WM 所有,**仅 moveWindow 写**);Window 的 View 矩阵回归纯根视图布局((0,0,w,h),doLayout 不再产生分裂)。
- 消费者切换:合成 blit/可见区/damage/腾空带、onMotion contains+offsetLocation、a11y(getLocationOnScreen/cdwindow.cc:2072)全改读 mWindowFrame;AttachInfo.mWindowLeft/Top 即其 origin(现有同步保留)。
- 旁路写手归口:`onSoftInputShown/Hidden` 的 `w->layout` 改走 moveWindow(或 moveWindow 补齐其跳过的记账);`Window::setPos` 同理;attrs.x/y 回写(relayout 的 frame 答复语义,WindowState.java:3868 对应)。
- Window ctor 的种子 setFrame(cdwindow.cc:156-163)改为仅记 attrs,首次布局经 relayout(AOSP addWindow 只给 frameHint)。

### P2 输入链归一(治 Stage A 私有变换)
- Stage A 瘦身为**纯设备校准**((tx−minX, ty−minY)+invert/switch,InputReader TouchInputMapper 对应物);旋转与屏幕缩放**恰一次**,在 WM 入口(onMotion 前)或按 AOSP 形状在 relayout 时物化每窗 transform——**输入旋转必须消费合成器同款 rotateRectInWindow,不得自持矩阵**。
- `Display::getRealSize` 与 `getSize` 旋转语义归一(display.cc:46-54 vs 63-66);checkPointEdges/虚拟键随之搬家。
- injectInputEvent 文档化为 frame 空间方言;evdev 锤子/测试对齐。

### P3 结构缝(只留门,不实现)
touchable region seam(Region 成员默认=frame,TOUCHABLE_INSETS_CONTENT/VISIBLE/REGION 将来插这)、surfaceInset 预留(外扩 cairo 表面+blit/命中同移)、子窗父 frame 传播、compat scale、ACTION_OUTSIDE。
另:fade/ghost 路径的旋转统一(P2 顺手,graphdevice.cc:429-490/:540-556)。

### 验证门(每期)
5app+SSD2351 板矩阵(框架改动铁律);**探针三数字同源断言**(板 480×1280/CENTER/480×186:WM frame=[0,547]+blit y=547+注入 y=636→窗内 89,三数必须来自同一 Rect 实例;NDEBUG 探针一律 fprintf)。开改前先在现板 so 重跑 WMDBG/SOFTDBG/TVDBG 复核 (289,72) 反解与 572×144 窗身份(探针分钟级可重加,格式在 97c065821 message)。
风险清单:moveWindow 外部调用者(MediaController/PopupWindow/Toast/setPos/resize)语义、CTS 位置族(viewgroup getLocationOnScreen 系曾因 AttachInfo 同步红过)、input-devices.xml 六处现网配置依赖现语义、竖屏 IME 失灵案可能双向翻面——板上复验强制。

## 4. 配置链附录(keyboardHidden,反转结论)

AOSP android-12 **IME 开合不产生 keyboardHidden 配置变更**(该字段=硬键盘可达性;PWM.java:2411 仅 !mHasSoftInput 才 YES;ViewRootImpl 零引用;pre-L 的 forceEvaluateConfiguration 已不存在)。CDROID 消费机器齐全(app.cc:702/928/841-845+recreate cdwindow.cc:353),只缺生产者。接法两案:①AOSP 保真=开机从 KeyDevice 注册表一次性推(Configuration.keyboard 成对补),近零风险——**推荐**;②IME 开合→keyboardHidden=CDROID 扩展,recreate 风暴/焦点反馈环/缓存 churn 六风险,**不建议**。extract 模式立项前提改按 softInputMode+insets 重校。

## 5. 讨论次序建议(专题会)

1. P1 的 mWindowFrame 设计定名与消费者清单核对(链①②unification notes 为底稿);
2. P2 的旋转归属单点(WM 入口一次 vs relayout 物化每窗)——二选一;
3. 配置链两案裁决(建议①);
4. 排期与板上验证脚本(探针三数字断言)归属。
