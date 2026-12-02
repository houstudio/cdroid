# RC Wave 2 — 刀3/刀4 逐函数对齐清单(呈批件,1128 深夜定稿)

依据:4-agent 逐函数 AOSP 审计(449K tok,基类91%/AnimatorSet92%/ValueAnimator66%/ObjectAnimator+SLA66%)。
裁定口径(用户):就事论事逐个解决,不搞一刀切;每个翻案点带 AOSP 形状+现状成因+翻案代价。
本文档=刀3/刀4 施工的对齐底账,呈用户/隔壁审后按档开工。

---

# 刀3:ValueAnimator + ObjectAnimator(含基类 notify* 家族)

## A. 翻案点(需用户裁,先呈)

### A1. clone 携带监听政策(born-clean vs AOSP 携带)★最大翻案
- **AOSP 形状**:Animator.clone 拷贝 mListeners/mPauseListeners(Animator.java:481-486),ValueAnimator.clone 拷贝 mUpdateListeners(java:1673-1675)
- **现状成因**:13h census 泄漏修复的主动偏离(valueanimator.cc:78-101 十四行注释堆自证);C++ 无 GC,拷贝携带的 listener 闭包若捕获短命对象→共享实例时双触发/悬垂
- **翻案代价**:依赖 born-clean 防泄漏的路径需逐一评估(缓存链 newInstance 后 removeAllListeners 是现役防线);若翻,SLA 侧 removeAllListeners(:58)恢复为精确 removeListener(AOSP java:148-149)
- **建议**:维持 born-clean,按"行为分歧"显式文档化+注释改为诚实标注(不再宣称"GC 等价");把拷贝清单与 java:1676-1692 复位清单逐行锚定(修复 cc:61/cc:83 重复 mReversing 笔误)

### A2. addListener/addUpdateListener 同一性去重臂
- **AOSP**:无条件 add(java:343-348/1019-1024),重复注册合法且双通知,removeListener 每次删一份(java:360)
- **现状**:11-05 attach-listener creep 修复的 std::find 去重;且 CallbackBase::operator== 比 functor 指针,复制的句柄去重有效、同一 lambda 重新赋值仍重复=半截补丁
- **翻案代价**:删去重臂后,依赖"重复 add 被吞"的现有调用方(若有)会收到双通知——需 grep 树内重复 add 点
- **建议**:删臂回归 AOSP(重复通知是 AOSP 语义);若确有防重需求,修正比较语义后保留并注释为有意识偏差

## B. 机械对齐(无需裁,按 AOSP 直接改)

| # | 项 | 现状 | AOSP 锚 |
|---|---|---|---|
| B1 | **mStartListenersCalled 影子字段** | valueanimator.h:41 遮蔽基类,两标志永不同步,pause() seek 臂失效 | Animator.java:102 单一字段;**删影子** |
| B2 | **notify* 家族回归基类** | 6 处复制粘贴快照派发循环散落 ValueAnimator | Animator.java:636-651 notifyListeners + :725-748 callOnList(mCachedList 复用);基类单点,删 6 份 |
| B3 | **endAnimation 尾段重构** | cc:619-633 复位内联+无门派发+二次检查 | java:1297-1322 头保留+completeEndAnimation(isReversing) 虚函数(Animator.java:702,AnimatorSet 可覆盖)+notifyEndListeners 门控(Animator.java:661-667) |
| B4 | **cancel() 补两臂** | cc:516-518 缺 mAnimationEndRequested 提前 return;cc:522 通知条件缺 mStartListenersCalled | java:1184-1187/:1192 |
| B5 | **end() 补提前返回臂** | cc:535-545 靠守卫硬吃 | java:1215-1218 consumePendingEndListeners(true) 再 return |
| B6 | **animateValue ON_UPDATE 触发门** | cc:829-838 无条件派发 | java:1665-1667 `mSeekFraction>=0 || mStartListenersCalled` |
| B7 | **notifyStartListeners 时序** | 先派发后置位 | Animator.java:653-659 先置位后派发(重入门) |
| B8 | **setValues 别名守卫+map 覆盖语义** | `&values!=&mValues` 防御+insert 首胜 | java:620 直拷;HashMap.put 后者覆盖(cc:213 改 insert_or_assign) |
| B9 | ObjectAnimator **animateValue 死防御块** | b68c22c902 永假条件残骸 | java:972-979 四行无守卫;整块删除 |
| B10 | ObjectAnimator **mTargetClass 死字段** | 全仓唯一引用=声明本身 | java:74-80 无此字段;直接删除 |
| B11 | ObjectAnimator **initAnimation 三段互锁** | :53 setupStartValue 补偿调用+PVH hasValue 守卫 | java:885 只调 setupSetterAndGetter;填充循环(java:818-857)移植回 PVH,守卫删除,三段一起解 |
| B12 | ObjectAnimator **拷贝构造漏拷 mPropertyName** | clone 后 getPropertyName 退化拼名 | java:986-990 全字段随行;拷贝清单补齐 |
| B13 | '//delete mProperty;' 注释残迹 | 误导后来者 | 删除 |
| B14 | getAnimatedValue 无值哨兵 | AnimateValue(0) 不可判空 | java:942-968 返回 null;轻分歧,文档化即可 |

## C. 大移植(工作量大,单独子刀)

| # | 项 | 说明 |
|---|---|---|
| C1 | **animateBasedOnPlayTime→animateValuesInRange 整函数重写** | 现状=android-26 旧语义;36 形态=java:1441-1483(两 notifyStart 臂/duration 截断/mStartDelay 双减/迭代号卫/收尾臂/>+异常/硬编码 false)——**刀4 AnimatorSet 边界走算法依赖它先行** |
| C2 | 缺失面补齐(按需逐个呈) | ofObject(evaluator)/setObjectValues/DurationScaleChangeListener 系(setDurationScale 丢通知臂)/setAnimationHandler+getAnimationHandler per-instance/completeEndAnimation 虚点/post-notify-end 子系统(sPostNotifyEndListenerEnabled 默认 false,AOSP 36 自己都关着——建议本轮只留接口不接线) |

