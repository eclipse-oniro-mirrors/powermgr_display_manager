# display_manager API清单

本模块全部对外API面的盘点。覆盖 A1 内部 inner API、A2 SA IPC（含4类回调，含 multi_screen_display_state_callback）、A5 NAPI/TAIHE、A7 SA dump、A8 配置声明共5类10组。

> 源码基线：`dd31957bee9dfd11e04c01a9e07fef38de0fc867`。每组的契约详情见 [API实体知识](display_manager-Api.md)；本页只回答"有什么、给谁用、多稳定"。
>
> 说明：本仓无顶层 interfaces 目录，API面分散在 `state_manager/`（显示电源状态服务+IDL+inner_api+napi/taihe）与 `brightness_manager/`（亮度算法静态库）。module-registry 登记的 API面为 A2/A7/A8，实际源码还包含 A1（`state_manager/interfaces/inner_api`）与 A5（`state_manager/frameworks/napi`、`state_manager/frameworks/ets/taihe`），以源码为准。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（C++ innerkits） | `state_manager/interfaces/inner_api/native/include/display_power_mgr_client.h` 等 | 系统服务/框架（power_manager 等） | 自由演进（innerapi platformsdk） | DisplayPowerMgr Inner API |
| Inner API（组件内部静态库） | `brightness_manager/include/brightness_manager.h` 等 | 本组件 service/napi（非 inner_kits） | 自由演进（组件内部） | BrightnessManager 亮度管理库 |
| SA IPC接口码 | `state_manager/service/IDisplayPowerMgr.idl`、4个回调 `*_ipc_interface_code.h` | 跨进程调用方 | IPC码冻结 | DisplayPowerMgr SA IPC |
| NAPI / ArkTS | `state_manager/frameworks/napi/brightness.h`、`state_manager/frameworks/ets/taihe/brightness/idl/ohos.brightness.taihe` | 系统应用 | API评审冻结 | Brightness NAPI Kit |
| CLI / 工具 | `state_manager/service/native/include/display_power_mgr_service.h` 的 `Dump` | 开发者/调试 | 视工具定 | SA Dump 接口 |
| 配置声明格式 | `state_manager/service/etc/display.para`、`state_manager/sa_profile/3308.json`、`displaymgr.gni`、`displaymanager.yaml` | 配置编写者/解析方 | 视格式定 | 配置与声明格式 |

## 各API面明细

### 1. Inner API（C++ innerkits）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `state_manager/interfaces/inner_api/native/include/display_power_mgr_client.h` | `displaymgr`（ohos_shared_library，innerapi platformsdk） | `DisplayPowerMgrClient` | 显示电源状态与亮度的进程内客户端单例 | DisplayPowerMgr Inner API |
| `state_manager/interfaces/inner_api/native/include/display_power_info.h` | `displaymgr` | `DisplayState`、`PowerOffStrategy` | 显示状态/关屏策略枚举 | DisplayPowerMgr Inner API |
| `state_manager/utils/native/include/display_mgr_errors.h` | `displaymgr` | `DisplayErrors`（含 ERR_STATE_CHANGE_FAILED=4700102、ERR_REGISTRATION_FAILED=4700103）、`E_*` | 错误码定义 | DisplayPowerMgr Inner API |
| `brightness_manager/include/brightness_manager.h` | `brightness_manager`（ohos_static_library，组件内部） | `BrightnessManager` | 亮度算法与状态管理（service/napi 共用） | BrightnessManager 亮度管理库 |
| `brightness_manager/include/brightness_service.h` | `brightness_manager` | `BrightnessService` | 亮度底层服务（单例，被 BrightnessManager 持有） | BrightnessManager 亮度管理库 |

### 2. SA IPC接口码

| 接口码枚举 | 交易（Stub分发） | 说明 | 条目 |
|---|---|---|---|
| `state_manager/service/IDisplayPowerMgr.idl`（生成 `display_power_mgr_interface_code.h`，构建产物不在源码树） | 41个方法：`SetDisplayState`[ipccode 0]…`SetScreenPowerOffStrategy`、`GetFeatureSupport`、`SetForcedBrightness`、`UpdateScreenPowerState`、`SetSceneMode`、`SetMultiScreenDisplayState`、`GetMultiScreenDisplayState`、`GetAllMultiScreenDisplayState`、`RegisterMultiScreenDisplayStateCallback`、`UnregisterMultiScreenDisplayStateCallback` | 主服务 IPC 契约；显式锚点 `SetDisplayState=0`、`SetLightBrightnessThreshold=21`，其余按声明顺序自动编号 | DisplayPowerMgr SA IPC |
| `state_manager/interfaces/inner_api/native/include/display_power_callback_ipc_interface_code.h` | `DisplayPowerCallbackInterfaceCode::ON_DISPLAY_STATE_CHANGED=0` | 服务→客户端：显示状态变化通知 | 显示状态变化回调 |
| `state_manager/interfaces/inner_api/native/include/display_brightness_callback_ipc_interface_code.h` | `DisplayBrightnessCallbackInterfaceCode::ON_NOTIFY_APS_LIGHT_BRIGHTNESS_CHANGE=0` | 服务→客户端：APS 光/亮度阈值变化通知 | 亮度阈值回调 |
| `state_manager/interfaces/inner_api/native/include/display_brightness_listener_ipc_interface_code.h` | `DisplayBrightnessListenerInterfaceCode::ON_DATA_CHANGED=0` | 服务→客户端：亮度数据变化监听（9类） | 亮度数据变化监听 |
| `state_manager/interfaces/inner_api/native/include/multi_screen_display_state_callback_ipc_interface_code.h` | `MultiScreenDisplayStateCallbackInterfaceCode::ON_MULTI_SCREEN_DISPLAY_STATE_CHANGED=0` | 服务→客户端：多屏显示状态变化通知 | 多屏显示状态回调 |

