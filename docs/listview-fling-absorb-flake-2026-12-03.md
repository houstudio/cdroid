# ListView 边缘吸收(absorb)偶发失败的分子账(2026-12-03)

对象:`ListViewCts.FlingWhileStretchedTop` / `FlingWhileStretchedBottom` 在 VM 上低概率(约 1/15)
变红,本机(88 核)反复跑不复现。本文把已确认的证据、三套互相独立的失败机制、AOSP 对照结论、
验证方法与仍未落地的部分整理成一份可交接的账。

> 结论先行:**这不是一个 bug,是三种不同故障被同一个断言(吸收到了速度)收拢成一条红**。
> 其中框架侧与 android-36 逐行一致;两个测试侧前提没被守住,一个断言过强。

---

## 1. 现象与三份现场

| # | 现场 | 关键数据 | 归属 |
|---|---|---|---|
| A | 最初 VM 报错 | `Expected: onAbsorbVelocity > 0, actual: -535` | 机制 C(符号) |
| B | 加诊断后 VM | `absorb never arrived: distance=0 finished=true firstVisible=4 scrollY=0` | 机制 A(前提丢失) |
| C | 慢速注入实验 | 等满 20s,pumpUntil 超时,absorb 一次都没来 | 机制 B/A 的极端形态 |

三份现场的共同点:断言写的是"吸收到了正速度",但实际失败点分别落在
**没进吸收分支**(A/B)、**进了但值是负的**(C)。

---

## 2. onAbsorb 的三条触发链(以 `src/gui/widget/abslistview.cc` 为坐标)

### 路径 1:UP 同步臂(唯一不依赖帧的路径)

```cpp
// AbsListView::onTouchUp -> case TOUCH_MODE_SCROLL
mVelocityTracker->computeCurrentVelocity(1000, mMaximumVelocity);
const int initialVelocity = mVelocityTracker->getYVelocity(mActivePointerId) * mVelocityScale;
bool flingVelocity = std::abs(initialVelocity) > mMinimumVelocity;
if (flingVelocity && !mEdgeGlowTop->isFinished()) {
    if (shouldAbsorb(mEdgeGlowTop, initialVelocity)) {   // 正速度无条件 true
        mEdgeGlowTop->onAbsorb(initialVelocity);         // ← 同步,不经过任何帧
    } else { mFlingRunnable->start(-initialVelocity); }
}
```

要点:`shouldAbsorb` 对 **velocity > 0 直接返回 true**(AOSP 同形),所以只要
UP 时刻 `mEdgeGlowTop` 还活着且速度为正,**一定**是正值吸收。本机稳定复现到的
`vel=8000/单次调用`就是这条。

### 路径 2:UP 进 fling,靠帧撞边

```cpp
// FlingRunnable::run -> TOUCH_MODE_FLING
const bool atEdge = mLV->trackMotionScroll(delta, delta);
const bool atEnd  = atEdge && (delta != 0);
if (atEnd) {
    mLV->overScrollBy(0, overshoot, ...);
    if (more) { edgeReached(delta); }   // ← 唯一的边缘通知入口
    break;                              // ← 之后不再 postOnAnimation
}
```

`more = mScroller->computeScrollOffset()`。**一次超长帧**会把整个 fling 折叠成一步:
`y` 直接到终点、`more == false`,于是 `atEnd` 为真但 `edgeReached` 被跳过,`break`
后不再排帧 —— fling 就地死亡,**absorb 永远不来**(不是迟到)。对应现场 C 的 20s 空等。

### 路径 3:UP 进 overfling

`TOUCH_MODE_OVERFLING` 帧里过边只有 `start(velocity)` 或 `startSpringback()`,
**没有 edgeReached / onAbsorb**。若 `|v| ≤ mMinimumVelocity`,直接 springback,
吸收一次都不会发生 —— 这是 AOSP 语义(慢速抬手本来就不该吸收)。

---

## 3. 三套机制的定性

### 机制 A:前提丢失 —— 手势没把边缘拉起来(现场 B)

`distance=0 && finished=true` 说明边缘全程 IDLE;`firstVisible=4` 说明那 300px
被当成**滚动**消费掉了。于是 UP 时 `!isFinished()` 为假,`shouldAbsorb` 根本没被调用。

