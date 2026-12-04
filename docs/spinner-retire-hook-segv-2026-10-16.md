# printerdemo --auto-test SIGSEGV:Spinner retire 钩子断裂(2026-10-16)

> 交接文件:根因分析 + 两侧修法 + 验证数据。框架侧修复由专门会话接手完成
> (`spinner.h/.cc` 单一事实源重构);本文同时记录 app 侧同类问题的全量扫描结论。

## 1. 症状

`printerdemo --auto-test`(Xvfb)点开 "More options" 菜单切走 HomeFragment 时
SIGSEGV。死栈(gdb 实抓):

```
#0  cdroid::ListPopupWindow::~ListPopupWindow (listpopupwindow.cc:94)
        mAdapter->unregisterDataSetObserver(mObserver);
#1  cdroid::Spinner::DropdownPopup::~DropdownPopup   (spinner.cc:599)
#3  cdroid::Spinner::~Spinner                        (spinner.cc:134)
...
#22 HomeFragment::~HomeFragment → FragmentManager::reclaimFragment
rdi = 0x555555d190b8(= 被释放的 DropDownAdapter wrap chunk;tcache fd 已覆写 vptr 槽)
```

## 2. 因果链(回归源 = `b7e89b96c`,10-16 09:11)

`b7e89b96c` 引入 wrap 所有权:Spinner 拥有 DropDownAdapter wrap,析构/换绑时
"先 retire 引用、再 delete wrap",依赖 `ListPopupWindow::retireAdapterReference`
契约(基类析构 94 行的观察者反注册不得穿过已删 wrap)。

断裂点:`Spinner::DropdownPopup` **遮蔽成员** `Adapter* mAdapter`(spinner.h 旧
:112)+ 其 `retireAdapterReference() override` 只清遮蔽成员,**不清基类
`ListPopupWindow::mAdapter`**。于是:

```
Spinner::~Spinner / Spinner::setAdapter:
  mPopup->retireAdapterReference()   → 只清派生遮蔽指针,基类成员仍指 wrap
  delete wrap                        → 基类成员变悬垂
  delete mPopup / setAdapter(new)    → 基类析构 94 行 / setAdapter 首行
                                       对悬垂 wrap 虚调用 → UAF/SEGV
```

**影响面:所有带 adapter 的 Spinner 的析构与换绑**(观察者已武装时必踩)。

### 为什么 CTS/valgrind 门没拦住

valgrind 自带分配器**不覆写 freed chunk 的用户数据**(无 tcache fd 写入),
虚表指针保持原值 → invalid-read 报告但进程不崩;而查泄门只卡
**definite leaks = 0**,UAF 读属于另一错误类,未入门。真 glibc 下 tcache
fd 覆写 vptr 槽 → 必 SEGV。教训:UAF 类缝要靠真跑(gdb/auto-test)暴露,
vg 门只保泄漏维度。

## 3. 修法

### 3.1 框架侧(专门会话已重构落盘,本会话验证)

- `src/gui/widget/spinner.h`:**删除遮蔽成员 `mAdapter`**,基类
  `ListPopupWindow::mAdapter` 作唯一事实源;`getAdapter()` 转发基类;
  retire 钩子 = 转发 `ListPopupWindow::retireAdapterReference()` 的 override
  (必须显式 override——`SpinnerPopup::retireAdapterReference` 是纯虚,
  using 声明带进来的基类非虚成员**不能**充当另一基类纯虚的 overrider,
  否则 DropdownPopup 抽象、`new` 处编译错,这是重构中途的一个坑)。
- `src/gui/widget/spinner.cc`:构造/点击回调/dtor/setAdapter 全部改走基类
  成员访问器。

### 3.2 app 侧(本会话,CTS 契约:adapter 要么活得比 view 久,要么趁活着解绑)

契约依据:`ListPopupWindow::~ListPopupWindow` 注释(OWNERSHIP CONTRACT)
+ CTS spinner 套件用法(fixture 自持 data adapter,teardown 先删 adapter
引用再删 Spinner)。

| app | 文件 | 问题 | 修法 |
|---|---|---|---|
| printerdemo | `home_fragment.cc` onDestroy | 主题重建路径 performDestroy 先跑、树还活着,却只置空句柄就 `delete mPrinterAdapter` → 垂死树里的 Spinner wrap 指向已删 data adapter | **先 `setAdapter(nullptr)` 活体解绑再删**(dtor 里的同款守护因此路径短路而无需改) |
| deskclock | `timerfragment.cc` dtor | purge 路径树比派生 dtor 体活得久,`delete mAdapter` 前无解绑 → ViewPager 析构 destroyItem 回调摸已删 adapter(同 app stopwatchfragment 是正确范式,唯独它漏) | `if (mViewPager != nullptr && getView() != nullptr) mViewPager->setAdapter(nullptr);`(`getView()` 在 onDestroyView 后为空 = 树已死的精确判据,防陈旧句柄) |
| deskclock | `cityselectionactivity.cc` dtor | Activity **is-a** Window(树根):dtor 体先删两个 data adapter,基类 Window 才销毁子树 → ListView/ACTV 析构摸已删 adapter | dtor 体先 `mCitiesList/mCitySearch->setAdapter(nullptr)` 再删(ACTV::setAdapter(nullptr) 空安全已核:反注册观察者+清 filter+popup 置空) |

