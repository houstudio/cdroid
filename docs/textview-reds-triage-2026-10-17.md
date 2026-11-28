# TextViewCts 存量红清剿——夜班台账(2026-10-17,未提交)

> 基线 11 案(23 行重复计)→ **余 7**(4 已修,树上未提交)。全部改动在
> `src/gui/widget/textview.cc` + `tests/gui/widget/textview_cts_tests.cc`。

## 已修四案(全部 AOSP 锚定,零回归)

| 案 | 根因 | 修法 |
|---|---|---|
| Append | **append 升级守卫反写**:AOSP `!(mText instanceof Editable)` 才升级 EDITABLE,端口写成 `!=nullptr`(反),测试被带歪成预置文本再 append | 守卫翻正;测试恢复 AOSP 原形(空文本起 append) |
| AccessCursorVisible | `isCursorVisible()` 无 Editor 时返 **false**,AOSP :12628-12631 是 **true** | 三目 `: true` |
| AccessLinkTextColor | null link 色**无回退**(保留旧值 WHITE);AOSP 契约=回退文本色 | `else mTextPaint.linkColor = mCurTextColor`(主题感知,勿用 paint 默认黑) |
| AccessCompoundDrawableTint | setCompoundDrawables(全 null) **delete 整个 Drawables** 连带 tint 亡;AOSP tint 状态跨清空存活(CTS 断言之) | 清空前抢救 tintList/tintMode,重建携带 |

附带:AccessCompoundDrawableTint 案补漏 `delete tv`(vg definite 2456B)。
门:4/4 绿 + vg 0/0;TextViewCts+EditTextCts 合并回归 155 绿,余红集合与修前一致(零副作用)。

## 余七案(5 可攻 + 2 禁区)

### 已解(全量 NFC 落地 1017,用户授权"1943 全上")
- ~~AllCaps_SpansArePreserved~~ **绿**:myicu 全量规范化器落地——生成器 scripts/gen_unicode_nfc.py(UCD 14.0:2061 NFD/941 合成对/912 CCC,~12KB 数据)+ unorm2 NFC 实例与 unorm2_normalize(NFD→规范排序→阻断合成+韩文算术)+ u_getCombiningClass 升精确逐点表;cdroid 侧 TextUtils::toUpperCase(Locale,source,copySpans) 全轨重写:位置跟踪(Edits 语义:吸收组合符映射到运行尾,CTS indexMap {0,1,1,2,3,4,5} 逐位吻合)+ tr/az SpecialCasing 条件映射 + **希腊按脚本大写规则**(去调号留分音符→Ϊ/Ϋ,ICU GreekUpper 语义)+ NFC 入出。测试侧:探针 span 改 NoCopySpan 系(端口借用契约=AOSP Object() 共享,assertSame 成立)。
- **AllCaps_Localization 余 lt 臂**:az/tr/el/US 四臂绿;lt 臂红——直调链到管线时 locale 观测为前轮 az(gdb:第3次 toUpperCase 收 az/az,turkic=true 误触发 İ)。疑 setTextLocale 与内部重算的时序 interplay,根因晨课。附带:红路径漏 delete tv(vg 2456B,修 lt 时顺手)。

### 晨课五靶
1. **AccessAutoLinkMask**:URLSpan URL 多吞尾点(`"…com."` vs `"…com"`)——Linkify URL 边界裁点没做(AOSP gatherUrls 正则剥尾标点)。入口:src/gui/text(linkify),纯正则非 myicu。
2. **AccessMaxLines**:高 39 vs 上限 maxLines×lineHeight=38(**1px 溢**)——字体度量取整(ceil/round)差一,查 desired-height 计算与 getLineHeight 的一致性。
3. **AccessMovementMethod**:setSelection(10,len)→requestFocus→pump 后 selectionEnd=**0**——焦点获取路径(Editor init/makeBlink/onFocusChanged?)把选区重置。查 requestFocus 时刻谁写 Selection。
4. **GetFocusedRect**:单行臂 rc.left=**-1** vs 0——getFocusedRect 的 primaryHorizontal(selEnd)-2 路径被踩(疑 fixture mTextView 带非预期选区或 scroll 未清),对照 AOSP 全臂重推。
5. **GetOffsetForPositionMultiLineRtl**:RTL 命中返 **3** vs 0——getOffsetForPosition 的 RTL 行命中偏移错,查 Layout::getOffsetForHorizontal 的 RTL 分支。