两种成因都需要在 VM 上区分:
1. DOWN 时列表不在顶部(前序状态污染 / `showOnlyStretch` 只等 `childCount>0`,慢机上布局未稳);
2. 注入坐标被窗口变换/方向翻转,拖拽实际上变成了反向滚动。

判据:看 `CDROID_FLING_TRACE` 的第一行 `down ... first=?`。非 0 即成因 1。

### 机制 B:帧塌陷 —— `if (more)` 守卫吞掉边缘通知(现场 C)

见路径 2。属于 AOSP 原样代码,**不是移植错误**;但在主循环卡顿的机器上,
"吸收"这件事变成了对帧时机的依赖。需要产品裁定才能偏离 AOSP。

注意:即便把守卫改成 `if (atEdge) edgeReached(delta)`,scroller 已结束时
`getCurrVelocity()` 返回 0,吸收到的是 0,断言依然不成立 —— 偏离 AOSP 也救不了语义。

### 机制 C:符号 —— 两条臂给出的速度本就不同号(现场 A)

| 臂 | 传入值 | 符号 |
|---|---|---|
| UP 同步臂 | tracker 的带符号 Y 速度 | 手势向下为正 |
| fling 撞边臂 | `mScroller.getCurrVelocity()` | 顶部为负(滚动方向) |

而 `EdgeEffect::onAbsorb` 的 **STRETCH 分支保号**(`mVelocity = velocity * 13.f`),
只有 GLOW 分支才 `std::abs`(android-36 `EdgeEffect.java` 同形)。
所以 −535 是"fling 臂送来的、方向朝上的速度",不是错值。

**结论:断言 `> 0` 过强**,它事实上在断言"走的是 UP 同步臂"。

---

## 4. 与 android-36 的逐行对照

| 位置 | port | AOSP | 判定 |
|---|---|---|---|
| UP 的 SCROLL 分支结构 | 三条 arm + 尾部 `onRelease/invalidate/recycle` | AbsListView.java:4290-4340 | 1:1 |
| `shouldAbsorb` | 正速度直 true,否则比 fling 距离与边缘距离 | :4416-4432 | 1:1 |
| `edgeReached` | `notifyVerticalEdgeReached` + `onAbsorb(getCurrVelocity())` | :5032-5050 | 1:1 |
| `FlingRunnable.run` 的 `if (more)` 守卫 | 有 | :5163-5166 | 1:1 |
| `OverScroller::getCurrVelocity` | `hypot(x,y)` 恒非负 | :190 | 1:1 |
| `EdgeEffect::onAbsorb` STRETCH 保号 / GLOW 取 abs | 同 | 同 | 1:1 |
| `contentBottom` 的 padding 字段 | **曾用 `.width`(右 padding)** | `.bottom` | **已修(提交 022f8771b)** |
| `inList` 判据 | 曾直读 `.width` 槽 | `.right` | **已改写走访问器(同提交)** |

### 附:padding 槽位陷阱(值得单独记账)

`AbsListView` 在 `onMeasure` 里按字段直写 `mListPadding`:

```cpp
listPadding.left  = ...mPaddingLeft;
listPadding.top   = ...mPaddingTop;
listPadding.width = ...mPaddingRight;   // width 槽装的是 RIGHT
listPadding.height= ...mPaddingBottom;  // height 槽装的是 BOTTOM
```

`.width` 读出来是右 padding、`.height` 是底 padding,字段名骗人。
本文件已逐点核对:只有 `contentBottom` 一处读错(已修);其余 `.height` 都用于底、
`.width` 只出现在 `getListPaddingRight()` 和(已改写前的)`inList`。
**其它持有同类 padding 结构的类值得单独扫一遍。**

---

## 5. 测试侧已落的改动(`tests/gui/widget/listview_cts_tests.cc`,未提交)

1. **事件时间戳严格递增**:`uptimeMillis()` 是毫秒粒度,快拖会把两个采样压进同一 tick;
   dt=0 会让 `VelocityTracker` 的 LSQ 臂跳过采样、impulse 臂返回 0。
