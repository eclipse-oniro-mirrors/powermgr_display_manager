# display_manager API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见 docs/knowledge/（docs/knowledge/ 存在（含 architecture/business-context/coding-standards/glossary/Entity/Technology）），本页聚焦"对外契约"。

> 源码基线：`dd31957bee9dfd11e04c01a9e07fef38de0fc867`。API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。
>
> 命名空间说明：接口与多数类型在 `OHOS.DisplayPowerMgr`；4个回调的 IPC 码枚举位于 `OHOS.PowerMgr`（`display_power_callback_ipc_interface_code.h`、`display_brightness_callback_ipc_interface_code.h`）或 `OHOS.DisplayPowerMgr`（`display_brightness_listener_ipc_interface_code.h`、`multi_screen_display_state_callback_ipc_interface_code.h`），命名空间不统一，引用时按各头文件实际为准。

## DisplayPowerMgr Inner API（DisplayPowerMgrClient）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/interfaces/inner_api/native/include/display_power_mgr_client.h`（libdisplaymgr，innerapi platformsdk，安装目录 platformsdk） |
| 关键方法 | `bool SetDisplayState(DisplayState state, PowerMgr::StateChangeReason reason, uint32_t id)` — 设置显示状态（头注释标注"For PowerMgrService only"）；`bool SetScreenDisplayState(uint64_t screenId, DisplayState status, uint32_t reason)` — 按 screenId 设置屏幕状态；`bool SetBrightness(uint32_t value, uint32_t displayId, bool continuous)` — 设置亮度；`bool OverrideBrightness(uint32_t value, uint32_t displayId, uint32_t duration)` — 临时覆盖亮度；`bool RestoreBrightness(uint32_t displayId, uint32_t duration)` — 恢复覆盖前亮度；`bool DiscountBrightness(double discount, uint32_t displayId)` — 亮度折扣；`bool BoostBrightness(int32_t timeoutMs, uint32_t displayId)` — 亮度增强（保亮）；`bool CancelBoostBrightness(uint32_t displayId)` — 取消增强；`bool AutoAdjustBrightness(bool enable)`/`bool IsAutoAdjustBrightness()` — 自动亮度开关；`uint32_t GetBrightness(uint32_t displayId)`/`GetDefaultBrightness`/`GetMaxBrightness`/`GetMinBrightness` — 亮度查询；`uint32_t GetDeviceBrightness(uint32_t displayId, bool useHbm)` — 设备级亮度（含 HBM）；`bool RegisterCallback(sptr<IDisplayPowerCallback> callback)` — 注册状态变化回调；`uint32_t SetLightBrightnessThreshold(std::vector<int32_t> threshold, sptr<IDisplayBrightnessCallback> callback)` — 注册亮度阈值回调；`int32_t RegisterDataChangeListener`/`UnregisterDataChangeListener` — 亮度数据变化监听注册/注销；`bool SetMaxBrightness(double value, uint32_t enterTestMode)`/`SetMaxBrightnessNit` — 设置最大亮度上限；`bool SetScreenOnBrightness()` — 设置亮屏亮度；`void WaitDimmingDone()` — 等待渐灭完成；`bool SetCoordinated(bool coordinated, uint32_t displayId)` — 协同显示；`std::string RunJsonCommand(const std::string& request)` — JSON 命令通道；`DisplayErrors GetError()` — 取上次错误；`int NotifyBrightnessManagerScreenPowerStatus(uint32_t displayId, uint32_t status)` — 通知亮度管理器屏幕电源状态；`DisplayErrors SetScreenPowerOffStrategy(PowerOffStrategy strategy, PowerMgr::StateChangeReason reason)` — 关屏策略（条件编译 `ENABLE_SCREEN_POWER_OFF_STRATEGY`） |
| 数据类型 | `DisplayState`（`display_power_info.h`：DISPLAY_OFF/DIM/ON/SUSPEND/DELAY_OFF/DOZE/DOZE_SUSPEND/UNKNOWN）；`PowerOffStrategy`（STRATEGY_ALL/STRATEGY_SPECIFIC/STRATEGY_UNKNOWN）；`DisplayErrors`（`display_mgr_errors.h`）；`DisplayDataChangeListenerType`（IDL 生成，见 SA IPC 组）；亮度边界常量 `BRIGHTNESS_OFF=0`/`BRIGHTNESS_DEFAULT=102`/`BRIGHTNESS_MAX=255`/`BRIGHTNESS_MIN=1`、`INVALID_DISPLAY_ID=-1`、`DEFAULT_MAIN_DISPLAY_ID=0` |
| 获取方式 | `DisplayPowerMgrClient::GetInstance()`（`DelayedRefSingleton`，单例）；内部 `GetProxy()` 经 samgr 取 SA 3308 代理并挂死亡通知 `DisplayDeathRecipient` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 进程内客户端封装：方法经 Proxy 封 IPC 调 SA 3308；返回 `bool` 多为"受理结果"——亮度类操作（Override/Boost/Discount）受理成功后实际亮度经渐变动效异步到达，`GetBrightness` 返回当前目标值而非设备实时值；`GetDeviceBrightness` 才反映设备级（含 HBM）实时值 |
| 典型调用流程 | 取单例 → GetProxy() 取代理（死亡时 OnRemoteDied 清空 proxy_ 待下次重建）→ 封包 IPC → Stub 校验后分发 service → 同步返回 bool/out 参数；错误码经 `lastError_` 暂存，`GetError()` 读取 |
| 前置条件 | SA 3308 已由 powermgr 进程承载并注册（`state_manager/sa_profile/3308.json` run-on-create）；调用方链接 libdisplaymgr；`SetDisplayState` 仅供 PowerMgrService |
| 后置状态 | 亮度覆盖/增强改变 `BrightnessService` 内部 overridden/boosted 标志与目标亮度；回调注册写入 service `callback_`（状态回调为单例，后注册覆盖先注册） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | IPC 入口在 service Stub 侧校验（依赖 `power_manager:power_permission`）；亮度上限/测试模式接口（`SetMaxBrightness` enterTestMode）含测试模式分支；具体权限宏以 Stub 实现为准（待核实： Stub 内 NativeToken/AccessToken 校验清单未在头文件声明） |
| 错误码 | `display_mgr_errors.h`：`DisplayErrors`（ERR_OK=0、ERR_PERMISSION_DENIED=201、ERR_SYSTEM_API_DENIED=202、ERR_PARAM_INVALID=401、ERR_CONNECTION_FAIL=4700101、ERR_STATE_CHANGE_FAILED=4700102、ERR_REGISTRATION_FAILED=4700103）；内部 `E_*`（E_WRITE_PARCEL_ERROR 等，offset SUBSYS_POWERMNG/DISPLAY_MODULE_TYPE_SERVICE）经 `GetError()` 返回 |
| 线程与并发 | `mutex_` 保护 `GetProxy()`；`lastError_` 非原子（多线程并发写同一客户端实例的 lastError_ 有竞态，调用方应避免共享单例并发写或自行串行化） |
| 容量与配额 | 亮度值域 1–255（`BRIGHTNESS_MIN`/`BRIGHTNESS_MAX`，与 `display.para` 的 const 一致）；折扣 `DISCOUNT_MIN=0.01`/`DISCOUNT_MAX=1.00`（service 侧）；渐变默认 duration=500ms（OverrideBrightness/RestoreBrightness 默认参数） |
| 稳定性等级 | innerapi platformsdk，自由演进但需保持 platformsdk 兼容；详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | samgr（SA 3308 查询）、ipc、power_manager（`power_state_machine_info.h` 的 `StateChangeReason`、`powermgr_client`、`power_permission`）；`idisplay_power_mgr.h`/`display_power_mgr_proxy.h`/`display_power_mgr_stub.h` 由 IDL 生成（不在源码树） |
| 下游影响 | 调用改变显示电源状态与亮度，触发 `IDisplayPowerCallback` 状态广播、HiSysEvent（SCREEN_STATE/BRIGHTNESS_NIT）、屏幕控制器动作 |
| 平级关联 | `BrightnessManager`/`BrightnessService`（service 侧实际执行者）；NAPI `Brightness` 经此客户端转发；与 power_manager 的 `PowerMgrClient` 协同（SetDisplayState 专供其调用） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/interfaces/inner_api/native/include/display_power_mgr_client.h` |
| 实现入口 | `state_manager/frameworks/native/display_power_mgr_client.cpp`；Proxy 为 IDL 生成 `display_power_mgr_proxy.cpp`（构建产物） |
| IPC接口码/协议 | IDL：`state_manager/service/IDisplayPowerMgr.idl`（见 SA IPC 组） |
| 测试参考 | `state_manager/test/unittest/src/display_service_test.cpp`、`state_manager/test/unittest/src/display_power_mgr_brightness_test.cpp`、`state_manager/test/unittest/src/mock_display_client_test.cpp` |

## DisplayPowerMgr SA IPC（IDisplayPowerMgr IDL）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | IDL：`state_manager/service/IDisplayPowerMgr.idl`、`state_manager/service/DisplayPowerMgrIdlTypes.idl`；经 `idl_gen_interface("displaymgr_interface")` 生成 Proxy/Stub 与 `display_power_mgr_interface_code.h`（构建产物，不在源码树）；Stub 编入 `displaymgr_stub`、`displaymgrservice` |
| 关键方法 | 41个方法，与 Inner API 一一对应：`SetDisplayState`[ipccode 0]、`GetDisplayState`、`GetDisplayIds`、`GetMainDisplayId`、`SetBrightness`、`DiscountBrightness`、`OverrideBrightness`、`OverrideDisplayOffDelay`、`RestoreBrightness`、`GetBrightness`、`GetDefaultBrightness`、`GetMaxBrightness`、`GetMinBrightness`、`AdjustBrightness`、`AutoAdjustBrightness`、`IsAutoAdjustBrightness`、`RegisterCallback`、`BoostBrightness`、`CancelBoostBrightness`、`GetDeviceBrightness`、`SetCoordinated`、`SetLightBrightnessThreshold`[ipccode 21]、`RunJsonCommand`、`RegisterDataChangeListener`、`UnregisterDataChangeListener`、`SetMaxBrightness`、`SetMaxBrightnessNit`、`NotifyScreenPowerStatus`、`SetScreenOnBrightness`、`WaitDimmingDone`、`SetScreenDisplayState`、`SetScreenPowerOffStrategy`、`GetFeatureSupport`、`SetForcedBrightness`、`UpdateScreenPowerState`、`SetSceneMode`、`SetMultiScreenDisplayState`、`GetMultiScreenDisplayState`、`GetAllMultiScreenDisplayState`、`RegisterMultiScreenDisplayStateCallback`、`UnregisterMultiScreenDisplayStateCallback` |
| 数据类型 | `DisplayDataChangeListenerType`（`DisplayPowerMgrIdlTypes.idl`：LIGHT_OR_BRIGHTNESS_FOR_APS=0、STABLE_LUX=1、FORCE_EXIT_OVERRIDDEN_MODE=2、BRIGHTNESS_FOR_UI=3、BRIGHTNESS_TARGET=4、FACE_DETECTION_STATE=5、BRIGHTNESS_SLIDER=6、FORCE_ENTER_CONSTANT_MODE=7、AUTO_ADJUST_SWITCH=8）；回调 broker：`IDisplayPowerCallback`、`IDisplayBrightnessCallback`、`IDisplayBrightnessListener`、`IMultiScreenDisplayStateCallback`；`IRemoteObject`（`SetScreenPowerOffStrategy` 的 token） |
| 获取方式 | 不直接获取；客户端经 `DisplayPowerMgrClient` 间接调用；SA 3308 由 samgr 在 powermgr 进程按 `state_manager/sa_profile/3308.json` 加载 `libdisplaymgrservice.z.so` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 跨进程契约：`[out]` 参数为返回值（如 `bResult`、`retCode`、`brightness`）；`SetBrightness` 同时回 `bResult`（受理）与 `retCode`（错误码）；`SetScreenPowerOffStrategy` 带 `IRemoteObject token` 用于调用方死亡时自动撤销策略 |
| 典型调用流程 | Proxy 封包 → MessageParcel 序列化 → Stub `OnRemoteRequest` 按接口码分发 → `DisplayPowerMgrService` 实现 → 回写 out 参数 |
| 前置条件 | SA 3308 已注册；调用方持有有效 Proxy |
| 后置状态 | 与 Inner API 同（状态/亮度变更、回调注册、事件上报） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | Stub 侧 `power_manager:power_permission`；具体每个交易的权限校验以 `DisplayPowerMgrStub` 实现为准（待核实：逐方法权限清单） |
| 错误码 | out `retCode`/`int32_t result` 返回 `DisplayErrors` 或 service 内部码；`E_INNER_ERR` 等 |
| 线程与并发 | service 用 `FFRTQueue`（`queue_`）调度；`mutex_` 保护状态字段；`std::once_flag initFlag_` 保证 `Init()` 单次 |
| 容量与配额 | `MAX_PARAMS_LENGTH=4096`（`RunJsonCommand` 等字符串参数上限） |
| 稳定性等级 | IPC 接口码冻结：禁删改重排，新码只追加；显式锚点 0/21 不可变 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `idl_tool` 构建框架；safwk/samgr（SA 承载） |
| 下游影响 | 4类回调的触发源；brightness_manager 状态机驱动 |
| 平级关联 | 4类回调 IPC（状态/阈值/监听/多屏状态）共享 SA 3308 但接口码独立 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/service/IDisplayPowerMgr.idl`、`state_manager/service/DisplayPowerMgrIdlTypes.idl` |
| 实现入口 | Stub：`state_manager/service/native/src/display_power_mgr_service.cpp`（`DisplayPowerMgrService`）；Proxy：IDL 生成 `display_power_mgr_proxy.cpp` |
| IPC接口码/协议 | IDL 生成 `display_power_mgr_interface_code.h`（构建产物）；显式锚点 `SetDisplayState=0`、`SetLightBrightnessThreshold=21`，其余按声明顺序自动编号 |
| 测试参考 | `state_manager/test/unittest/src/display_power_mgr_service_test.cpp`；fuzz：`state_manager/test/fuzztest/` 下各方法独立 fuzzer（如 `setbrightness_fuzzer`、`overridebrightness_fuzzer`、`runjsoncommand_fuzzer`） |