### 3.3 扫描结论(无问题,免修)

- **widgetsDemo**:adapter 用 `view->setTag(id, adapter, deleter)` 锚定——随树销毁
  才删,等价 GC 语义,契约干净。
- **preferencedemo / weardemos**:无 adapter 用法。
- **printerdemo/scan_fragment.cc**:本就是契约干净版(dtor 守护解绑 + 句柄随
  onDestroyView 退休),是 home_fragment 修法的原型。
- deskclock 其余站点(stopwatch/alarm/ringtone):已全是"先 setAdapter(nullptr)
  再 delete"范式。
- 框架侧顺带核查:ListPopupWindow 其他子类(MenuPopupWindow 等)无遮蔽
  mAdapter/同款 retire 断裂面(menupopup 不自删 wrap,无此缝)。

## 4. 验证

| 项 | 结果 |
|---|---|
| `make cdroid/printerdemo/deskclock/widgetsDemo/preferencedemo/weardemos/gui_test` | 全绿(注:并行 make 会撞 libcdroid.so 原子发布,重跑即过) |
| spinner CTS 三套(`--gtest_filter='*Spinner*'`) | **19/19 绿** |
| printerdemo --auto-test(7 分钟档) | **115 PASS / 0 FAIL**,原崩溃点(第 2 步 More options)顺利越过,无 SIGSEGV |
| 5app × 15 分钟 auto-test 浸泡(printerdemo/deskclock/widgetsDemo/preferencedemo/weardemos) | 见 §5 |
| valgrind 30 分钟(printerdemo --auto-test) | 见 §5 |

## 5. 浸泡 / valgrind 数据

### 5.1 五 app × 15 分钟 auto-test 浸泡(修后,Xvfb 五屏并行,timeout 900s 预期刀口)

| app | PASS | FAIL | no-event | SEGV/abort/FATAL |
|---|---|---|---|---|
| printerdemo | 250 | 0 | 27 | 0 |
| deskclock | 238 | 0 | 37 | 0 |
| widgetsDemo | 309 | 0 | 0 | 0 |
| preferencedemo | 270 | 0 | 21 | 0 |
| weardemos | 103 | 0 | 0 | 0 |
| **合计** | **1170** | **0** | 85 | **0** |

### 5.2 valgrind 30 分钟(printerdemo --auto-test,timeout 1800s 刀口)

| 指标 | 值 | 判定 |
|---|---|---|
| Invalid read / Invalid write | **0 / 0** | UAF 维度全净(修前该缝在 vg 下也会报 Invalid read,现 0 = 缝真死) |
| Uninitialised | 0 | 净 |
| definitely lost | 256B / 1 块 + indirect 97B / 4 块 | **cairo/fontconfig 内部**(FcPatternDuplicate←cairo_ft toy font face),与 1001 时代 "vg 5app 终验 256B=cairo稳" 同签名,已裁定的第三方背景,非门项 |
| 本代码产生的 definite | **0** | 过门 |
| auto-test 进度(vg 慢速) | 52 PASS / 0 FAIL,越原崩溃点 | 过 |

**结论:两侧修法(框架 f013dca49 单一事实源 + app ab1a39237 解绑先行)在 15 分钟五 app 浸泡与 30 分钟 valgrind 双门下全绿。**

## 6. 残余风险 / 后续

1. Spinner wrap 语义已两波变动(b7e89b96c → 单一事实源重构),建议专门会话
   在重构落库时给 `Spinner::setAdapter` 换绑路径补一条 CTS 断言
   (set→set→teardown 全链),把本缝钉死在门内。
2. UAF 类错误 valgrind 门不卡(gate 只看 definite leaks):auto-test 真跑
   (glibc)仍是 UAF 的唯一门,建议保留 5app soak 为框架改动的常规验证步。
3. printerdemo HomeFragment onDestroy 解绑依赖框架的 `setAdapter(nullptr)`
   路径本身不穿过已删 wrap——该前提由框架侧 retire 修法保证,两侧修法
   互为前置,缺一仍崩(即:只修 app 不修框架,onDestroy 解绑在旧缝上同样
   UAF;只修框架不修 app,data-adapter 先死仍炸 wrap 的反注册)。
