# ARTEMIS × CDROID 使用文档 — AI Agent 驱动 CDROID 应用的部署与操作手册

> 适用范围:让 ARTEMIS(自主移动 AI agent 框架)把一台 Linux 服务器上的 CDROID 应用当成"Android 设备"来感知与操作 —— 全链含模型网关、agent 运行时、adb 设备端、app 内 helper 四层。
> 通俗版一句话:ARTEMIS 出脑子,adbd 扮安卓,CDROID 出屏幕,helper 出眼睛和手。
> 配套:[README.md](../README.md) 的 ARTEMIS agent loop 条目、[ChangeLog.md](../ChangeLog.md) V5.6.8、验收报告(`~/artemis-acceptance-report-20260923.md`)。
> 最后更新:2026-09-23,分支 `dev`(部分特性当时仍在工作树未提交,见 §9 提交状态快照)。

---

## 1. 总览与双门架构

```
智谱 GLM(团队网关,OpenAI 兼容 /v1)
  ├─ 文本主力: glm-5.3   ├─ 视觉(唯一收图): glm-4.5v   └─ 轻量: glm-5.2
        ↓
ARTEMIS daemon(admin_console,任务队列/trace/console)
        ↓ adb(自编译 adbd-for-linux,transport 名 emulator-5554)
  ├─ helper 门: adb forward → app 内 helper 应答器(协议 v2,进程内)
  │   /snapshot 语义树+截图、/action tap/swipe/type/keyevent…
  └─ argv 门(app 无关): `adb shell input …` / `adb shell screencap -p`
        ↓
CDROID app(X11/fb/DRM 后端,--artemis-helper --no-ime)
```

两门互不依赖,职责不同:

| 门 | 实现 | 强项 | 弱点 |
|---|---|---|---|
| **helper 门**(进程内) | `src/gui/app/artemishelper.{h,cc}`,app 启动时 `--artemis-helper` 拉起,HTTP 回环 | 语义级:a11y 树(uiautomator XML)+主 surface 直读截图+焦点框 setText,坐标恒准 | 依赖 app 活着 |
| **argv 门**(app 无关) | `src/cmds/` 的 `input`/`screencap` 二件 + `pm/settings/svc/wm/dumpsys/getprop` shim | app 挂死时仍可注入/截屏,诊断价值;ARTEMIS 全部探测命令由 shim 应答 | 无语义,纯像素/事件 |

`input` CLI 的注入顺序即两级门的串联:**先探 helper(18000..18999 窗口,`/ping` 验真),helper 应答则走 HTTP;否则回退 uinput 虚拟设备(需 `/dev/uinput` 写权限)**。

---

## 2. 组件清单

| 组件 | 位置 | 职责 |
|---|---|---|
| a11y helper 应答器 | `src/gui/app/artemishelper.{h,cc}` | 协议 v2:`/ping /snapshot /screenshot /dump* /action`,多窗快照,截图管线 |
| app 旗标 | `src/gui/core/app.cc` | `--artemis-helper/--no-ime/--shot-*/--helper-bind/--input-mode` |
| argv 双件 | `src/cmds/input/`、`src/cmds/screencap/` | 注入(helper 桥→uinput)与截屏(cdgraph→DRM→X11) |
| adb 面 shim | `src/cmds/{pm,settings,svc,wm,dumpsys,getprop,am}/` | 逐字节模仿 AOSP 对应命令的应答 |
| 图像编码 | `src/gui/codecs/imageencoder.{h,cc}` | `Bitmap.compress` 移植(JPEG/PNG) |
| ARTEMIS 运行时 | `~/artemis`(v1.29+) | agent 循环;9 文件本地补丁(直连覆盖/端口预言机/GLM 配置,见 §9) |
| adbd 设备端 | `~/research/android-adbd-for-linux` | 真 adbd 协议端;3 文件本地补丁(SIMPLE_AUTH、v2 auth 匹配) |
| MCP 桥 | `~/.claude.json` 注册 artemis MCP server | `mobile_run_task` 等工具进 IDE 会话 |

---

## 3. 从零搭建

### 3.1 构建 CDROID 与 shims

```bash
bash build.sh -p x64 -b Debug          # 一次性配置 → outX64-Debug/
cd outX64-Debug && make cdroid edittext -j44   # 增量;shims 随 cdroid 目产出
ls src/cmds/                           # am dumpsys getprop input pm screencap …(单层二进制)
```

### 3.2 编译并启动 adbd-for-linux