## 显示状态变化回调（IDisplayPowerCallback）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/interfaces/inner_api/native/include/idisplay_power_callback.h`（libdisplaymgr）；Stub：`state_manager/interfaces/inner_api/native/include/display_power_callback_stub.h` |
| 关键方法 | `void OnDisplayStateChanged(uint32_t displayId, DisplayState state, uint32_t reason)` — 显示状态变化通知 |
| 数据类型 | `DisplayState`（`display_power_info.h`）；接口描述符 `u"ohos.powermgr.IDisplayPowerCallback"` |
| 获取方式 | 消费方继承 `DisplayPowerCallbackStub` 实现 `OnDisplayStateChanged`，实例化后经 `DisplayPowerMgrClient::RegisterCallback` 注册到 service |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | service→客户端单向通知；状态变化由 `DisplayPowerMgrService::NotifyStateChangeCallback` 触发 |
| 典型调用流程 | service 状态变更 → 遍历 `callback_` → Proxy `OnDisplayStateChanged` IPC → 消费方 Stub 回调 |
| 前置条件 | 已 `RegisterCallback`；回调对象存活 |
| 后置状态 | 无（纯通知） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 回调注册受 service Stub 权限校验约束 |
| 错误码 | 无返回值；service 侧 `CallbackDeathRecipient` 监听回调对象死亡并清理 |
| 线程与并发 | 回调在 service FFRT 线程或 IPC 线程触发；`callbackMutex_` 保护死亡清理 |
| 容量与配额 | service `callback_` 为单例（后注册覆盖先注册，仅一个状态回调槽） |
| 稳定性等级 | IPC 码冻结：`ON_DISPLAY_STATE_CHANGED=0` 不可变 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `DisplayPowerMgrService::NotifyStateChangeCallback` |
| 下游影响 | 消费方据此联动（如 power_manager 状态机、window_manager） |
| 平级关联 | `IDisplayBrightnessCallback`（亮度阈值）、`IDisplayBrightnessListener`（数据变化）——同为 SA 3308 回调但语义不同 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/interfaces/inner_api/native/include/idisplay_power_callback.h` |
| 实现入口 | Stub：`state_manager/service/zidl/src/display_power_callback_stub.cpp`；Proxy：`state_manager/service/zidl/src/display_power_callback_proxy.cpp` |
| IPC接口码/协议 | `state_manager/interfaces/inner_api/native/include/display_power_callback_ipc_interface_code.h`（`DisplayPowerCallbackInterfaceCode::ON_DISPLAY_STATE_CHANGED=0`，命名空间 `OHOS.PowerMgr`） |
| 测试参考 | `state_manager/test/unittest/include/display_service_test.h`（`DisplayPowerMgrTestCallback` 实现 `DisplayPowerCallbackStub` 标准范例） |

## 亮度阈值回调（IDisplayBrightnessCallback）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/interfaces/inner_api/native/include/idisplay_brightness_callback.h`（libdisplaymgr）；Stub：`state_manager/interfaces/inner_api/native/include/display_brightness_callback_stub.h` |
| 关键方法 | `void OnNotifyApsLightBrightnessChange(uint32_t type, int32_t state)` — APS 光/亮度阈值变化通知 |
| 数据类型 | `type`/`state` 为裸整型（语义以 APS 消费方约定）；接口描述符 `u"ohos.powermgr.IDisplayBrightnessCallback"` |
| 获取方式 | 消费方继承 `DisplayBrightnessCallbackStub`，经 `SetLightBrightnessThreshold(threshold, callback)` 注册（threshold 为亮度阈值数组） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 当亮度越过 `threshold` 阈值时由 `BrightnessService` 触发，供 APS 做自适应决策 |
| 典型调用流程 | `SetLightBrightnessThreshold` 注册阈值与回调 → 亮度变化越阈 → service 调 `OnNotifyApsLightBrightnessChange` |
| 前置条件 | 已注册阈值回调；threshold 非空 |
| 后置状态 | 无（纯通知） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 受 service Stub 权限校验约束 |
| 错误码 | `SetLightBrightnessThreshold` 返回 `uint32_t retCode`（注册结果） |
| 线程与并发 | 回调在 service 亮度处理线程触发 |
| 容量与配额 | 待核实：同时注册的阈值回调数量上限未在头文件声明 |
| 稳定性等级 | IPC 码冻结：`ON_NOTIFY_APS_LIGHT_BRIGHTNESS_CHANGE=0` 不可变 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `BrightnessService::SetLightBrightnessThreshold` |
| 下游影响 | APS 自适应电源/亮度策略 |
| 平级关联 | `IDisplayBrightnessListener`（更通用的数据变化监听，含9类事件） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/interfaces/inner_api/native/include/idisplay_brightness_callback.h` |
| 实现入口 | Stub：`state_manager/service/zidl/src/display_brightness_callback_stub.cpp`；Proxy：`state_manager/service/zidl/src/display_brightness_callback_proxy.cpp` |
| IPC接口码/协议 | `state_manager/interfaces/inner_api/native/include/display_brightness_callback_ipc_interface_code.h`（`DisplayBrightnessCallbackInterfaceCode::ON_NOTIFY_APS_LIGHT_BRIGHTNESS_CHANGE=0`，命名空间 `OHOS.PowerMgr`） |
| 测试参考 | `state_manager/test/fuzztest/setlightbrightnessthreshold_fuzzer` |

## 亮度数据变化监听（IDisplayBrightnessListener）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/interfaces/inner_api/native/include/idisplay_brightness_listener.h`（libdisplaymgr）；Stub：`state_manager/interfaces/inner_api/native/include/display_brightness_listener_stub.h` |
| 关键方法 | `void OnDataChanged(const std::string& params)` — 亮度数据变化通知（params 为 JSON 串） |
| 数据类型 | `DisplayDataChangeListenerType`（9类：LIGHT_OR_BRIGHTNESS_FOR_APS=0、STABLE_LUX=1、FORCE_EXIT_OVERRIDDEN_MODE=2、BRIGHTNESS_FOR_UI=3、BRIGHTNESS_TARGET=4、FACE_DETECTION_STATE=5、BRIGHTNESS_SLIDER=6、FORCE_ENTER_CONSTANT_MODE=7、AUTO_ADJUST_SWITCH=8）；接口描述符 `u"ohos.powermgr.IDisplayBrightnessListener"`；`callerId` 用于服务端去重，`params` 为可选 JSON |
| 获取方式 | 消费方继承 `DisplayBrightnessListenerStub`，经 `RegisterDataChangeListener(listener, listenerType, callerId, params, displayId)` 注册，`UnregisterDataChangeListener(listenerType, callerId, displayId)` 注销 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 按 listenerType 订阅不同维度的亮度/光照数据变化：UI 亮度（含渐变）、目标亮度（仅最终值）、稳定 lux、APS 光/亮度、强制退出覆盖态 |
| 典型调用流程 | 注册时传 callerId（去重键）→ 亮度/光照变化 → service 按 type 过滤 → `OnDataChanged(params)` JSON 通知 |
| 前置条件 | 已注册；callerId 唯一标识调用方 |
| 后置状态 | 无（纯通知） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 受 service Stub 权限校验约束 |
| 错误码 | `RegisterDataChangeListener`/`UnregisterDataChangeListener` 返回 `int32_t retCode`（0 成功） |
| 线程与并发 | 回调在 service 处理线程触发；service 侧按 callerId 去重 |
| 容量与配额 | 待核实：同 callerId/同 type 的监听器数量上限未在头文件声明 |
| 稳定性等级 | IPC 码冻结：`ON_DATA_CHANGED=0` 不可变；listenerType 枚举追加只新增 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `BrightnessManager`/`BrightnessService` 的数据变化分发 |
| 下游影响 | UI 亮度显示、APS、稳定 lux 消费方 |
| 平级关联 | `IDisplayBrightnessCallback`（仅 APS 阈值，本组为通用数据监听超集） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/interfaces/inner_api/native/include/idisplay_brightness_listener.h` |
| 实现入口 | Stub：`state_manager/service/zidl/src/display_brightness_listener_stub.cpp`；Proxy：`state_manager/service/zidl/src/display_brightness_listener_proxy.cpp` |
| IPC接口码/协议 | `state_manager/interfaces/inner_api/native/include/display_brightness_listener_ipc_interface_code.h`（`DisplayBrightnessListenerInterfaceCode::ON_DATA_CHANGED=0`，命名空间 `OHOS.DisplayPowerMgr`） |
| 测试参考 | `state_manager/test/fuzztest/registerdatachangelistener_fuzzer` |

## Brightness NAPI Kit（@ohos.brightness）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/frameworks/napi/brightness.h`、`state_manager/frameworks/napi/brightness_module.cpp`（libbrightness.z.so，安装目录 `module`，模块名 `brightness` → `@ohos.brightness`） |
| 关键方法 | `getValue()` — 取当前亮度；`setValue(options)` — 设置亮度（支持 value/continuous 与 success/fail/complete 回调）；`getMode()` — 取自动亮度模式；`setMode(options)` — 设置自动亮度模式；`setKeepScreenOn(options)` — 保亮屏（持 RunningLock） |
| 数据类型 | option 字段名常量：`BRIGHTNESS_VALUE="value"`、`BRIGHTNESS_MODE="mode"`、`KEEP_SCREENON="keepScreenOn"`；错误经 `Result::ThrowError` 抛 `DisplayErrors` |
| 获取方式 | JS 侧 `import brightness from '@ohos.brightness'` 直接调用；native 侧 `RegisterModule` 构造函数注册 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 异步 API：`setValue`/`getMode`/`setMode`/`setKeepScreenOn` 经 `napi_send_event` 在 JS 线程低优先级回调；`setValue` 同步触发 `SystemSetValue` 并经 hiview `ReportXPowerJsStackSysEvent` 上报 JS 栈 |
| 典型调用流程 | JS 调用 → `SyncWork` 取 options 与回调引用 → `napi_send_event` 异步执行 `Brightness::*` → `BrightnessInfo` 转发 `DisplayPowerMgrClient` → 回调 success/fail/complete |
| 前置条件 | 系统应用；链接 libbrightness；`PowerMgrClient::CreateRunningLock("KeepScreenOn", RUNNINGLOCK_SCREEN)` 成功（setKeepScreenOn 依赖） |
| 后置状态 | 亮度/模式变更经 Inner API 落到 service；setKeepScreenOn 持有/释放 RunningLock |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 系统API（`SystemCapability.PowerManager.DisplayPowerManager`）；setValue/setMode 等写操作的系统应用校验以 d.ts 声明为准 |
| 错误码 | `DisplayErrors`（201/202/401/4700101）经 `Result::ThrowError` 抛 JS 异常；`errorTable_` 维护错误码→消息映射 |
| 线程与并发 | 回调在 JS main 线程（`napi_send_event` `napi_eprio_low`）；`asyncWork` 为 napi async work |
| 容量与配额 | 亮度值域 1–255；mode 为 0/1（自动/手动） |
| 稳定性等级 | 系统API评审冻结；d.ts 在跨仓 interface/sdk_c，变更需跨仓评审 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `DisplayPowerMgrClient`（`displaymgr`）、`brightness_manager`、`power_manager:powermgr_client`（RunningLock） |
| 下游影响 | 系统应用亮度控制入口 |
| 平级关联 | Brightness TAIHE Kit（同语义的内部 ArkTS 形态，setValue 重载） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/frameworks/napi/brightness.h`、`state_manager/frameworks/napi/brightness_module.cpp` |
| 实现入口 | `state_manager/frameworks/napi/brightness.cpp`（`Brightness`/`BrightnessInfo` 类） |
| IPC接口码/协议 | 经 `DisplayPowerMgrClient` 间接 IPC（无独立 IPC 码） |
| 测试参考 | 无独立 napi 单测目录（待核实：napi 侧单测）；TAIHE 单测见 `state_manager/frameworks/ets/taihe/brightness/test/unittest` |

## Brightness TAIHE Kit（ohos.brightness.taihe）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | IDL：`state_manager/frameworks/ets/taihe/brightness/idl/ohos.brightness.taihe`；native：`state_manager/frameworks/ets/taihe/brightness/src/ohos.brightness.impl.cpp`（目标 `display_manager_brightness_taihe_native`，库 `display_manager_brightness_taihe_native.z`）；inner_kits 含 `copy_display_manager` |
| 关键方法 | `SetValueContinuous(value: i32, continuous: bool): void`（@overload("setValue")）；`SetValueInt(value: i32): void`（@overload("setValue")） |
| 数据类型 | 命名空间 `@ohos.brightness`；`loadLibraryWithPermissionCheck("display_manager_brightness_taihe_native.z", "@ohos.brightness")` 加载校验 |
| 获取方式 | ArkTS 侧 `import brightness from '@ohos.brightness'`，经 TAIHE 框架绑定到 native 重载 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | `@ohos.brightness` 的 TAIHE（内部 ArkTS 编译）形态；setValue 两个重载分别支持 continuous 与纯整型入参 |
| 典型调用流程 | ArkTS 调 `setValue` → TAIHE 框架按重载分发 → native `ohos.brightness.impl.cpp` → 转发亮度设置 |
| 前置条件 | `display_manager_brightness_taihe_native.z` 已随部件安装；权限校验通过 |
| 后置状态 | 亮度变更（与 NAPI setValue 同源） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | `loadLibraryWithPermissionCheck` 在加载期做权限校验；系统API |
| 错误码 | 与 NAPI 共用 `DisplayErrors` |
| 线程与并发 | 待核实：TAIHE 调用线程模型未在 IDL 声明 |
| 容量与配额 | 亮度值域 1–255 |
| 稳定性等级 | 系统API评审冻结；TAIHE IDL 变更需同步 TAIHE 框架 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | TAIHE 框架、`BrightnessInfo`/`DisplayPowerMgrClient` |
| 下游影响 | ArkTS 系统应用亮度设置 |
| 平级关联 | Brightness NAPI Kit（同语义的 napi 形态） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/frameworks/ets/taihe/brightness/idl/ohos.brightness.taihe` |
| 实现入口 | `state_manager/frameworks/ets/taihe/brightness/src/ohos.brightness.impl.cpp`、`state_manager/frameworks/ets/taihe/brightness/src/ani_constructor.cpp` |
| IPC接口码/协议 | 经 `DisplayPowerMgrClient` 间接 IPC |
| 测试参考 | `state_manager/frameworks/ets/taihe/brightness/test/unittest`（`brightness_taihe_native_test`） |