### 3. NAPI / 公共API

| d.ts / 头文件 | Kit归属 | syscap | 开放级别 | 条目 |
|---|---|---|---|---|
| `state_manager/frameworks/napi/brightness.h`（模块名 `brightness`，安装为 `@ohos.brightness`） | PowerManager Kit | `SystemCapability.PowerManager.DisplayPowerManager` | 系统API | Brightness NAPI Kit |
| `state_manager/frameworks/ets/taihe/brightness/idl/ohos.brightness.taihe` | TAIHE（内部 ArkTS） | `SystemCapability.PowerManager.DisplayPowerManager` | 系统API | Brightness TAIHE Kit |

> `@ohos.brightness` 的 d.ts 声明本体在跨仓 interface/sdk_c，本页只登记 kit 归属与 napi 实现位置，不展开 d.ts 内容。

### 4. CLI / 工具

| 工具 | 入口 | 子命令/用法 | 说明 | 条目 |
|---|---|---|---|---|
| hidumper（SA 3308 dump） | `hidumper -s 3308` | 无独立子命令；输出当前显示状态、亮度、折扣比等 | 本仓无独立 tools 二进制，CLI 面即 SA 的 dump 处理器 | SA Dump 接口 |

### 5. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| 系统参数（para） | `state_manager/service/etc/display.para` | const.display.brightness.min、const.display.brightness.default、const.display.brightness.max | init/syspara 全局；本模块 `BrightnessParamHelper` 读取 | 配置与声明格式 |
| 系统参数 DAC | `state_manager/service/etc/display.para.dac` | `const.display.brightness.` 权限 `powermgr:powermgr:444` | init 参数 DAC 框架 | 配置与声明格式 |
| SA profile（JSON） | `state_manager/sa_profile/3308.json` | SA 3308（进程 powermgr，libdisplaymgrservice.z.so，run-on-create，dump_level 1） | samgr | 配置与声明格式 |
| 构建特性（gni） | `displaymgr.gni` | `display_manager_feature_brightnessext`、`display_manager_feature_poweroff_strategy` 等编译开关 | 构建系统/本模块条件编译 | 配置与声明格式 |
| HiSysEvent（yaml） | `displaymanager.yaml`（domain DISPLAY）、`powermanager.yaml`（domain POWER） | SCREEN_STATE/BRIGHTNESS_NIT/BACKLIGHT_DISCOUNT/AMBIENT_LIGHT 等事件 | hiview/hisysevent | 配置与声明格式 |
| 部件配置（bundle.json） | `bundle.json` | syscap、features、inner_kits、build group | 构建系统/部件框架 | 配置与声明格式 |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| DisplayPowerMgr Inner API（A1） | power_manager（`SetDisplayState`/`SetScreenDisplayState` 专供 PowerMgrService，见客户端头注释）；本仓 napi brightness | 无（innerapi 自由演进） |
| DisplayPowerMgr SA IPC（A2） | 经 `DisplayPowerMgrClient` 间接消费的所有系统服务；Dump 面供调试 | IPC 接口码冻结，新增只追加 |
| 显示状态变化回调（A2） | 订阅显示亮灭状态的服务（如 power_manager、window_manager） | 回调 IPC 码冻结 |
| 亮度阈值/数据变化回调与监听（A2） | APS（自适应电源管理）、UI 亮度显示、亮度目标通知等消费方 | 回调 IPC 码冻结 |
| Brightness NAPI Kit（A5） | 系统应用（经 `@ohos.brightness`） | d.ts 在跨仓 interface/sdk_c，变更需跨仓评审 |
| BrightnessManager 静态库（A1内部） | 本组件 `displaymgrservice`、`brightness` napi | 无（组件内部，不入 inner_kits） |
| 配置声明（A8） | init/syspara（para）、samgr（sa_profile）、构建系统（gni/bundle.json）、hiview（yaml） | SA ID 3308 与 samgr 注册同步 |

## 稳定性与变更边界

- **自由演进**：`displaymgr` inner_api（innerapi platformsdk，可随版本变更但需保持 platformsdk 兼容承诺）；`brightness_manager` 静态库（组件内部，无对外承诺，可任意重构）。
- **需跨仓同步**：`@ohos.brightness` 的 d.ts 声明在跨仓 interface/sdk_c，JS API 变更需同步该仓并走系统 API 评审；SA ID 3308 与 samgr 侧 sa_profile 注册一致；`DisplayState`/`PowerOffStrategy` 等枚举被 power_manager 跨仓引用（`power_state_machine_info.h` 反向依赖），变更需核对消费方。
- **版本化/评审冻结**：A2 全部 IPC 接口码（IDL 方法码与4类回调码）冻结，禁删改重排，新码只追加；A5 NAPI/TAIHE 走系统 API 评审与 syscap 校验。