```bash
cd ~/research/android-adbd-for-linux && cd build && make -j8   # 需先注释 CMakeLists 的 cross.cmake
# 启动(环境三件套缺一不可):
export CDROID_DATA_DIR=/tmp/cdroid-artemis-test   # 数据根,与 app 侧一致
export SCREEN_SIZE=1280x720                       # app 屏幕尺寸,不带则崩
export PATH="/home/houzh/cdroidMaster/outX64-Debug/src/cmds:$PATH"   # shims 优先
export DISPLAY=localhost:14.0                     # X11 后端时;无 X 用 Xvfb :99
(setsid sg input -c "$PWD/adbd" > /tmp/adbd.log 2>&1 &)
adb connect localhost:5555; adb devices          # 出现 emulator-5554 device
```

`sg input` 为拿 input 组权限(uinput 直路);纯 helper 桥场景可不用。**SIMPLE_AUTH=1 补丁**跳过 RSA 握手,仅限回环开发环。

### 3.3 ARTEMIS 侧配置

1. **模型网关**(智谱团队网关,OpenAI 兼容):`~/artemis/.env` 配 `OPENAI_BASE_URL`(网关 `/v1`)与 `OPENAI_API_KEY`;改 `.env` 后**必须重连 MCP**(load_dotenv 不覆盖运行中进程的既有 env)。
2. **角色表** `~/artemis/config/artemis.jsonc`:`default → presets → nodes` 三层,每角色 `{provider:"openai", model, extra_body, fallback}`。要点:
   - **视觉角色必须 `glm-4.5v`**(该网关唯一收图的模型;4v-flash/4.6/4.7/5.x 带图一律 400):`operator/explorer/object_detector/video_analyzer/step_summarizer`,且各视觉节点 **fallback 也必须收图**;
   - **关思考链**省时约 4 倍:`"extra_body": {"thinking": {"type": "disabled"}}`(链路:jsonc → `config/llm.py` → `services/llm.py` → `llm/router.py` → `ChatOpenAI(extra_body=…)`);
   - 文本角色 `glm-5.3`(fallback `glm-5.2`)。
3. **MCP 注册**:`~/.claude.json` 的 mcpServers 加 artemis(指向 `~/artemis` 的 venv),重启会话加载。

---

## 4. 日常运行

### 4.1 启动链(顺序无硬性,三件都活即可)

```bash
# ① app(被测目标;文本类 UI 建议 png 截图档,见 §7)
DISPLAY=localhost:14.0 CDROID_DATA_DIR=/tmp/cdroid-artemis-test \
  (setsid outX64-Debug/apps/samples/edittext --artemis-helper --no-ime --shot-format png \
   > /tmp/app.log 2>&1 &)
# ② adbd(§3.2 配方)+ adb connect
# ③ 验证:helper 端口与协议
curl -s http://127.0.0.1:18888/ping        # success:true, protocol_version:2
outX64-Debug/src/cmds/input port           # 端口预言机:实际端口(多 app 时各占一行:input ports)
```

### 4.2 发任务

MCP 工具 `mobile_run_task(task_desc, model="Flash")` → 返回 `trace_id`;`mobile_manage_task(action="status")` 轮询;`mobile_inspect_trace` 逐步复盘(含每步截图)。Flash 适配确定性 UI 路径任务;explorer 深挖/持续监测/需 ADB 诊断用 Pro。

**E2E 参考量级**(清空+复原四编辑框任务,2026-09-23):PNG 档 **57s/9 轮**,JPEG 档 72.8s;单轮 ≈ 4-6s,其中模型推理占大头。

### 4.3 daemon 运维

- daemon = `apps.admin_console.server`(uvicorn),**detached**,MCP 退出不死;换端口先 `artemis stop -p <旧>` 清幽灵。
- 端口/host env:`ARTEMIS_DAEMON_PORT`(默认 8000)/`ARTEMIS_DAEMON_HOST`(默认 127.0.0.1),写 `.env` 有效。**雷:`artemis restart -H/-p` 不读 `.env`**,CLI 起必须显式给。
- 多副本:每实例独立 `ARTEMIS_DAEMON_PORT`,日志 `logs/daemon-{port}.log`;跨进程仅共享设备锁(同设备 FIFO 排队是设计)。
- 查活:`curl http://127.0.0.1:8000/api/system/readiness`(200=活)。
- 远程访问:路由器映射 `公网:58000 → 192.168.0.88:8000`,门卫是 **ufw(放行目标端口 8000,不是 58000)**;console 零鉴权,公网慎裸奔,更稳妥走 SSH 隧道 `ssh -N -L 8000:192.168.0.88:8000 houzh@<公网IP>`。
- **LAN 直连(免 adb forward)**:app `--helper-bind all` 绑 0.0.0.0,artemis 侧 env `ARTEMIS_HELPER_ENDPOINT=host[:port]`(不带端口默认 18888;多 app 用 `input port` 探到的实际口)→ attach 整体跳过 forward 机器。

---

## 5. App 旗标与 helper 协议

### 5.1 旗标表