## BrightnessManager 亮度管理库（组件内部）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `brightness_manager/include/brightness_manager.h`、`brightness_manager/include/brightness_service.h`（libbrightness_manager.a，ohos_static_library，组件内部，不入 inner_kits；被 `displaymgrservice` 与 `brightness` napi 依赖） |
| 关键方法 | `BrightnessManager::Get()`（单例）；`Init(defaultMax, defaultMin)`/`DeInit()`；`SetBrightness(value, gradualDuration, continuous)`；`OverrideBrightness(value, gradualDuration)`/`RestoreBrightness(gradualDuration)`；`BoostBrightness(timeoutMs, gradualDuration)`/`CancelBoostBrightness(gradualDuration)`；`DiscountBrightness(discount)`/`GetDiscount()`；`SetScreenOnBrightness()`/`GetScreenOnBrightness()`；`GetBrightness()`/`GetDeviceBrightness(useHbm)`；`WaitDimmingDone()`；`SetMaxBrightness(value)`/`SetMaxBrightnessNit(nit)`；`RegisterDataChangeListener`/`UnregisterDataChangeListener`；`SetLightBrightnessThreshold(threshold, callback)`；`RunJsonCommand(request)`；`NotifyScreenPowerStatus(displayId, status)`；`SetDisplayId(id)`/`GetCurrentDisplayId(defaultId)` |
| 数据类型 | `BrightnessService`（单例，被 `BrightnessManager` 持有为 `mBrightnessManagerExt`）；`BrightnessSceneMode`（`brightness_base.h`：DEFAULT/GAME/VIDEO）；`BrightnessFilterMode`（MEAN/WEIGHT）；`BrightnessModeState`（CAMERA/GAME/DEFAULT）；`Rosen::FoldStatus`/`FoldDisplayMode`（window_manager 跨仓） |
| 获取方式 | `BrightnessManager::Get()`（单例，delete 拷贝/移动构造） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | service 侧亮度执行核心：`BrightnessManager` 为门面，`BrightnessService` 为状态机/算法实现；受理亮度请求后经 `BrightnessDimming` 渐变动画异步到达设备；`GetBrightness` 返回当前目标亮度，`GetDeviceBrightness` 反映设备级（含 HBM） |
| 典型调用流程 | service Stub 分发 → `DisplayPowerMgrService::*Inner` → `BrightnessManager::*` → `BrightnessService::UpdateBrightness` → `BrightnessAction` 写硬件 |
| 前置条件 | `Init(defaultMax, defaultMin)` 已调用（service 启动期）；sensor 部件可选（`ENABLE_SENSOR_PART` 控制光照传感器） |
| 后置状态 | 改变 `mBrightnessTarget`/`mCurrentBrightness`/overridden/boosted 标志；触发数据变化监听与 HiSysEvent |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 组件内部，无独立权限声明；权限校验在上游 service Stub |
| 错误码 | 无独立错误码头；返回 bool/uint32_t；内部异常经 `DISPLAY_HILOGE` 上报 |
| 线程与并发 | `FFRTQueue`（`queue_`）调度；`mBoostHandleLock`/`mFirstLuxHandleLock` 保护；`std::once_flag mInitCallFlag`；`mBrightnessTarget`/`mCurrentBrightness` 为 atomic |
| 容量与配额 | 亮度值域由 `display.para` 的 min/max 与 Init 入参决定；折扣 0.01–1.00；`SAMPLING_RATE=100000000`（传感器采样率 ns）；`WAIT_FOR_FIRST_LUX_MAX_TIME=200ms` |
| 稳定性等级 | 组件内部，自由演进（无对外承诺，重构自由） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `BrightnessAction`（写硬件 backlight）、`CalculationManager`/`CalculationCurve`（亮度曲线）、`LightLuxManager`/`LightLuxBuffer`（光照滤波）、`BrightnessSettingHelper`（data_share 设置）、`BrightnessParamHelper`（syspara） |
| 下游影响 | 触发 `IDisplayBrightnessListener`/`IDisplayBrightnessCallback`；HiSysEvent BRIGHTNESS_NIT/AMBIENT_LIGHT |
| 平级关联 | `DisplayPowerMgrService`（状态层，调用本组执行亮度） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `brightness_manager/include/brightness_manager.h`、`brightness_manager/include/brightness_service.h` |
| 实现入口 | `brightness_manager/src/brightness_manager.cpp`、`brightness_manager/src/brightness_service.cpp`、`brightness_manager/src/brightness_action.cpp`、`brightness_manager/src/brightness_dimming.cpp`、`brightness_manager/src/calculation_manager.cpp`、`brightness_manager/src/light_lux_manager.cpp` |
| IPC接口码/协议 | 无（进程内静态库） |
| 测试参考 | `brightness_manager/test/unittest`（`brightness_manager_test` 目标）；`state_manager/test/unittest/src/display_power_mgr_brightness_test.cpp` |

