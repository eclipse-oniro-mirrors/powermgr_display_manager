# display_manager API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见 docs/knowledge/coding-standards.md（docs/knowledge/ 存在（含 architecture/business-context/coding-standards/glossary/Entity/Technology）），不重复。

> 源码基线：`dd31957bee9dfd11e04c01a9e07fef38de0fc867`。本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- 接口类前缀 `I`（`IDisplayPowerMgr`、`IDisplayPowerCallback`、`IDisplayBrightnessCallback`、`IDisplayBrightnessListener`），Stub 后缀 `Stub`、Proxy 后缀 `Proxy`；客户端单例后缀 `Client`（`DisplayPowerMgrClient`）。
- IPC 接口码枚举命名 `*InterfaceCode`（`DisplayPowerCallbackInterfaceCode` 等），位于 `*_ipc_interface_code.h`。
- 命名空间以 `OHOS.DisplayPowerMgr` 为主；**已知不一致**：`display_power_callback_ipc_interface_code.h` 与 `display_brightness_callback_ipc_interface_code.h` 的枚举位于 `OHOS.PowerMgr`，而 `display_brightness_listener_ipc_interface_code.h` 位于 `OHOS.DisplayPowerMgr`——新增回调码枚举时应统一到 `OHOS.DisplayPowerMgr`，迁移既有枚举需单独评估兼容性。
- 接口描述符 `u"ohos.powermgr.IDisplay*"`（4个回调统一用 `ohos.powermgr` 前缀）。
- 头文件放置：对外 inner_api 放 `state_manager/interfaces/inner_api/native/include/`；服务内部实现头放 `state_manager/service/native/include/`；zidl 生成/手写 Proxy/Stub 放 `state_manager/service/zidl/include/`；亮度算法库头放 `brightness_manager/include/`；共享工具放 `state_manager/utils/native/include/`。
- IDL 放 `state_manager/service/`（`*.idl`）；类型 IDL 与接口 IDL 分文件（`DisplayPowerMgrIdlTypes.idl` 单独放类型/枚举）。

## 错误码

- 定义头文件：`state_manager/utils/native/include/display_mgr_errors.h`。
- 对外错误码 `DisplayErrors`（int32_t）：`ERR_OK=0`、`ERR_PERMISSION_DENIED=201`、`ERR_SYSTEM_API_DENIED=202`、`ERR_PARAM_INVALID=401`、`ERR_CONNECTION_FAIL=4700101`、`ERR_STATE_CHANGE_FAILED=4700102`、`ERR_REGISTRATION_FAILED=4700103`——与公共错误码体系一致（201/202/401 为系统通用，4700101/4700102/4700103 为本模块业务码）。
- 内部错误码 `E_*`（`E_WRITE_PARCEL_ERROR`/`E_READ_PARCEL_ERROR`/`E_GET_SYSTEM_ABILITY_MANAGER_FAILED`/`E_GET_POWER_SERVICE_FAILED`/`E_ADD_DEATH_RECIPIENT_FAILED`/`E_INNER_ERR`），offset 为 `ErrCodeOffset(SUBSYS_POWERMNG, DISPLAY_MODULE_TYPE_SERVICE)`。
- 新增错误码规则：对外 `DisplayErrors` 追加不复用，值域避免与公共码冲突；内部 `E_*` 在 enum 内追加。

## 权限与安全

- IPC Stub 入口校验依赖 `power_manager:power_permission`（`state_manager/service/BUILD.gn` external_deps）。
- 系统API边界：`@ohos.brightness` NAPI 为系统API（`SystemCapability.PowerManager.DisplayPowerManager`），写接口（setValue/setMode/setKeepScreenOn）需系统应用；NAPI 侧经 `Result::ThrowError` 抛 `DisplayErrors`。
- TAIHE Kit 加载期 `loadLibraryWithPermissionCheck("display_manager_brightness_taihe_native.z", "@ohos.brightness")` 做权限校验。
- 系统参数 `const.display.brightness.*` DAC 为 `powermgr:powermgr:444`（全局只读，仅 powermgr 进程可改）。
- 敏感信息约束：日志用 `DISPLAY_HILOG*` 宏（domain 0xD002980–0xD00299F），勿在日志/dump 输出调用方敏感 token 内容；`RunJsonCommand` 入参上限 `MAX_PARAMS_LENGTH=4096` 防溢出。

## 兼容性与版本

- **IPC与序列化**：IDL 方法码与4类回调码全部冻结，禁删改重排，新码只追加；IDL 显式 `[ipccode N]` 锚点（`SetDisplayState=0`、`SetLightBrightnessThreshold=21`）不可变；新增方法在 IDL 末尾追加并由 `idl_gen_interface` 自动续编号。`DisplayDataChangeListenerType` 枚举追加只新增不重排。
- **枚举与ID**：`DisplayState`、`PowerOffStrategy` 被跨仓 power_manager 引用（`power_state_machine_info.h`），变更需同步消费方；SA ID 3308 冻结，与 `state_manager/sa_profile/3308.json` 一致。
- **HDI版本化**：本模块无 HDI 接口（不适用）。
- **NDK/公共API**：`@ohos.brightness` d.ts 在跨仓 interface/sdk_c，JS API 变更需跨仓评审、`@since` 标注、废弃走系统 API 评审流程；TAIHE IDL 变更需同步 TAIHE 框架。
- **inner_api**：`displaymgr` 标记 `innerapi_tags=["platformsdk"]`，变更需保持 platformsdk 兼容承诺；`brightness_manager` 为组件内部静态库，无对外承诺。