| 旗标 | 默认 | 作用 |
|---|---|---|
| `--artemis-helper [PORT]` | 0(关) | 起进程内 helper;裸旗标=18888;被占则**升序取 18000..18999 首个空位**(实际口见日志与 `/ping` 的 `port` 字段) |
| `--no-ime` | false | 永不弹软键盘(盖屏+污染快照);文本输入走 `type`/ACTION_SET_TEXT |
| `--shot-quality N` | 80 | JPEG 质量 1-100(80=Java helper 同值) |
| `--shot-scale N` | 2 | 截图降采样分母(2=半幅,1=原生,域 1-8) |
| `--shot-format jpeg\|png` | jpeg | png=无损:文本 UI 体积反更小且 1px 光标可辨(§7) |
| `--helper-bind lo\|all` | lo | all=0.0.0.0 供可信内网直连(无鉴权,勿暴露公网) |

### 5.2 HTTP 端点(全部 loopback;`--helper-bind all` 时全网卡)

| 端点 | 方法 | 说明 |
|---|---|---|
| `/ping`(及 `/`) | GET | 握手;`auth_required:false` → 宿主跳过整个 token 握手 |
| `/snapshot` | GET | XML 树 + 截图;query:`fields=xml,elements,tree`(默认仅 xml)、`shot=0` 跳图(width/height 仍报屏幕尺寸) |
| `/screenshot` | GET | 按需单帧,裸 JPEG/PNG 字节(Content-Type 随 `--shot-format`) |
| `/dump_xml`、`/hierarchy.xml` | GET | 纯 uiautomator XML |
| `/dump`(及 `/hierarchy`) | GET | 全量(xml+elements+tree) |
| `/action`(及 `/rpc`) | POST | 命令执行,body=单 JSON 对象 |

多窗语义:每窗一个根节点(活动窗把 PopupWindow/IME 折叠成 3 节点树);深度 75/节点 8000 上限(AOSP 同值),触顶 `truncated:true`。**尺寸不变量:`/snapshot` 的 `width/height` 恒报屏幕物理尺寸,与 `--shot-scale` 无关** —— 宿主用它归一化元素 bounds(恒屏幕像素)与注入坐标,报缩放图尺寸会让所有坐标静默减半。HTTP keep-alive 空闲上限 **300s**(宿主 ping 探活的连接即后续请求的坐骑,10s 会掐断会话)。

### 5.3 `/action` 命令

| cmd | 字段 | 语义 |
|---|---|---|
| `tap` | `x,y` | 注入触点(60ms);随后收折 IME |
| `double_tap` / `long_press` | `x,y[,duration]` | 双击 / 长按(duration 钳 500-5000ms) |
| `swipe` | `x1,y1,x2,y2[,duration]` | duration 默认 300ms(钳 50-5000) |
| `type` | `text[,append]` | 焦点 TextView 整体替换/追加文本(setText,即 ACTION_SET_TEXT 折叠) |
| `clear` | — | `type("",false)` 等价 |
| `keyevent` | `code[,action,meta]` | `meta`=metaState 位随单事件透传(SHIFT=1/ALT=2/CTRL=0x1000);`action` 可 down/up 跨请求持键;**焦点编辑器上拦截 MOVE_HOME/END**(Selection 直达首/尾,防空框清空链把页面滚走) |
| `clipboard` | — | 恒失败(无 ClipboardManager) |
| `global` | `action` | back/home/recents/notifications/quick_settings/power_dialog/toggle_split_screen/lock_screen/take_screenshot |

---

## 6. 设备侧 CLI 参考

### 6.1 `input`(注入;坐标=绝对屏幕像素)

```
input tap <x> <y>            input swipe <x1> <y1> <x2> <y2> [ms]
input keyevent [--meta N] <code|NAME>     # --meta=CLI 位掩码(1=SHIFT,2=ALT,4=CTRL,8=META)
input keycombination <k1> <k2> [...]      # 末键=载荷,修饰键折 AOSP metaState(CTRL=0x1000)
input text <str…>           # %s 转义空格(同 adb)
input port / input ports    # 端口预言机:首个 / 全部存活 helper 口(多 app 核对归属)
```

路由:helper 优先(`127.0.0.1` 18888→18000..18999,`/ping` 应答 `success:true` 才算命中,防端口蹲踞诱饵);失败回退 uinput(`cdroid-virtual-ts/kb`,settle 400ms、写后 linger 300ms、首字符 100ms 宽限;`text` 仅映射 `a-z A-Z 0-9 空格 . 换行`,大写自动垫 SHIFT)。uinput 回退的 `keycombination/--meta` 是**近似**(uinput 无法逐事件带 metaState)。

### 6.2 `screencap`(PNG;app 无关)

`cdgraph(fb 显存直读)→ DRM KMS plane mmap → $DISPLAY 根窗` 三级;`-p` 出 stdout(adb exec-out 形态)。app 挂死时的诊断截屏用它。