## SA Dump 接口（hidumper 3308）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `state_manager/service/native/include/display_power_mgr_service.h` 的 `Dump`（libdisplaymgrservice.z.so） |
| 关键方法 | `int32_t Dump(int32_t fd, const std::vector<std::u16string>& args)` — 处理 hidumper 请求；`void DumpDisplayInfo(std::string& result)` — 拼装显示状态/亮度信息 |
| 数据类型 | args 为 u16string 参数向量；输出写入 fd |
| 获取方式 | `hidumper -s 3308`（SA profile `dump_level: 1`） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 调试面：输出当前 displayId、显示状态、亮度、折扣比、覆盖/增强态等运行时信息 |
| 典型调用流程 | hidumper → samgr 取 SA 3308 → `Dump(fd, args)` → `DumpDisplayInfo` 拼串写 fd |
| 前置条件 | SA 3308 已加载 |
| 后置状态 | 无（只读输出） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | dump_level 1；hidumper 自身权限控制 |
| 错误码 | 返回 int32_t 状态 |
| 线程与并发 | 在 dump 调用线程执行 |
| 容量与配额 | `MAX_PARAMS_LENGTH=4096` |
| 稳定性等级 | 视工具定（dump 输出格式可随版本调整，无兼容承诺） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | samgr hidumper 框架 |
| 下游影响 | 开发者调试/问题定位 |
| 平级关联 | 无 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/service/native/include/display_power_mgr_service.h`（`Dump`/`DumpDisplayInfo`） |
| 实现入口 | `state_manager/service/native/src/display_power_mgr_service.cpp` |
| IPC接口码/协议 | 无（经 SA dump 通道，非接口码） |
| 测试参考 | 无独立 dump 单测（待核实） |

## 配置与声明格式（A8）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 多文件：`state_manager/service/etc/display.para`、`state_manager/service/etc/display.para.dac`、`state_manager/sa_profile/3308.json`、`displaymgr.gni`、`bundle.json`、`displaymanager.yaml`、`powermanager.yaml` |
| 关键方法 | 系统参数：`const.display.brightness.min=1`、`const.display.brightness.default=102`、`const.display.brightness.max=255`；DAC：`const.display.brightness.=powermgr:powermgr:444`；SA profile：`name=3308`、`libpath=libdisplaymgrservice.z.so`、`run-on-create=true`、`dump_level=1`、`process=powermgr`；gni 特性：`display_manager_feature_brightnessext`（空串=关）、`display_manager_feature_poweroff_strategy`（false=关，true→`ENABLE_SCREEN_POWER_OFF_STRATEGY`）；hisysevent：domain DISPLAY 的 SCREEN_STATE/BRIGHTNESS_NIT/BACKLIGHT_DISCOUNT/AMBIENT_LIGHT/DMS_WAIT_LOCKSCREEN_TIMEOUT、domain POWER 的 ABNORMAL_FAULT |
| 数据类型 | para=键值文本；sa_profile=JSON；gni=GN declare_args；yaml=HiSysEvent schema；bundle.json=部件配置 JSON |
| 获取方式 | para 经 init/syspara 全局可读；sa_profile 经 samgr 注册；gni 经构建系统导入；yaml 经 hisysevent_config 声明 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 亮度边界常量（min/default/max）由 para 提供，`BrightnessParamHelper` 读取并传给 `BrightnessManager::Init`；关屏策略与亮度扩展为编译特性开关；hisysevent 定义可观测事件 |
| 典型调用流程 | 启动期 `DisplayParamHelper` 读 para → `BrightnessManager::Init(max, min)`；构建期 gni 决定 `defines` → 条件编译分支 |
| 前置条件 | para 已随部件安装并由 init/syspara 加载；sa_profile 已注册 |
| 后置状态 | 亮度边界/特性开关固化进运行时 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | para DAC `powermgr:powermgr:444`（owner/group powermgr，444=全局只读） |
| 错误码 | 无（声明格式） |
| 线程与并发 | para 读取在启动期单次 |
| 容量与配额 | 亮度边界 1/102/255 |
| 稳定性等级 | para const 跨版本兼容（系统参数常量）；sa_profile 的 SA ID 3308 冻结；gni 特性开关变更需同步 bundle.json features |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | init/syspara、samgr、构建系统、hiview |
| 下游影响 | 运行时亮度边界、SA 注册、条件编译、可观测事件 |
| 平级关联 | power_manager 的 para/sa_profile（共享 powermgr 进程） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `state_manager/service/etc/display.para`、`state_manager/service/etc/display.para.dac`、`state_manager/sa_profile/3308.json`、`displaymgr.gni`、`bundle.json`、`displaymanager.yaml`、`powermanager.yaml` |
| 实现入口 | 解析方：`brightness_manager/include/brightness_param_helper.h`、`brightness_manager/include/config_parser.h` 等；sa_profile 构建：`state_manager/sa_profile/BUILD.gn`；para 构建：`state_manager/service/etc/BUILD.gn` |
| IPC接口码/协议 | 无 |
| 测试参考 | 无（配置声明） |
