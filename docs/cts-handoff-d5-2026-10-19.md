# CTS 移植派工单 — 隔壁(d5/copilot)领取「道 1:零覆盖 10 小套件」(2026-10-19)

> 用户令:分一部分 CTS 移植给隔壁。本单 = **10 个零覆盖套件,+55 案**,全部
> 测试-only(类全在树,零框架增面)。**全绿免候审直落库;非绿/缺口台账候裁。**
> 我方(本会话)另行领取:道 2(增量 11 文件 +47)+ 道 3(TextView 卫星套件)。

## 交付物
每套件一个新文件 `tests/gui/widget/{name}_cts_tests.cc`(CMake GLOB 自动收录),
夹具类 `{Name}Cts`,文件头全账台账(executable / DISABLED_证据 / not-portable 注)。

## 套件清单(AOSP 参考原文 + 逐案名单)

AOSP CTS 源根:`/home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/`
端口面位参考:`src/gui/widget/`(移植前先读对应 .h/.cc,缺口只报不修)

### 1. ViewSwitcher — 4 案
- AOSP 原文:`ViewSwitcherTest.java`
- 端口面:`src/gui/widget/viewswitcher.{h,cc}`
- 案:testConstructor / testSetFactory / testReset / testGetNextView

### 2. ViewFlipper — 4 案
- AOSP 原文:`ViewFlipperTest.java`
- 端口面:`src/gui/widget/viewflipper.{h,cc}`
- 案:testConstructor / testConstructorNullContext(指针 UB 台账)/ testSetFlipInterval / testViewFlipper(动画驱动,泵谓词)

### 3. TextSwitcher — 4 案
- AOSP 原文:`TextSwitcherTest.java`
- 端口面:`src/gui/widget/textswitcher.{h,cc}`
- 案:testConstructor / testSetText / testSetCurrentText / testAddView

### 4. ImageSwitcher — 4 案
- AOSP 原文:`ImageSwitcherTest.java`
- 端口面:`src/gui/widget/imageswitcher.{h,cc}`
- 案:testConstructor / testSetImageResource / testSetImageURI / testSetImageDrawable(宿主 owned)

### 5. Space — 4 案
- AOSP 原文:`SpaceTest.java`
- 端口面:`src/gui/widget/space.{h,cc}`
- 案:testConstructor / testInvisibleDefault / testDrawNothing / testMeasureSpecs

### 6. AbsoluteLayout — 6 案
- AOSP 原文:`AbsoluteLayoutTest.java`
- 端口面:`src/gui/widget/absolutelayout.{h,cc}`
- 案:testConstructor / testCheckLayoutParams / testGenerateLayoutParamsFromAttributeSet(parser 臂不可移植注)/ FromLayoutParams / FromNull / testGenerateDefaultLayoutParams

### 7. MediaController — 7 案
- AOSP 原文:`MediaControllerTest.java`
- 端口面:`src/gui/widget/mediacontroller.{h,cc}`
- 案:testConstructor / testMediaController / testShow / testOnBackInvokedCallback / testOnTrackballEvent / testSetEnabled / testSetPrevNextListeners

### 8. RadioButton — 9 案
- AOSP 原文:`RadioButtonTest.java`
- 端口面:`src/gui/widget/radiobutton.{h,cc}`(+CompoundButton 基类)
- 案:testConstructor / NullContext×3(指针 UB 台账)/ testText / testAccessChecked / testToggleViaApi / testToggleViaEmulatedTap(MotionEvent::obtain 工厂)/ testToggleViaPerformClick

### 9. CheckBox — 9 案
- AOSP 原文:`CheckBoxTest.java`
- 端口面:`src/gui/widget/checkbox.{h,cc}`(+CompoundButton 基类)
- 案:与 RadioButton 同形(见原文)

### 10. CalendarView — 9 案
- AOSP 原文:`CalendarViewTest.java`
- 端口面:`src/gui/widget/calendarview.{h,cc}`(注意:历有 material 调试态历史,按 AOSP 断言写,勿迁就端口现状)
- 案:testConstructor / testAccessDate / testAccessMinMaxDate / testMinMaxRangeRestrictionsHolo / testMinMaxRangeClampingMaterial / testOnDateChangeListenerHolo / testOnDateChangeListenerMaterial / testAppearanceMaterial / testAppearanceHolo

## 坑单(硬规则,全部实战校验过)
1. 模板:先读 `tests/gui/widget/actv_cts_tests.cc` 与 `progressbar_cts_tests.cc`(头台账纪律+夹具规则的标准形)。
2. 夹具:validator/watcher/listener 一律**夹具字段**(TearDown 的 removeView→unFocus→onFocusChanged 会在测试局部死亡后跑);显式 `FrameLayout::LayoutParams` 几何(0 宽舞台下 MATCH_PARENT 子视图量 0×0,**requestFocus 抢在首帧前会吞 traversal**——先 pump ~80ms 再 focus);show 后 `pumpFor(80)`(≈AOSP drawSync)。
3. 键:全新 `KeyEvent::obtain`(工厂,栈构造成员是垃圾)经 `GUIEnvironment::stage()->processKeyEvent`(DOWN+UP 分发,meta=0,**无和弦累加**——这是真实修过的 bug);触摸:`MotionEvent::obtain` 工厂。
4. **度量盒勿"修"1px**:字体度量已统一(FT_Face 源+floor/ceil 盒,commit 297581ebb),`height == maxLines*lineHeight` 恒等;ceil 对比臂用 **Java double 字面量**(0.3f 会 30.0000012→ceil 31 假差 2px)。
5. SSB `setSpan` 越界即抛(std::out_of_range,对齐 AOSP checkRange)。
6. 所有权:存储 drawable **宿主 owned**(换装即删旧,dtor 删在位者;**绝不 delete 交给视图的东西**);adapter 调用者 owned(setAdapter(nullptr) 再 delete)。
7. divergence 断言留**可执行 DISABLED_**(禁注释删);Accessibility/content-capture → not-portable 注。
8. 构建:`cd /home/houzh/cdroidMaster/outX64-Debug && make gui_test -j44`;并行会话并发构建偶发 libcdroid.so 拷贝竞态,**重试即净**;只修自己文件的编译错。
9. 不跑测试二进制(收口验证归我会话);**全绿免候审直落库**(用户令),非绿台账候裁。