2. **分帧推进**:`pumpFrames(6,16)` 替代一次长泵,避免把 fling 折叠成"已结束"的一步。
3. **`flingGesturePulling`**:4 个 MOVE 后若 `distance <= 0`,沿同方向补 MOVE(最多 8 步)
   直到拉伸登记,再从延长点 UP —— 直接对冲"行程被滚动吃掉"的前提丢失。
4. **失败诊断流**:`ASSERT_GT(onAbsorbCalls,0)` 带上 `distance/finished/firstVisible/scrollY`。
5. **速度断言改为 `ASSERT_NE(...,0)`**,并写明两条臂的 AOSP 依据。
6. **按需时间线探针**:`CDROID_FLING_TRACE=1` 时逐注入点打印
   `FLING_TRACE <tag> i=.. x=.. y=.. dist=.. finished=.. first=.. scrollY=..`;默认关闭。

框架侧只有一个已提交的改动:`022f8771b`(padding 两处)。

---

## 6. 复现与验证方法

### 本机(复现失败,记录在此以免重复劳动)

| 手段 | 结果 |
|---|---|
| 24 个 `yes` 抢核 × 12 轮 | 12/12 通过,`vel=8000` |
| runner 与燃烧器同钉 2 核(`taskset -c 0,1`)× 8 轮 | 8/8 通过 |
| `valgrind --tool=none` × 3 | 3/3 通过 |
| `ListViewCts.*` 全套 × N | 全绿 |

**本机不具备复现条件**,继续在本机堆次数没有意义。

### VM(唯一可复现环境)

```bash
cd <vm>/outX64-Debug
for i in $(seq 1 200); do
  CDROID_FLING_TRACE=1 DISPLAY=:50 timeout 120 ./tests/gui/gui_test \
      --gtest_filter=ListViewCts.FlingWhileStretchedTop > /tmp/fl_$i.log 2>&1 \
    || { echo "FAILED at run $i"; cp /tmp/fl_$i.log /tmp/fl_fail.log; break; }
done
```

判读:

| 失败形态 | 读法 | 归属 |
|---|---|---|
| `down ... first=<非0>` | 手势开始时不在顶 | 机制 A-1 |
| `dist` 全 0(含 extra 补拖) | 注入被当滚动/方向反了 | 机制 A-2 |
| `preup ... finished=1` | UP 前边缘已退 | 机制 B |
| `onAbsorbVelocity < 0` | 走的是 fling 撞边臂 | 机制 C |

### 统计口径

按基线 p≈1/15:12 次全过在"完全没修"时也有 `(14/15)^12≈44%` 概率出现,
**不足以证明修好**。要 95% 置信认为 p 已低于 1/15,需约 45 次全过
(rule of three `3/p`);想证到 1/20、1/50 分别约 60、150 次。

---

## 7. 未决项(需裁定)

1. **`if (more) edgeReached(delta)` 是否偏离 AOSP**:改了能保证"边缘一定被通知",
   但速度是 0,断言仍不成立;真正的语义保证只在 UP 同步臂。建议**不动框架**,
   把确定性做在测试的前置条件上。
2. **`showOnlyStretch` 的等待条件**:只等 `width==90 && childCount>0`,
   慢机上列表可能还没稳在顶部。可加 `getFirstVisiblePosition()==0` 的等待与断言。
3. **padding 槽位命名的树级排查**:`width` 槽存右 padding 的约定埋在 `onMeasure`,
   建议给 `CRect` 补 `right()/bottom()` 访问器或在注释里显式标注,防止再现。
4. **VM 与本机的环境差异**:窗口变换(方向/偏移)是否会让注入坐标反向,尚无证据;
   时间线探针的第一行 `down` 就能定案。

---

## 8. 时间线

- 12-02 白天:门在 `TabWidgetCts.AddAdapterView` 崩(另案,增量构建不一致,已闭环)。
- 12-02 late:VM 报 `-535` → 定位两条 absorb 臂的符号差异(机制 C)。
- 12-03 凌晨:加诊断 → 现场 B(`distance=0/firstVisible=4`)→ 定位前提丢失(机制 A)。
- 12-03 上午:分帧、补行程、时间线探针落地;框架 padding 两处修复提交 `022f8771b`。
- 待办:VM 200 轮循环 + 探针定案;`showOnlyStretch` 前提加固。