## syscap与产品适配

- syscap 声明：`bundle.json` 声明 `SystemCapability.PowerManager.DisplayPowerManager` 与 `SystemCapability.PowerManager.DisplayPowerManager.Lite`；新增 API 须归属既有 syscap 或新增 syscap（走 syscap 评审）。
- `adapted_system_type`: `["standard"]`（仅标准系统）。
- 特性开关（`displaymgr.gni` declare_args）：`display_manager_feature_brightnessext`（非空串→`OHOS_BUILD_ENABLE_BRIGHTNESS_WRAPPER`，亮度扩展包装）、`display_manager_feature_poweroff_strategy`（true→`ENABLE_SCREEN_POWER_OFF_STRATEGY`，关屏策略，启用后 `miscellaneous_display_power_strategy.cpp` 编入）；传感器部件可选（`has_sensors_sensor_part`→`ENABLE_SENSOR_PART`，控制自动亮度传感器路径）；hisysevent/hiview 部件可选（`HAS_HIVIEWDFX_HISYSEVENT_PART`/`HAS_DFX_HIVIEW_PART`）。新增 API 若依赖可选部件须在 gni 加 feature 守卫并在文档注明。

## DFX要求

- HiSysEvent 定义文件：`displaymanager.yaml`（domain `DISPLAY`，事件 SCREEN_STATE/BRIGHTNESS_NIT/BACKLIGHT_DISCOUNT/AMBIENT_LIGHT 为 STATISTIC/MINOR、DMS_WAIT_LOCKSCREEN_TIMEOUT 为 BEHAVIOR/CRITICAL）、`powermanager.yaml`（domain `POWER`，ABNORMAL_FAULT 为 FAULT/CRITICAL）；新增可观测事件须在 yaml 追加并经 `hisysevent_config`（`bundle.json`）声明。
- HiLog：domain 范围 0xD002980–0xD00299F（`display_log.h`），标签 `DisplayFwk`/`DisplaySvc`/`DisplayBrightness`/`DisplayState` 等；service IDL 生成日志 `log_domainid=0xD002982`、`log_tag="DisplayPowerSvc"`。新增模块用 `DISPLAY_HILOG*(domain, ...)` 宏并在 `DisplayManagerLogLabel` 枚举追加标签（不超 domain 范围 32 上限）。
- HiCollie：依赖 `hicollie:libhicollie`，`DisplayXCollie`（`state_manager/utils/native/include/display_xcollie.h`）用于关键接口耗时看护。
- dump：SA 3308 `dump_level: 1`，`DumpDisplayInfo` 输出运行时状态供 hidumper 调试。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则：inner_api 头放 `state_manager/interfaces/inner_api/native/include/`，IDL 放 `state_manager/service/`
- [ ] 错误码已在 `display_mgr_errors.h` 追加（对外 `DisplayErrors` 不复用，内部 `E_*` 追加）
- [ ] 权限/syscap/适配范围已评估并声明；依赖可选部件的加 gni feature 守卫
- [ ] IPC 同步点：IDL 新方法末尾追加（不动既有码）、回调新码追加不重排；序列化两侧（Proxy/Stub）由 `idl_gen_interface` 同步生成
- [ ] 跨仓同步点：`DisplayState`/`PowerOffStrategy` 等被 power_manager 引用的枚举变更须同步；`@ohos.brightness` d.ts 变更须同步 interface/sdk_c
- [ ] 单测/接口测试已新增（`state_manager/test/unittest/` 或 `brightness_manager/test/unittest/`，标注测试目标名如 `displaymgr_coverage_test`/`brightness_manager_test`）；fuzz 已新增（`state_manager/test/fuzztest/`）
- [ ] HiSysEvent/HiLog 标签已在 yaml/`display_log.h` 追加
- [ ] [api-inventory.md](api-inventory.md) 与 [display_manager-Api.md](display_manager-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费者视图：power_manager、window_manager、系统应用经 `@ohos.brightness`）
- [ ] 兼容性评估完成：IPC 码/枚举/SA ID 冻结项不得删改重排；inner_api platformsdk 兼容承诺
- [ ] 序列化/协议变更的两侧（Proxy/Stub）已同步（IDL 改动由 `idl_gen_interface` 重生成）
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）；deprecated 标注与替代说明已给出（IDL/NAPI）
- [ ] IPC 码/枚举不得物理删除（冻结项），仅可逻辑废弃
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