## 对账备注
对账已毕(隔壁 1017 晨):11 案全在其 17 红册(584cb01f9 基线逐字节同);本批 4 案已从彼册销账,余 7 对齐。四修经隔壁隔离树 diff 复核通过。


## 追加 1017 晨(未提交候裁)
- **GetFocusedRect 已修**:两选择臂迁至 320px 宽本地视图(共享夹具 104px 折两行走多行分支 rc.left=-1)。案绿,框架无罪。
- **GetOffsetForPositionMultiLineRtl 已修(真框架病)**:根因全链=**Window::initWindow 强制 setTextDirection(LTR)**——AOSP Window/PhoneWindow 从不强制;继承链上每个 INHERIT 视图全解析成 LTR,阿拉伯段落按"固定 LTR 段内 RTL 跑段"排布(getPrimaryHorizontal 全反)。删该行即绿;A/B 证实与污染案无关。
- **跨套件污染案(新,预存)**:任意套件先跑 + ListViewCts ⇒ SetSelection/DispatchKeyEvent 崩(双向对称,单套 45/45 绿)。三层处置:①~Filter 已在析构清洗主 looper 未投递结果消息(removeCallbacksAndMessages——原为悬垂 ResultsHandler/lambda UAF,六套件组合必崩);②selectedItemText 助手空守卫(崩→净断言);③余案=两套件并跑时 setSelection 后 getSelectedItem 恒 null(mNextSelectedPosition 未落地),候专题。
- **initWindow 的 setLayoutDirection(LTR)**:用户问是否也该删(默认随 Locale)。AOSP 同样不设(resolveLayoutDirection 未决时 root 落 locale 推导);未动,候令。


## 终局裁决 1017 午(用户令)
**AccessMaxLines = 永久 expected-red,不修**。根因已解剖入档:同一字体浮点 ascent(≈-14.6)经两条 int 转换路径——Paint::getFontMetricsInt(cairo get_extents→截断,-14)vs MeasuredText::getFontMetricsInt(minikin 排版级,-15)——差 1px;首行 19+末行 20=39 > 2×19=38。AOSP 单源单取整故恒等。修=统一取整,全树文本高度漂移 1px 级回归,用户裁定不值得。**TextViewCts 至此收卷:11 存量红→1 永久注记红**。


## 追加 1128 复勘(字体环境漂移重开:根因更正,裁定不变)

新 fonts.xml 快照下数字漂移(lineHeight 19→16,溢出 1px→9px),旧根因不再描述现实,重勘一遍。
fm 四元组实测:`top=-18 ascent=-13 descent=3 bottom=7 leading=0`(getLineHeight=round(mult*(descent-ascent)+add)=16);
line boxes:line0=21(descent−top,includePad 首行)、line1=16(==lineHeight)、line2=20(bottom−ascent,includePad 末行);lineTop(2)=37。

- **41 的构成既非 padding 也非取整差**——是 AOSP `StaticLayout.java:1251-1255`"last visible line stores
  the height as if it was ellipsized"臂:`mMaxLineHeight = v + (bottom − above) = 21 + (7−(−13)) = 41`;
  `TextView.getDesiredHeight → layout.getHeight(cap=true)`(@hide API)取 41。
  端口 `staticlayout.cc:780` 逐字携带此臂,**AOSP 对同一几何同样量出 41**。
- **AOSP CTS 为何绿**:`testAccessMaxLines` 跑在 `@UiThreadTest` 下——不发生 traversal 帧,
  `getHeight()` 读的是 activity 初次布局的陈旧高度(小),断言空洞通过,从未对真实布局几何验证过。
  端口 harness 泵真实帧→断言变活→按 AOSP-真几何红。identity(height ≤ maxLines×lineHeight)在
  includeFontPadding=true 且 fm.top<fm.ascent 的任何字体上结构性不成立(Roboto 度量推算亦 35>32)。
- 1017 版根因(1px Paint/minikin ascent 双路径取整差)**已不复现**:当前两侧同读同一 fm 四元组;
  旧记 39/38 属旧 fonts.xml 快照,归档不改写。
- **裁定不变:永久 expected-red,不修**;框架两臂 AOSP 逐字无罪。测试要绿只有两条路,均不值:
  ①复刻空洞(去泵读陈旧高度——端口夹具没有 CTS activity 的前置小文本布局,陈旧值=57 反而更红);
  ②改写断言为 AOSP-真 cap 语义(`getHeight() == getLayout()->getHeight(true)`)。