### 6.3 adb 面 shim

ARTEMIS 的探测命令全由它们应答(格式逐字节对齐 AOSP 的 grep):`pm install`(APK-only 会话安装,数据根 `$CDROID_DATA_DIR`)、`settings get/put/delete/list`(`get` 未置键打 `null`)、`wm size/density`(报 `Physical size:`/恒 160 密度)、`dumpsys trust/package/power/window/activity`(`deviceLocked=false`、`mCurrentFocus=…` 等)、`svc power stayon`、`getprop`(SDK 28/Android 9 指纹)。

---

## 7. 性能与调优

**截图档位选择**(同一清空+复原任务,2026-09-23 实测):

| 档 | 单帧 | 任务耗时/轮数 | 结论 |
|---|---|---|---|
| PNG 640×360(2x 缩) | ~16.5KB | **57s / 9 轮** | 文本 UI 推荐:更小+无损+1px 光标可辨 |
| JPEG q80 640×360 | ~24KB | 72.8s / ~12 轮 | Java-helper 对齐档;照片类内容用它 |

- 单轮 ≈ 4-6s,模型推理为主;**关思考链**(`thinking disabled`)是最粗的杠杆(9.0→2.4s/轮)。
- `--shot-scale` 越小视觉 token 越少,但**纯目测坐标在"图≠屏"档位天然有偏** —— 元素定位链(树 bounds)不受影响,agent 应优先用元素 target。
- 任务创建(队列+attach+provision)有秒级固定成本;daemon 常驻预热是下一步优化项。

---

## 8. 排雷手册(症状 → 根因 → 解法)

| 症状 | 根因 | 解法 |
|---|---|---|
| `pgrep -x adbd` 找不到,但 adb 断连 | adbd 把 comm 改名 **"main thread"** | `ss -tlnp \| grep 5555` 看进程;按 §3.2 配方重启 |
| tap/type 通,keyevent/screencap 全废 | adbd 死了(helper 走 loopback 不经它) | 同上,重启 adbd |
| agent 点位恒偏 2×、清错框 | dims 上报了缩放图尺寸(旧 bug)或 `device_width` 被 wm-size/observation 双写源掰 | 已修(dims 恒报屏幕尺寸);升级后重跑 |
| 每步日志刷 `ChatGoogleGenerativeAI … API key required` | artemis `chunking.py` step_capsule 硬编 google 客户端 | 本地补丁已修(provider 感知);上游 PR 挂账 |
| agent 数错第 N 个编辑框 | a11y 树文档序乱(ChildListForAccessibility 三移植雷) | 已修(stable_sort+比较器);`17825a84d` |
| explorer 返回 ```json 围栏 → runner 楔死 | artemis 上游 pydantic 解析缺陷 | 挂账;重启该任务 |
| 换端口后 daemon 幽灵占口 | detached 进程不死 | `artemis stop -p <旧>`;`ss -tlnp` 复核 |
| 公网映射不通 | ufw 默认拒收 | `sudo ufw allow 8000/tcp`(目标端口,非映射端口) |
| console 实时屏黑屏 | adbd 无 `exec:` 通道 | 本地补丁:取帧回退 helper `GET /screenshot` |
| `pkill -f` 杀掉自家 shell / comm>15 字符打不中 | 匹配过宽 / 内核截断 | `pkill -x <截断名>`;adbd 用 `ss` 定位 |

---

## 9. 提交状态快照与挂账(2026-09-23)

**已提交(cdroidMaster dev)**:`3cd5a8bdf` shims / `c827dba69` cdlog→stderr / `f6f0e45d5` helper 应答器 / `2ea44c175` argv 双件 / `abeb59fda` cairomm 双释放 / `07bfa642b` agent loop 端到端 / `1711a9283` uinput v5 / `3ae894af6` 读循环零 sleep / `05b2fab49` input CLI 时序 / `f2bad337a` INJECTDEV 禁 kl / `4cc9da0dd` codecs+编码器。

**工作树未提交**:artemishelper 端口窗口 18000-18999+keep-alive 300s+dims 不变量+`--shot-format`;app.cc 旗标;input CLI 端口预言机;textview ctrl-A(onKeyShortcut)。

**~/artemis 本地补丁(9 文件,约 +264/-57)**:helper_manager 直连+端口预言机、chunking provider 修、router/llm extra_body、summarizer provider、console 取帧兜底、GLM 配置。**adbd-for-linux(3 文件)**:SIMPLE_AUTH=1、v2 auth 匹配、本机构建。两组均值得上游提 PR。

**挂账**:adbd `exec:` 通道;explorer json 围栏楔死;daemon 常驻预热;glm-4v-flash operator 试验;板卡 buildroot adbd;logcat shim。
