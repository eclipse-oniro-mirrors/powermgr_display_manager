# display_manager API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（亮度控制、状态订阅、数据监听、应用侧保亮、调试）。

> 源码基线：`dd31957bee9dfd11e04c01a9e07fef38de0fc867`。单API契约见 [API实体知识](display_manager-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为系统服务设置与查询显示亮度

| 子维度 | 内容 |
|---|---|
| 需求描述 | 系统服务（如电源、窗口）需在事件驱动下设置亮度、临时覆盖亮度、查询当前/设备级亮度。SDD 设计时需先确定：调用方身份（是否 PowerMgrService 专用接口）、displayId、同步/异步边界（受理≠到达） |
| 涉及API | [DisplayPowerMgr Inner API]：`SetBrightness`/`OverrideBrightness`/`RestoreBrightness`/`GetBrightness`/`GetDeviceBrightness`/`DiscountBrightness`；底层 [BrightnessManager 亮度管理库] |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 亮度值域 1–255（超出由 `GetSafeBrightness` 钳位）；`OverrideBrightness` duration 默认 500ms；`RestoreBrightness` 恢复的是覆盖前值；`GetBrightness` 返回目标值，`GetDeviceBrightness(useHbm=true)` 才是设备实时值；调用后查 `GetError()` 取错误码 |
| 常见错误 | 误用 `GetBrightness` 当设备实时值 → 根因：返回目标亮度而非渐变过程值 → 正确做法：实时设备值用 `GetDeviceBrightness`；覆盖后忘记 `RestoreBrightness` → 残留覆盖态导致后续 SetBrightness 不生效 |

```cpp
#include "display_power_mgr_client.h"
using namespace OHOS::DisplayPowerMgr;

auto& client = DisplayPowerMgrClient::GetInstance();
// 设置亮度（受理返回，实际经渐变动画到达）
bool ok = client.SetBrightness(180, /*displayId=*/0, /*continuous=*/false);
if (!ok) {
    DisplayErrors err = client.GetError(); // 201/202/401/4700101
    // 处理错误
}
// 临时覆盖亮度（如视频场景保亮），结束时 RestoreBrightness
client.OverrideBrightness(255, 0, /*duration=*/500);
// ...
client.RestoreBrightness(0, /*duration=*/500);
// 查询：目标亮度 vs 设备实时亮度（含 HBM）
uint32_t target = client.GetBrightness(0);
uint32_t device = client.GetDeviceBrightness(0, /*useHbm=*/true);
```

## 场景：订阅显示亮灭状态变化

| 子维度 | 内容 |
|---|---|
| 需求描述 | power_manager/window_manager 等需感知屏幕亮灭（ON/OFF/DIM/SUSPEND 等）联动业务。SDD 设计时需先确定：回调对象生命周期、回调线程、单例槽（仅一个状态回调） |
| 涉及API | [显示状态变化回调]：`IDisplayPowerCallback::OnDisplayStateChanged`、`DisplayPowerCallbackStub`；[DisplayPowerMgr Inner API]：`RegisterCallback` |
| 用法骨架 | 见下方代码块（参照 `state_manager/test/unittest/include/display_service_test.h` 的 `DisplayPowerMgrTestCallback`） |
| 约束检查点 | 继承 `DisplayPowerCallbackStub` 实现 `OnDisplayStateChanged`；service `callback_` 为单例，后注册覆盖先注册；回调对象死亡由 service `CallbackDeathRecipient` 清理，调用方须保证对象生命周期覆盖订阅期；`reason` 为 `PowerMgr::StateChangeReason` |
| 常见错误 | 回调对象提前析构 → 根因：局部对象出作用域销毁，service 侧死亡通知触发但调用窗口期可能访问野指针 → 正确做法：用 `sptr` 持有回调对象至注销或进程级生命周期 |

```cpp
#include "display_power_callback_stub.h"
#include "display_power_mgr_client.h"
using namespace OHOS::DisplayPowerMgr;

class MyPowerCb : public DisplayPowerCallbackStub {
public:
    void OnDisplayStateChanged(uint32_t displayId, DisplayState state, uint32_t reason) override {
        // 在 service FFRT/IPC 线程触发，勿做重活
        // state: DISPLAY_OFF/DIM/ON/SUSPEND/DELAY_OFF/DOZE/...
    }
};

sptr<MyPowerCb> cb = sptr<MyPowerCb>::MakeSptr();
DisplayPowerMgrClient::GetInstance().RegisterCallback(cb);
// ... 订阅期内保持 cb 存活
```

## 场景：注册亮度数据变化监听（多类型订阅）

| 子维度 | 内容 |
|---|---|
| 需求描述 | APS/UI/亮度目标消费方需订阅不同维度的亮度/光照数据变化。SDD 设计时需先确定：listenerType（9类之一）、callerId（去重键）、params（JSON 可选） |
| 涉及API | [亮度数据变化监听]：`IDisplayBrightnessListener::OnDataChanged`、`DisplayBrightnessListenerStub`、`DisplayDataChangeListenerType`；[DisplayPowerMgr Inner API]：`RegisterDataChangeListener`/`UnregisterDataChangeListener` |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | `listenerType` 取值 0–8（LIGHT_OR_BRIGHTNESS_FOR_APS/STABLE_LUX/FORCE_EXIT_OVERRIDDEN_MODE/BRIGHTNESS_FOR_UI/BRIGHTNESS_TARGET/FACE_DETECTION_STATE/BRIGHTNESS_SLIDER/FORCE_ENTER_CONSTANT_MODE/AUTO_ADJUST_SWITCH）；`callerId` 用于服务端去重，同一 callerId 重复注册会被合并；`params` 为 JSON 串；注销须用同一 callerId 与 type；`OnDataChanged` 收到的是 JSON params |
| 常见错误 | 注销时 callerId 与注册时不一致 → 根因：服务端按 callerId 去重，不匹配则注销失败残留监听 → 正确做法：callerId 用稳定标识（如调用方包名+pid，service 侧 `GetCallerIdWithPid` 处理） |

```cpp
#include "display_brightness_listener_stub.h"
#include "display_power_mgr_client.h"
using namespace OHOS::DisplayPowerMgr;

class MyDataListener : public DisplayBrightnessListenerStub {
public:
    void OnDataChanged(const std::string& params) override {
        // params 为 JSON，按 listenerType 约定解析
    }
};

sptr<MyDataListener> listener = sptr<MyDataListener>::MakeSptr();
std::string callerId = "aps_client";
int32_t ret = DisplayPowerMgrClient::GetInstance().RegisterDataChangeListener(
    listener, DisplayDataChangeListenerType::BRIGHTNESS_FOR_UI, callerId, /*params=*/"", /*displayId=*/0);
// ret==0 成功
// 注销（同一 callerId + type + displayId）
DisplayPowerMgrClient::GetInstance().UnregisterDataChangeListener(
    DisplayDataChangeListenerType::BRIGHTNESS_FOR_UI, callerId, /*displayId=*/0);
```

## 场景：系统应用经 @ohos.brightness 控制亮度与保亮屏

| 子维度 | 内容 |
|---|---|
| 需求描述 | 系统应用需读写亮度、切换自动亮度、保亮屏。SDD 设计时需先确定：是否系统应用、回调结构（success/fail/complete）、setKeepScreenOn 的 RunningLock 依赖 |
| 涉及API | [Brightness NAPI Kit]：`getValue`/`setValue`/`getMode`/`setMode`/`setKeepScreenOn`；底层经 [DisplayPowerMgr Inner API] |
| 用法骨架 | 见下方代码块（参照 `state_manager/frameworks/napi/brightness_module.cpp` 注册的5个函数） |
| 约束检查点 | setValue 传 `{value, success, fail, complete}`，value 为 number 1–255；setMode 传 `{mode}`（0 手动/1 自动）；setKeepScreenOn 传 `{keepScreenOn: bool, success, fail, complete}`；`setKeepScreenOn` 内部持 `RunningLock("KeepScreenOn", RUNNINGLOCK_SCREEN)`，false 时释放；setValue 同步触发 `ReportXPowerJsStackSysEvent` 上报 JS 栈；错误经 `ThrowError` 抛 `DisplayErrors`（201/202/401/4700101） |
| 常见错误 | 非系统应用调用写接口 → 根因：`ERR_SYSTEM_API_DENIED=202` → 正确做法：确认系统应用资质与权限；setValue 传越界值 → 由 service `GetSafeBrightness` 钳位但 napi 侧应先校验 |

```js
import brightness from '@ohos.brightness';

// 取当前亮度
brightness.getValue({ success: (data) => { /* data.value */ }, fail: (data) => {} });

// 设置亮度（异步，回调通知结果）
brightness.setValue({
    value: 180,
    success: () => {},
    fail: (data) => { /* data.code */ },
    complete: () => {}
});

// 切换自动亮度
brightness.setMode({ mode: 1, success: () => {}, fail: (data) => {} });

// 保亮屏（持 RunningLock，keepScreenOn=false 释放）
brightness.setKeepScreenOn({
    keepScreenOn: true,
    success: () => {},
    fail: (data) => {}
});
```

## 场景：用 hidumper 调试显示电源状态

| 子维度 | 内容 |
|---|---|
| 需求描述 | 开发/测试需快速查看当前显示状态、亮度、折扣比、覆盖/增强态等运行时信息。SDD 设计时需先确定：SA ID（3308）、dump_level（1） |
| 涉及API | [SA Dump 接口]：`DisplayPowerMgrService::Dump`/`DumpDisplayInfo`；sa_profile `3308.json` |
| 用法骨架 | 见下方命令 |
| 约束检查点 | dump 输出格式无兼容承诺，随版本可变；需 hidumper 权限；SA 须已加载（powermgr 进程） |
| 常见错误 | SA 未加载时无输出 → 根因：SA 3308 run-on-create，未触发前可能未实例化 → 正确做法：先触发一次显示操作再 dump |

```bash
# 取 SA 3308 的 dump 信息
hidumper -s 3308
```