---

# 刀4:AnimatorSet 整体重写(禁补丁区最后一战)

## A. 翻案点(需用户裁)

### A1. 子所有权:从"set 拥有一切"翻回 AOSP"set 从不删用户子"★结构性翻案
- **AOSP**:从不删 child(GC;AnimationHandler 引用保活);同一动画器塞两个 AnimatorSet=共享合法;内部 listener(java:194-203)靠 child 引用保 set 活(寿命方向与 CDROID 相反)
- **现状**:~AnimatorSet 五段 delete(cc:138-140 删一切收进来的,含用户子);mDummyListener 捕 this 靠"子必先亡于集合"才不悬垂
- **翻案代价**:子改 sp<Node 存 sp<Animator>>;mDummyListener 自捕获改 AOSP 寿命方向或令牌;**树内/App 的 AnimatorSet 使用面盘点**(谁 add 短命子)是前置(bc 已点名,数据随刀4 送审附)
- **建议**:翻(sp 化后共享合法,与 transition mOwnedAnimators 同构;不翻则共享双删雷永存)

### A2. clone 缺失字段(mStartDelay/mDuration/mInterpolator/mTotalDuration)
- AOSP super.clone() 全随行(java:1505-1584);CDROID 拷贝构造丢四字段,clone 带 delay 的 set 全部归零。**随 A1 重写一并修**(属对齐非翻案)

## B. 结构重写(按 AOSP 36 形态)

| # | 项 | 现状(补丁疤) | AOSP 形态 |
|---|---|---|---|
| B1 | **play() 返回值轻量化** | new Builder 永驻 mBuilders(:212-222,06bd21a40 为修自己泄漏引入;每次 play 一条,dtor 才清) | java:403-408 栈式瞬态 Builder(java:2201-2219 零存储);mBuilders 整个删除;波及面=animatedvectordrawable.cc:513+fastscroller.cc:852+playSequentially 内部(3 点,已盘) |
| B2 | **AnimationEvent 按值存** | Node*+堆 delete 循环(cc:1173-1174+dtor 段) | 事件=Node*+int,值存杀两个 delete 循环 |
| B3 | **SeekState 直接成员** | new/delete(cc:38/56/148) | 成员化杀三个点 |
| B4 | **边界走算法移植** | cc:577-643 ~30 行手卷 once-gate 模拟(162ad3565/13a134533/23e0808fc 三补丁堆) | 移植 36 五助手(findNextIndex java:898-906/animateSkipToEnds :908-978/animateValuesInRange :980-1018/ensureChildStartAndEndTimes :1020-1029/getStartAndEndTimes :1031-1042)+重写 animateBasedOnPlayTime 为边界走(java:859-890);模拟块/unfinishedNodes/丢掉的 INFINITE break 三者全消 |
| B5 | **live-list 迭代统一** | cancel/pause/resume/doAnimationFrame 四处 snapshot 拷贝(c18567d3d) vs startAnimation 一处 live 索引循环=一文件两习气 | java:1213/446-454 live 索引重读 size;四处统一(中walk 增子同帧可见=AOSP 语义) |
| B6 | **copy-ctor 疤痕清创** | 每步 4-8 行 bug 叙事+at() 响亮失败 | java:1568-1581 Map.get 容缺语义(find+fallback);注释收敛为单锚 java:1544-1582 |
| B7 | **DURATION_INFINITE 过滤臂** | cc:594-597 丢守卫无替身,INFINITE 节点被垃圾时间 pulse | java:918/951/1001 `mStartTime != DURATION_INFINITE` 过滤 |
| B8 | **sortAnimationEvents 稳定性** | std::sort 不稳定,同时刻同型事件换序 | java:1729 List.sort TimSort 稳定;改 stable_sort |
| B9 | **命名对齐 36** | getPlayTimeForNode/addDummyListener/mDummyListener(12 名) | getPlayTimeForNodeIncludingDelay(java:1331)/addAnimationEndListener(:1418)/mAnimationEndListener(:194) |
| B10 | toString | stub | java:1611-1620 逐 node dump+printChildCount(:1622-1648);低优先 |
| B11 | end()/cancel() 的 find() 无 end 检查解引用 | UB-if-absent | java:503/522 Map.get 大声失败;按 B6 get 语义统一 |

## C. 明确不做(记录在案)
- post-notify-end 子系统接线(sPostNotifyEndListenerEnabled):AOSP 36 默认 false 自己都关着——刀3 C2 只留接口
- endAnimation(fromLastFrame) 参数:同上,flag 缺省下行为等价(bc 审读已确认)
- Looper 检查臂:单线程移植合理豁免(审计原文)

---

## 施工序与验收
1. 刀3 先行(C1 重写是刀4 B4 的依赖);刀3 内序:B1 影子字段(真雷)→B2 notify* 基类化→B3-B8 机械→A1/A2 呈裁→B9-B13→C1
2. 刀4 前置:A1 使用面盘点数据(树内+apps 谁在 play 短命子)附送审
3. 每刀验收:全家族 pure 套件+vg 基线+验证矩阵 app(printerdemo/preferencedemo/deskclock/kaidu_ms7/hauswirt_63343/navdemo_transition)+navdemo(legacy 对照)
4. 逐函数对齐表随每笔提交(用户点名:节省使用者学习成本的杀器)
