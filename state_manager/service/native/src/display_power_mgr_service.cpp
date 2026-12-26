/*
 * Copyright (c) 2021-2023 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "display_power_mgr_service.h"
#ifdef HAS_HIVIEWDFX_HISYSEVENT_PART
#include <hisysevent.h>
#endif
#include <file_ex.h>
#include <securec.h>
#include <system_ability_definition.h>
#include "errors.h"
#include "ipc_skeleton.h"
#include "new"
#include "screen_action.h"
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
#include <cinttypes>
#include <mutex>
#include <algorithm>
#include <iterator>
#include <os_account_manager.h>
#endif
#ifdef ENABLE_SENSOR_PART
#include "sensor_agent.h"
#endif
#include "xcollie/watchdog.h"
#include "display_log.h"
#include "display_auto_brightness.h"
#include "display_setting_helper.h"
#include "display_param_helper.h"
#include "permission.h"
#include "power_state_machine_info.h"
#include "setting_provider.h"
#include "ffrt_utils.h"
#ifdef ENABLE_SCREEN_POWER_OFF_STRATEGY
#include "miscellaneous_display_power_strategy.h"
#endif

namespace OHOS {
namespace DisplayPowerMgr {
using namespace OHOS::PowerMgr;
using namespace Rosen;
namespace {
DisplayParamHelper::BootCompletedCallback g_bootCompletedCallback;
FFRTHandle g_screenOffDelayTaskHandle;
const uint32_t GET_DISPLAY_ID_DELAY_MS = 50;
const uint32_t US_PER_MS = 1000;
const uint32_t GET_DISPLAY_ID_RETRY_COUNT = 3;
const uint32_t DEFALUT_DISPLAY_ID = 0;
const uint32_t TEST_MODE = 1;
const uint32_t NORMAL_MODE = 2;
const uint32_t BOOTED_COMPLETE_DELAY_TIME = 2000;
const int32_t ERR_OK = 0;

#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
constexpr uint32_t MAX_SCREEN_NAME_LENGTH = 100;
constexpr int32_t INVALID_USER_ID = -1;
#endif

#define CHECK_PARAM_WITH_RET(value, lower, upper, ret) \
    RETURN_IF_WITH_RET(IS_OUT_RANGE(value, lower, upper), ret)
#define CHECK_PARAM_DURATION_WITH_RET(value, ret) \
    RETURN_IF_WITH_RET(IS_OUT_RANGE(value, 0, 60 * 1000), ret)
}
namespace {
const uint32_t ID_AUTO_SWITCH_CALLBACK = 0;
const uint32_t ID_AUTO_SWITCH_UPDATE = 1;
}

const uint32_t DisplayPowerMgrService::BRIGHTNESS_MIN = DisplayParamHelper::GetMinBrightness();
const uint32_t DisplayPowerMgrService::BRIGHTNESS_DEFAULT = DisplayParamHelper::GetDefaultBrightness();
const uint32_t DisplayPowerMgrService::BRIGHTNESS_MAX = DisplayParamHelper::GetMaxBrightness();
std::atomic_bool DisplayPowerMgrService::isBootCompleted_ = false;
DisplayPowerMgrService::DisplayPowerMgrService() = default;

void DisplayPowerMgrService::Init()
{
    queue_ = std::make_shared<FFRTQueue> ("display_power_mgr_service");
    DISPLAY_HILOGI(COMP_SVC, "DisplayPowerMgrService Create");
    std::vector<uint32_t> displayIds;
    for (uint32_t tryCount = 0; tryCount <= GET_DISPLAY_ID_RETRY_COUNT; tryCount++) {
        displayIds = ScreenAction::GetAllDisplayId();
        if (!displayIds.empty()) {
            break;
        }
        if (tryCount < GET_DISPLAY_ID_RETRY_COUNT) {
            usleep(GET_DISPLAY_ID_DELAY_MS * US_PER_MS);
            DISPLAY_HILOGI(COMP_SVC, "cannot find any display id, retry! count: %{public}u", tryCount + 1);
        } else {
            displayIds.emplace_back(DEFALUT_DISPLAY_ID);
            DISPLAY_HILOGE(COMP_SVC, "cannot find any display id after max retry, fill with 0");
        }
    }
#ifndef FUZZ_COV_TEST
    BrightnessManager::Get().Init(BRIGHTNESS_MAX, BRIGHTNESS_MIN);
#endif
    for (const auto& id: displayIds) {
        DISPLAY_HILOGI(COMP_SVC, "find display, id=%{public}u", id);
        controllerMap_.emplace(id, std::make_shared<ScreenController>(id));
    }

    callback_ = nullptr;
    cbDeathRecipient_ = nullptr;
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    multiScreenCallbackMgr_ = std::make_shared<MultiScreenDisplayStateCallbackManager>();
#endif
    RegisterBootCompletedCallback();
}

void DisplayPowerMgrService::RegisterBootCompletedCallback()
{
    g_bootCompletedCallback = []() {
        isBootCompleted_ = true;
    };
    DisplayParamHelper::RegisterBootCompletedCallback(g_bootCompletedCallback);
}

void DisplayPowerMgrService::Deinit()
{
    UnregisterSettingObservers();
    BrightnessManager::Get().DeInit();
    isBootCompleted_ = false;
}

void DisplayPowerMgrService::Reset()
{
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "reset begin");
    if (queue_) {
        queue_.reset();
        std::lock_guard<ffrt::mutex> lock(screenOffDelayTaskMutex_);
        g_screenOffDelayTaskHandle = nullptr;
        DISPLAY_HILOGI(FEAT_BRIGHTNESS, "destruct display_power_queue");
    }
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "reset end");
}

void DisplayPowerMgrService::HandleBootBrightness()
{
    BrightnessManager::Get().SetDataReady(true);
    BrightnessManager::Get().Init(BRIGHTNESS_MAX, BRIGHTNESS_MIN);
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    std::call_once(initFlag_, [this] {
        SetBootCompletedBrightness();
    });
#else
    std::call_once(initFlag_, [this] {
        SetBootCompletedBrightness();
        FFRTTask task = []() {
            if (auto pms = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance(); pms != nullptr) {
                bool enable = DisplaySettingHelper::GetSettingAutoBrightness();
                DISPLAY_HILOGI(FEAT_BRIGHTNESS, "SetBootCompletedAutoBrightness enable=%{public}d", enable);
                pms->AutoAdjustBrightnessInner(enable, false);
            }
        };
        autoBrightnessQueue_.SetTimer(ID_AUTO_SWITCH_CALLBACK, task);
    });
    RegisterSettingObservers();
#endif
}

void DisplayPowerMgrService::SetBootCompletedBrightness()
{
#ifndef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    uint32_t mainDisplayId = GetMainDisplayIdInner();
    uint32_t currentDisplayId = BrightnessManager::Get().GetCurrentDisplayId(mainDisplayId);
    auto state = GetDisplayStateInner(mainDisplayId);
    BrightnessManager::Get().SetDisplayId(currentDisplayId);
    BrightnessManager::Get().SetDisplayState(currentDisplayId, state, 0);
    BrightnessManager::Get().ProcessOnFirstBooted();
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "SetBootCompletedBrightness currentDisplayId=%{public}d", currentDisplayId);
#else
    // Multi-screen: each ext is bound to its displayId by Init, and state is synced by
    // SetDisplayStateInner/SetMultiScreenDisplayStateInner, so boot only needs ProcessOnFirstBooted.
    BrightnessManager::Get().ProcessOnFirstBooted();
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "SetBootCompletedBrightness multi-screen done");
#endif
}

void DisplayPowerMgrService::RegisterSettingObservers()
{
    uint32_t mainDisplayId = GetMainDisplayIdInner();
    auto iter = controllerMap_.find(mainDisplayId);
    if (iter != controllerMap_.end()) {
        iter->second->RegisterSettingBrightnessObserver();
    }
    // The callback may be fired immediately when the observer is registered
    DisplaySettingHelper::RegisterSettingAutoBrightnessObserver([](const std::string& key) {
        auto pms = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance();
        if (pms == nullptr) {
            return;
        }
        FFRTTask task = []() {
            if (auto pms = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance(); pms != nullptr) {
                pms->AutoBrightnessSettingUpdateFunc();
            }
        };
        pms->autoBrightnessQueue_.SetTimer(ID_AUTO_SWITCH_CALLBACK, task);
    });
}

void DisplayPowerMgrService::UnregisterSettingObservers()
{
    uint32_t mainDisplayId = GetMainDisplayIdInner();
    auto iter = controllerMap_.find(mainDisplayId);
    if (iter != controllerMap_.end()) {
        iter->second->UnregisterSettingBrightnessObserver();
    }
    DisplaySettingHelper::UnregisterSettingAutoBrightnessObserver();
}

void DisplayPowerMgrService::AutoBrightnessSettingUpdateFunc()
{
    bool isSettingEnable = DisplaySettingHelper::GetSettingAutoBrightness();
    bool isSystemEnable = IsAutoAdjustBrightnessInner();
    if (isSettingEnable == isSystemEnable) {
        DISPLAY_HILOGI(FEAT_BRIGHTNESS, "no need change autoAdjustSwitch");
        return;
    }
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "AutoBrightnessSettingUpdateFunc isSettingEnable=%{public}d", isSettingEnable);
    AutoAdjustBrightnessInner(isSettingEnable, false);
    if (!isSettingEnable) {
        ClearOffset();
    }
}

bool DisplayPowerMgrService::SetScreenOnBrightnessInner()
{
    if (!Permission::IsSystem()) {
        return false;
    }
    BrightnessManager::Get().SetScreenOnBrightness();
    return true;
}

bool DisplayPowerMgrService::UpdateScreenPowerStateInner(bool isScreenOn)
{
    DisplayState displayState = isScreenOn ? DisplayState::DISPLAY_ON : DisplayState::DISPLAY_OFF;
    auto iterator = controllerMap_.find(DEFALUT_DISPLAY_ID);
    if (iterator == controllerMap_.end()) {
        iterator = controllerMap_.find(GetMainDisplayIdInner());
        if (iterator == controllerMap_.end()) {
            DISPLAY_HILOGE(COMP_SVC, "UpdateScreenPowerState failed, no controller found");
            return false;
        }
    }
    iterator->second->UpdateCachedState(displayState);
    return true;
}

void DisplayPowerMgrService::ClearOffset()
{
    BrightnessManager::Get().ClearOffset();
}

void DisplayPowerMgrService::ScreenOffDelay(uint32_t id, DisplayState state, uint32_t reason)
{
    isDisplayDelayOff_ = false;
    DISPLAY_HILOGI(COMP_SVC, "ScreenOffDelay %{public}d, %{public}d,  %{public}d", id, state, reason);
    auto iterator = controllerMap_.find(id);
    if (iterator == controllerMap_.end()) {
        return;
    }
    iterator->second->UpdateState(state, reason);
}

bool DisplayPowerMgrService::SetDisplayStateInner(uint32_t id, DisplayState state, uint32_t reason)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    uint32_t ffrtId = ffrt::this_task::get_id();
    DISPLAY_HILOGI(COMP_SVC, "[UL_POWER] SetDisplayState %{public}d, %{public}d, %{public}u, ffrtId=%{public}u",
        id, state, reason, ffrtId);
    auto iterator = controllerMap_.find(id);
    if (iterator == controllerMap_.end()) {
        if (id != DEFALUT_DISPLAY_ID) {
            return false;
        }
        id = GetMainDisplayIdInner();
        iterator = controllerMap_.find(id);
        if (iterator == controllerMap_.end()) {
            return false;
        }
    }
    BrightnessManager::Get().SetDisplayState(id, state, reason);

    if (state == DisplayState::DISPLAY_OFF || state == DisplayState::DISPLAY_DOZE) {
        if (!isDisplayDelayOff_) {
            DISPLAY_HILOGI(COMP_SVC, "screen off immediately");
            bool ret = iterator->second->UpdateState(state, reason);
            if (!ret) {
                UndoSetDisplayStateInner(id, iterator->second->GetState(), reason);
            }
            return ret;
        }
        displayId_ = id;
        displayState_ = state;
        displayReason_ = reason;
        FFRTTask task = [this]() { ScreenOffDelay(displayId_, displayState_, displayReason_); };
        std::lock_guard<ffrt::mutex> lock(screenOffDelayTaskMutex_);
        g_screenOffDelayTaskHandle = FFRTUtils::SubmitDelayTask(task, displayOffDelayMs_, queue_);
        iterator->second->SetDelayOffState();
        return true;
    } else if (state == DisplayState::DISPLAY_ON) {
        if (isDisplayDelayOff_) {
            DISPLAY_HILOGI(COMP_SVC, "need remove delay task");
            std::lock_guard<ffrt::mutex> lock(screenOffDelayTaskMutex_);
            FFRTUtils::CancelTask(g_screenOffDelayTaskHandle, queue_);
            isDisplayDelayOff_ = false;
            iterator->second->SetOnState();
            return true;
        }
    }
    return iterator->second->UpdateState(state, reason);
}

void DisplayPowerMgrService::UndoSetDisplayStateInner(uint32_t id, DisplayState curState, uint32_t reason)
{
    DISPLAY_HILOGI(COMP_SVC, "[UL_POWER]undo brightness SetDisplayState:%{public}u", curState);
    BrightnessManager::Get().SetDisplayState(id, curState, reason);
    if (curState == DisplayState::DISPLAY_ON || curState == DisplayState::DISPLAY_DIM) {
        BrightnessManager::Get().SetScreenOnBrightness();
    }
}

DisplayState DisplayPowerMgrService::GetDisplayStateInner(uint32_t id)
{
    DISPLAY_HILOGD(COMP_SVC, "GetDisplayState %{public}d", id);
    auto iterator = controllerMap_.find(id);
    if (iterator == controllerMap_.end()) {
        if (id != DEFALUT_DISPLAY_ID) {
            return DisplayState::DISPLAY_UNKNOWN;
        }
        id = GetMainDisplayIdInner();
        iterator = controllerMap_.find(id);
        if (iterator == controllerMap_.end()) {
            return DisplayState::DISPLAY_UNKNOWN;
        }
    }
    return iterator->second->GetState();
}

std::vector<uint32_t> DisplayPowerMgrService::GetDisplayIdsInner()
{
    std::vector<uint32_t> ids;
    for (auto& iter: controllerMap_) {
        ids.push_back(iter.first);
    }
    return ids;
}

uint32_t DisplayPowerMgrService::GetMainDisplayIdInner()
{
    uint32_t id = ScreenAction::GetDefaultDisplayId();
    DISPLAY_HILOGD(COMP_SVC, "GetMainDisplayId %{public}d", id);
    return id;
}

bool DisplayPowerMgrService::SetBrightnessInner(uint32_t value, uint32_t displayId, bool continuous)
{
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return false;
    }

    auto brightness = GetSafeBrightness(value);
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "SetBrightness displayId=%{public}u, value=%{public}u, continuous=%{public}d",
        displayId, brightness, continuous);
    return BrightnessManager::Get().SetBrightness(brightness, 0, continuous, displayId);
}

bool DisplayPowerMgrService::DiscountBrightnessInner(double discount, uint32_t displayId)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    CHECK_PARAM_WITH_RET(discount, 0.0, 1.0, false);
    auto iter = controllerMap_.find(displayId);
    if (iter == controllerMap_.end()) {
        return false;
    }
    return BrightnessManager::Get().DiscountBrightness(discount, displayId);
}

bool DisplayPowerMgrService::OverrideBrightnessInner(uint32_t brightness, uint32_t displayId, uint32_t duration)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGI(COMP_SVC, "OverrideBrightness displayId=%{public}u, value=%{public}u, duration=%{public}d",
        displayId, brightness, duration);
    CHECK_PARAM_DURATION_WITH_RET(duration, false);
    auto iter = controllerMap_.find(displayId);
    if (iter == controllerMap_.end()) {
        return false;
    }
    return BrightnessManager::Get().OverrideBrightness(brightness, duration, displayId);
}

bool DisplayPowerMgrService::OverrideDisplayOffDelayInner(uint32_t delayMs)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    if (GetDisplayStateInner(GetMainDisplayIdInner()) != DisplayState::DISPLAY_ON || delayMs == DELAY_TIME_UNSET) {
        isDisplayDelayOff_ = false;
        return isDisplayDelayOff_;
    }
    DISPLAY_HILOGI(COMP_SVC, "OverrideDisplayOffDelay delayMs=%{public}u", delayMs);
    isDisplayDelayOff_ = true;
    displayOffDelayMs_ = delayMs;

    return isDisplayDelayOff_;
}

bool DisplayPowerMgrService::RestoreBrightnessInner(uint32_t displayId, uint32_t duration)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGI(COMP_SVC, "RestoreBrightness displayId=%{public}u, duration=%{public}d",
        displayId, duration);
    CHECK_PARAM_DURATION_WITH_RET(duration, false);
    auto iter = controllerMap_.find(displayId);
    if (iter == controllerMap_.end()) {
        return false;
    }
    bool ret = BrightnessManager::Get().RestoreBrightness(duration, displayId);
    if (ret) {
        return true;
    }
    return iter->second->RestoreBrightness();
}

uint32_t DisplayPowerMgrService::GetBrightnessInner(uint32_t displayId)
{
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "GetBrightness displayId=%{public}u", displayId);
    auto iter = controllerMap_.find(displayId);
    if (iter == controllerMap_.end()) {
        return BRIGHTNESS_OFF;
    }
    return BrightnessManager::Get().GetBrightness(displayId);
}

uint32_t DisplayPowerMgrService::GetDefaultBrightnessInner()
{
    return BRIGHTNESS_DEFAULT;
}

uint32_t DisplayPowerMgrService::GetMaxBrightnessInner()
{
    return BRIGHTNESS_MAX;
}

uint32_t DisplayPowerMgrService::GetMinBrightnessInner()
{
    return BRIGHTNESS_MIN;
}

bool DisplayPowerMgrService::AdjustBrightnessInner(uint32_t id, int32_t value, uint32_t duration)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "AdjustBrightness %{public}d, %{public}d, %{public}d",
                   id, value, duration);
    CHECK_PARAM_DURATION_WITH_RET(duration, false);
    auto iterator = controllerMap_.find(id);
    if (iterator == controllerMap_.end()) {
        return false;
    }
    bool ret = BrightnessManager::Get().SetBrightness(value, duration, false, id);
    if (ret) {
        return true;
    }
    return iterator->second->SetBrightness(value, duration);
}

bool DisplayPowerMgrService::IsSupportLightSensor()
{
    return BrightnessManager::Get().IsSupportLightSensor();
}

bool DisplayPowerMgrService::IsAutoAdjustBrightnessInner(uint32_t displayId)
{
    return BrightnessManager::Get().IsAutoAdjustBrightness(displayId);
}

bool DisplayPowerMgrService::AutoAdjustBrightnessInner(bool enable, bool updateSetting, uint32_t displayId)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    // Use mutex to synchronize BrightnessManager::AutoAdjustBrightness + autoBrightnessQueue_ operations,
    // ensuring atomic brightness adjustment and avoiding data races across threads.
    std::lock_guard lock(autoBrightnessMutex_);
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "AutoAdjustBrightness start, enable: %{public}d, displayId: %{public}u",
        enable, displayId);
    auto ret = BrightnessManager::Get().AutoAdjustBrightness(enable, displayId);
    if (!ret || !updateSetting) {
        return ret;
    }
#ifndef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    autoBrightnessQueue_.CancelAllTimer();
    FFRTTask task = [enable]() {
        if (DisplaySettingHelper::GetSettingAutoBrightness() != enable) {
            DisplaySettingHelper::SetSettingAutoBrightness(enable);
            DISPLAY_HILOGI(FEAT_BRIGHTNESS, "AutoAdjustBrightness write setting: %{public}d", enable);
        } else {
            DISPLAY_HILOGI(FEAT_BRIGHTNESS, "AutoAdjustBrightness skip write same setting: %{public}d", enable);
        }
    };
    autoBrightnessQueue_.SetTimer(ID_AUTO_SWITCH_UPDATE, task);
#endif
    return ret;
}

bool DisplayPowerMgrService::RegisterCallbackInner(sptr<IDisplayPowerCallback> callback)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    std::lock_guard lock(mutex_);
    DISPLAY_HILOGI(COMP_SVC, "RegisterCallback");
    if (callback_ != nullptr) {
        DISPLAY_HILOGI(COMP_SVC, "Callback function exist");
        return false;
    }
    callback_ = callback;
    sptr<IRemoteObject> remote = callback_->AsObject();
    if (!remote->IsProxyObject()) {
        DISPLAY_HILOGE(COMP_FWK, "Callback is not proxy");
        return false;
    }
    if (cbDeathRecipient_ == nullptr) {
        cbDeathRecipient_ = new CallbackDeathRecipient();
    }
    remote->AddDeathRecipient(cbDeathRecipient_);
    return true;
}

bool DisplayPowerMgrService::BoostBrightnessInner(int32_t timeoutMs, uint32_t displayId)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "Timing boost brightness: %{public}d, id: %{public}d", timeoutMs, displayId);
    RETURN_IF_WITH_RET(timeoutMs <= 0, false);
    auto iter = controllerMap_.find(displayId);
    RETURN_IF_WITH_RET(iter == controllerMap_.end(), false);
    return BrightnessManager::Get().BoostBrightness(timeoutMs, 0, displayId);
}

bool DisplayPowerMgrService::CancelBoostBrightnessInner(uint32_t displayId)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "Cancel boost brightness, id: %{public}d", displayId);
    auto iter = controllerMap_.find(displayId);
    RETURN_IF_WITH_RET(iter == controllerMap_.end(), false);
    bool ret = BrightnessManager::Get().CancelBoostBrightness(0, displayId);
    if (ret) {
        return true;
    }
    return iter->second->CancelBoostBrightness();
}

uint32_t DisplayPowerMgrService::GetDeviceBrightnessInner(uint32_t displayId, bool useHbm)
{
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "GetDeviceBrightness displayId=%{public}u useHbm=%{public}d", displayId, useHbm);
    auto iter = controllerMap_.find(displayId);
    if (iter == controllerMap_.end()) {
        return BRIGHTNESS_OFF;
    }
    return BrightnessManager::Get().GetDeviceBrightness(useHbm, displayId);
}

bool DisplayPowerMgrService::SetCoordinatedInner(bool coordinated, uint32_t displayId)
{
    if (!Permission::IsSystem()) {
        return false;
    }
    DISPLAY_HILOGD(FEAT_STATE, "Set coordinated=%{public}d, displayId=%{public}u", coordinated, displayId);
    auto iter = controllerMap_.find(displayId);
    RETURN_IF_WITH_RET(iter == controllerMap_.end(), false);
    iter->second->SetCoordinated(coordinated);
    return true;
}

uint32_t DisplayPowerMgrService::SetLightBrightnessThresholdInner(
    std::vector<int32_t> threshold, sptr<IDisplayBrightnessCallback> callback)
{
    if (!Permission::IsSystem()) {
        return static_cast<uint32_t>(ERR_PERMISSION_DENIED);
    }
    return BrightnessManager::Get().SetLightBrightnessThreshold(threshold, callback);
}

void DisplayPowerMgrService::NotifyStateChangeCallback(uint32_t displayId, DisplayState state, uint32_t reason)
{
    std::lock_guard lock(mutex_);
    if (callback_ != nullptr) {
        callback_->OnDisplayStateChanged(displayId, state, reason);
    }
}

#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
DisplayErrors DisplayPowerMgrService::SetMultiScreenDisplayStateInner(uint64_t displayId,
    const std::string& screenName, DisplayState state, uint32_t reason)
{
    DISPLAY_HILOGI(COMP_SVC,
        "[UL_POWER_IVI] SetMultiScreenDisplayStateInner displayId=%{public}" PRIu64 ", screenName=%{public}s,"
        " state=%{public}u, reason=%{public}u",
        displayId, screenName.c_str(), static_cast<uint32_t>(state), reason);
    if (!Permission::IsSystem()) {
        DISPLAY_HILOGI(COMP_SVC, "SetMultiScreenDisplayStateInner failed, System permission intercept");
        return DisplayErrors::ERR_SYSTEM_API_DENIED;
    }
    if (!Permission::IsNativePermissionGranted("ohos.permission.MULTI_SCREEN_MANAGER")) {
        DISPLAY_HILOGI(COMP_SVC,
            "SetMultiScreenDisplayStateInner failed, The caller does not have the permission");
        return DisplayErrors::ERR_PERMISSION_DENIED;
    }
    if (state != DisplayState::DISPLAY_ON && state != DisplayState::DISPLAY_OFF) {
        DISPLAY_HILOGE(COMP_SVC, "invalid state=%{public}u for multi-screen, only ON/OFF supported",
            static_cast<uint32_t>(state));
        return DisplayErrors::ERR_PARAM_INVALID;
    }
    if (screenName.length() > MAX_SCREEN_NAME_LENGTH) {
        DISPLAY_HILOGE(COMP_SVC, "invalid screenName length=%{public}zu, max=%{public}u",
            screenName.length(), MAX_SCREEN_NAME_LENGTH);
        return DisplayErrors::ERR_PARAM_INVALID;
    }
    std::shared_ptr<ScreenController> controller;
    {
        std::lock_guard<ffrt::mutex> lock(controllerMapMutex_);
        auto it = controllerMap_.find(displayId);
        if (it == controllerMap_.end()) {
            DISPLAY_HILOGI(COMP_SVC, "displayId=%{public}" PRIu64 " not in map, creating dynamically", displayId);
            it = controllerMap_.emplace(displayId,
                std::make_shared<ScreenController>(static_cast<uint32_t>(displayId))).first;
        }
        controller = it->second;
    }

    std::lock_guard<ffrt::mutex> lock(controller->GetScreenLock());
    if (controller->GetState() == state) {
        DISPLAY_HILOGI(COMP_SVC, "same state=%{public}u, skip", static_cast<uint32_t>(state));
        return DisplayErrors::ERR_OK;
    }

    BrightnessManager::Get().SetDisplayState(static_cast<uint32_t>(displayId), state, reason);
    bool ret = controller->UpdateMultiScreenState(state, reason, screenName);
    if (!ret) {
        DISPLAY_HILOGE(COMP_SVC, "[UL_POWER_IVI] undo brightness, UpdateMultiScreenState failed");
        UndoSetDisplayStateInner(static_cast<uint32_t>(displayId), controller->GetState(), reason);
        return DisplayErrors::ERR_STATE_CHANGE_FAILED;
    }
    NotifyMultiScreenStateChanged(displayId, screenName, state, reason, controller);
    return DisplayErrors::ERR_OK;
}

DisplayErrors DisplayPowerMgrService::GetMultiScreenDisplayStateInner(uint64_t displayId, DisplayState& state)
{
    DISPLAY_HILOGI(COMP_SVC, "GetMultiScreenDisplayStateInner displayId=%{public}" PRIu64, displayId);
    if (!Permission::IsSystem()) {
        DISPLAY_HILOGI(COMP_SVC, "GetMultiScreenDisplayStateInner failed, System permission intercept");
        state = DisplayState::DISPLAY_UNKNOWN;
        return DisplayErrors::ERR_SYSTEM_API_DENIED;
    }
    if (!Permission::IsNativePermissionGranted("ohos.permission.MULTI_SCREEN_MANAGER")) {
        DISPLAY_HILOGI(COMP_SVC,
            "GetMultiScreenDisplayStateInner failed, The caller does not have the permission");
        state = DisplayState::DISPLAY_UNKNOWN;
        return DisplayErrors::ERR_PERMISSION_DENIED;
    }
    std::shared_ptr<ScreenController> controller;
    {
        std::lock_guard<ffrt::mutex> lock(controllerMapMutex_);
        auto it = controllerMap_.find(displayId);
        if (it == controllerMap_.end()) {
            DISPLAY_HILOGI(COMP_SVC, "displayId=%{public}" PRIu64 " not in map, creating dynamically", displayId);
            it = controllerMap_.emplace(displayId,
                std::make_shared<ScreenController>(static_cast<uint32_t>(displayId))).first;
        }
        controller = it->second;
    }
    std::lock_guard<ffrt::mutex> lock(controller->GetScreenLock());
    state = controller->GetState();
    return DisplayErrors::ERR_OK;
}

DisplayErrors DisplayPowerMgrService::GetAllMultiScreenDisplayStateInner(
    std::map<uint64_t, int32_t>& states)
{
    if (!Permission::IsSystem()) {
        DISPLAY_HILOGI(COMP_SVC, "GetAllMultiScreenDisplayStateInner failed, System permission intercept");
        return DisplayErrors::ERR_SYSTEM_API_DENIED;
    }
    if (!Permission::IsNativePermissionGranted("ohos.permission.MULTI_SCREEN_MANAGER")) {
        DISPLAY_HILOGI(COMP_SVC,
            "GetAllMultiScreenDisplayStateInner failed, The caller does not have the permission");
        return DisplayErrors::ERR_PERMISSION_DENIED;
    }
    std::lock_guard<ffrt::mutex> lock(controllerMapMutex_);
    for (auto& iter : controllerMap_) {
        states[iter.first] = static_cast<int32_t>(iter.second->GetState());
    }
    return DisplayErrors::ERR_OK;
}

DisplayErrors DisplayPowerMgrService::RegisterMultiScreenDisplayStateCallbackInner(
    sptr<IMultiScreenDisplayStateCallback> callback, uint64_t displayId)
{
    DISPLAY_HILOGI(COMP_SVC, "RegisterMultiScreenDisplayStateCallbackInner displayId=%{public}" PRIu64, displayId);
    if (!Permission::IsSystem()) {
        DISPLAY_HILOGI(COMP_SVC, "RegisterMultiScreenDisplayStateCallbackInner failed, System permission intercept");
        return DisplayErrors::ERR_SYSTEM_API_DENIED;
    }
    if (!Permission::IsNativePermissionGranted("ohos.permission.MULTI_SCREEN_MANAGER")) {
        DISPLAY_HILOGI(COMP_SVC,
            "RegisterMultiScreenDisplayStateCallbackInner failed, The caller does not have the permission");
        return DisplayErrors::ERR_PERMISSION_DENIED;
    }
    if (callback == nullptr) {
        DISPLAY_HILOGE(COMP_SVC, "callback is nullptr");
        return DisplayErrors::ERR_PARAM_INVALID;
    }
    return multiScreenCallbackMgr_->Register(callback->AsObject(), displayId)
        ? DisplayErrors::ERR_OK : DisplayErrors::ERR_REGISTRATION_FAILED;
}

DisplayErrors DisplayPowerMgrService::UnregisterMultiScreenDisplayStateCallbackInner(
    sptr<IMultiScreenDisplayStateCallback> callback, uint64_t displayId)
{
    DISPLAY_HILOGI(COMP_SVC, "UnregisterMultiScreenDisplayStateCallbackInner displayId=%{public}" PRIu64, displayId);
    if (!Permission::IsSystem()) {
        DISPLAY_HILOGI(COMP_SVC, "UnregisterMultiScreenDisplayStateCallbackInner failed, System permission intercept");
        return DisplayErrors::ERR_SYSTEM_API_DENIED;
    }
    if (!Permission::IsNativePermissionGranted("ohos.permission.MULTI_SCREEN_MANAGER")) {
        DISPLAY_HILOGI(COMP_SVC,
            "UnregisterMultiScreenDisplayStateCallbackInner failed, The caller does not have the permission");
        return DisplayErrors::ERR_PERMISSION_DENIED;
    }
    if (callback == nullptr) {
        DISPLAY_HILOGE(COMP_SVC, "callback is nullptr");
        return DisplayErrors::ERR_PARAM_INVALID;
    }
    return multiScreenCallbackMgr_->Unregister(callback->AsObject(), displayId)
        ? DisplayErrors::ERR_OK : DisplayErrors::ERR_REGISTRATION_FAILED;
}

void DisplayPowerMgrService::NotifyMultiScreenStateChanged(uint64_t displayId, const std::string& screenName,
    DisplayState state, uint32_t reason, const std::shared_ptr<ScreenController>& controller)
{
    DISPLAY_HILOGI(COMP_SVC,
        "NotifyMultiScreenStateChanged displayId=%{public}" PRIu64 ", screenName=%{public}s,"
        " state=%{public}u, reason=%{public}u",
        displayId, screenName.c_str(), static_cast<uint32_t>(state), reason);
    if (multiScreenCallbackMgr_ == nullptr) {
        DISPLAY_HILOGE(COMP_SVC, "multiScreenCallbackMgr_ is nullptr, skip notify");
        return;
    }

    multiScreenCallbackMgr_->Notify(displayId, screenName, state, reason);
    auto [userId, isMainScreen] = GetUserMainScreenInfo(displayId, controller);
    if (!isMainScreen) {
        DISPLAY_HILOGI(COMP_SVC, "displayId %{public}" PRIu64 " Not user %{public}d main screen", displayId, userId);
        return;
    }
    multiScreenCallbackMgr_->PublishSystemCommonEvent(userId, state, reason,
        IsWholeMachineScreenStateChanged(displayId, state));
}

void DisplayPowerMgrService::OnUserSwitched(int32_t userId, uint64_t displayId)
{
    if (multiScreenCallbackMgr_ == nullptr) {
        DISPLAY_HILOGW(COMP_SVC, "OnUserSwitched multiScreenCallbackMgr_ is nullptr, skip");
        return;
    }
    std::shared_ptr<ScreenController> controller;
    {
        std::lock_guard<ffrt::mutex> lock(controllerMapMutex_);
        auto iter = controllerMap_.find(displayId);
        if (iter != controllerMap_.end()) {
            controller = iter->second;
        }
    }
    if (controller == nullptr) {
        DISPLAY_HILOGI(COMP_SVC,
            "OnUserSwitched no controller for displayId=%{public}" PRIu64 ", skip", displayId);
        return;
    }
    std::lock_guard<ffrt::mutex> lock(controller->GetScreenLock());
    DisplayState state = controller->GetState();
    constexpr uint32_t reason = 0;
    DISPLAY_HILOGI(COMP_SVC,
        "OnUserSwitched userId=%{public}d, displayId=%{public}" PRIu64 ", state=%{public}u",
        userId, displayId, static_cast<uint32_t>(state));
    multiScreenCallbackMgr_->PublishSystemCommonEvent(userId, state, reason,
        IsWholeMachineScreenStateChanged(displayId, state));
}

void DisplayPowerMgrService::PostUserSwitched(int32_t userId, uint64_t displayId)
{
    if (queue_ == nullptr) {
        DISPLAY_HILOGW(COMP_SVC, "PostUserSwitched queue_ is null, skip userId=%{public}d", userId);
        return;
    }
    auto self = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance();
    queue_->submit([self, userId, displayId]() {
        if (self != nullptr) {
            self->OnUserSwitched(userId, displayId);
        }
    });
}

std::pair<int32_t, bool> DisplayPowerMgrService::GetUserMainScreenInfo(
    uint64_t displayId, const std::shared_ptr<ScreenController>& controller)
{
    int32_t userId = INVALID_USER_ID;
    ErrCode err = AccountSA::OsAccountManager::GetForegroundOsAccountLocalId(
        static_cast<uint32_t>(displayId), userId);
    if (err != ERR_OK) {
        DISPLAY_HILOGI(COMP_SVC,
            "GetUserMainScreenInfo query failed displayId=%{public}" PRIu64 ", err=%{public}d, skip",
            displayId, err);
        return {INVALID_USER_ID, false};
    }

    uint64_t mainDisplayId = 0;
    ErrCode errMain = AccountSA::OsAccountManager::GetForegroundOsAccountDisplayId(userId, mainDisplayId);
    if (errMain != ERR_OK) {
        DISPLAY_HILOGI(COMP_SVC,
            "GetUserMainScreenInfo query main display failed userId=%{public}d, err=%{public}d, skip",
            userId, errMain);
        return {INVALID_USER_ID, false};
    }
    bool isMainScreen = (mainDisplayId == displayId);
    DISPLAY_HILOGD(COMP_SVC,
        "GetUserMainScreenInfo displayId=%{public}" PRIu64 ", userId=%{public}d, mainDisplayId=%{public}" PRIu64
        ", isMainScreen=%{public}d",
        displayId, userId, mainDisplayId, isMainScreen);
    return {userId, isMainScreen};
}

bool DisplayPowerMgrService::IsWholeMachineScreenStateChanged(uint64_t displayId, DisplayState state)
{
    std::lock_guard<ffrt::mutex> lock(controllerMapMutex_);
    bool isNowAnyOn = (state == DisplayState::DISPLAY_ON || state == DisplayState::DISPLAY_DIM);

    for (const auto& iter : controllerMap_) {
        if (iter.first == displayId) {
            continue;
        }
        auto [userId, isMainScreen] = GetUserMainScreenInfo(iter.first, iter.second);
        if (!isMainScreen) {
            continue;
        }
        DisplayState s = iter.second->GetState();
        if (s == DisplayState::DISPLAY_ON || s == DisplayState::DISPLAY_DIM) {
            isNowAnyOn = true;
            break;
        }
    }
    bool changed = (isPrevAnyOn_ != isNowAnyOn);
    DISPLAY_HILOGI(COMP_SVC, "IsWholeMachineScreenStateChanged displayId=%{public}" PRIu64 ", state=%{public}u,"
        " nowAnyOn=%{public}d, prevAnyOn=%{public}d, changed=%{public}d",
        displayId, static_cast<uint32_t>(state), isNowAnyOn, isPrevAnyOn_, changed);
    isPrevAnyOn_ = isNowAnyOn;
    return changed;
}

void DisplayPowerMgrService::SetScreenOnBrightness(uint32_t displayId)
{
    BrightnessManager::Get().SetScreenOnBrightness(displayId);
}
#endif

ErrCode DisplayPowerMgrService::SetMultiScreenDisplayState(uint64_t displayId, const std::string& screenName,
    uint32_t state, uint32_t reason, int32_t& retCode)
{
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetMultiScreenDisplayState");
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    DisplayErrors err = SetMultiScreenDisplayStateInner(displayId, screenName,
        static_cast<DisplayState>(state), reason);
    retCode = static_cast<int32_t>(err);
#else
    retCode = static_cast<int32_t>(DisplayErrors::ERR_OK);
#endif
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetMultiScreenDisplayState(uint64_t displayId, int32_t& displayState,
    int32_t& retCode)
{
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetMultiScreenDisplayState");
    displayState = static_cast<int32_t>(DisplayState::DISPLAY_UNKNOWN);
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    DisplayState state = DisplayState::DISPLAY_UNKNOWN;
    DisplayErrors err = GetMultiScreenDisplayStateInner(displayId, state);
    displayState = static_cast<int32_t>(state);
    retCode = static_cast<int32_t>(err);
#else
    retCode = static_cast<int32_t>(DisplayErrors::ERR_OK);
#endif
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetAllMultiScreenDisplayState(std::map<uint64_t, int32_t>& states,
    int32_t& retCode)
{
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetAllMultiScreenDisplayState");
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    DisplayErrors err = GetAllMultiScreenDisplayStateInner(states);
    retCode = static_cast<int32_t>(err);
#else
    retCode = static_cast<int32_t>(DisplayErrors::ERR_OK);
#endif
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::RegisterMultiScreenDisplayStateCallback(
    const sptr<IMultiScreenDisplayStateCallback>& callback, uint64_t displayId, int32_t& retCode)
{
    DisplayXCollie displayXCollie("DisplayPowerMgrService::RegisterMultiScreenDisplayStateCallback");
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    DisplayErrors err = RegisterMultiScreenDisplayStateCallbackInner(callback, displayId);
    retCode = static_cast<int32_t>(err);
#else
    retCode = static_cast<int32_t>(DisplayErrors::ERR_OK);
#endif
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::UnregisterMultiScreenDisplayStateCallback(
    const sptr<IMultiScreenDisplayStateCallback>& callback, uint64_t displayId, int32_t& retCode)
{
    DisplayXCollie displayXCollie("DisplayPowerMgrService::UnregisterMultiScreenDisplayStateCallback");
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    DisplayErrors err = UnregisterMultiScreenDisplayStateCallbackInner(callback, displayId);
    retCode = static_cast<int32_t>(err);
#else
    retCode = static_cast<int32_t>(DisplayErrors::ERR_OK);
#endif
    return ERR_OK;
}

void DisplayPowerMgrService::DumpDisplayInfo(std::string& result)
{
    for (auto& iter: controllerMap_) {
        auto control = iter.second;
        result.append("Display Id=").append(std::to_string(iter.first));
        result.append(" State=").append(std::to_string(static_cast<uint32_t>(BrightnessManager::Get().GetState())));
        result.append(" Discount=").append(std::to_string(BrightnessManager::Get().GetDiscount()));
        result.append(" Brightness=").append(std::to_string(BrightnessManager::Get().GetBrightness()));
        if (BrightnessManager::Get().IsBrightnessOverridden()) {
            result.append(" OverrideBrightness=")
                .append(std::to_string(BrightnessManager::Get().GetScreenOnBrightness()));
        }
        if (BrightnessManager::Get().IsBrightnessBoosted()) {
            result.append(" BoostBrightness=")
                .append(std::to_string(BrightnessManager::Get().GetScreenOnBrightness()));
        }
        result.append("\n");
        result.append("DeviceBrightness=");
        result.append(std::to_string(BrightnessManager::Get().GetDeviceBrightness())).append("\n");
    }
}

int32_t DisplayPowerMgrService::Dump(int32_t fd, const std::vector<std::u16string>& args)
{
    if (!isBootCompleted_) {
        return ERR_NO_INIT;
    }
    if (!Permission::IsSystem()) {
        return ERR_PERMISSION_DENIED;
    }
    std::string result("DISPLAY POWER MANAGER DUMP:\n");
    DumpDisplayInfo(result);
#ifdef ENABLE_SENSOR_PART
    result.append("Support Ambient Light: ");
    result.append(IsSupportLightSensor() ? "TRUE" : "FALSE");
    result.append("\n");

    result.append("Auto Adjust Brightness: ");
    result.append(IsAutoAdjustBrightnessInner() ? "ON" : "OFF");
    result.append("\n");
#endif

    result.append("Brightness Limits: ").append("Max=" + std::to_string(GetMaxBrightnessInner()) + " ");
    result.append("Min=" + std::to_string(GetMinBrightnessInner()) + " ");
    result.append("Default=" + std::to_string(GetDefaultBrightnessInner())).append("\n");

    if (!SaveStringToFd(fd, result)) {
        DISPLAY_HILOGE(COMP_SVC, "Failed to save dump info to fd");
    }
    return ERR_OK;
}

uint32_t DisplayPowerMgrService::GetSafeBrightness(uint32_t value)
{
    auto brightnessValue = value;
    if (brightnessValue > BRIGHTNESS_MAX) {
        DISPLAY_HILOGD(FEAT_BRIGHTNESS, "brightness value is greater than max, value=%{public}u", value);
        brightnessValue = BRIGHTNESS_MAX;
    }
    if (brightnessValue < BRIGHTNESS_MIN) {
        DISPLAY_HILOGD(FEAT_BRIGHTNESS, "brightness value is less than min, value=%{public}u", value);
        brightnessValue = BRIGHTNESS_MIN;
    }
    return brightnessValue;
}

double DisplayPowerMgrService::GetSafeDiscount(double discount, uint32_t brightness)
{
    auto safeDiscount = discount;
    if (safeDiscount > DISCOUNT_MAX) {
        DISPLAY_HILOGD(COMP_SVC, "discount value is greater than max, discount=%{public}lf", discount);
        safeDiscount = DISCOUNT_MAX;
    }
    if (safeDiscount < DISCOUNT_MIN) {
        DISPLAY_HILOGD(COMP_SVC, "discount value is less than min, discount=%{public}lf", discount);
        safeDiscount = DISCOUNT_MIN;
    }
    if (static_cast<uint32_t>(BRIGHTNESS_MIN / safeDiscount) > BRIGHTNESS_MAX) {
        DISPLAY_HILOGD(COMP_SVC, "brightness than max, brightness=%{public}u, discount=%{public}lf",
                       static_cast<uint32_t>(BRIGHTNESS_MIN / safeDiscount), discount);
        safeDiscount = static_cast<double>(BRIGHTNESS_MIN / static_cast<double>(brightness));
    }

    return safeDiscount;
}

DisplayErrors DisplayPowerMgrService::GetError()
{
    DisplayErrors tmpError = static_cast<DisplayErrors>(lastError_.load());
    lastError_ = static_cast<int32_t>(DisplayErrors::ERR_OK);
    return tmpError;
}

void DisplayPowerMgrService::UnregisterCallbackInner()
{
    std::lock_guard lock(mutex_);
    callback_ = nullptr;
}

void DisplayPowerMgrService::CallbackDeathRecipient::OnRemoteDied(const wptr<IRemoteObject>& remote)
{
    DISPLAY_HILOGI(COMP_SVC, "CallbackDeathRecipient OnRemoteDied");
    auto pms = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance();
    if (pms == nullptr) {
        DISPLAY_HILOGI(COMP_SVC, "OnRemoteDied no service");
        return;
    }

    pms->UnregisterCallbackInner();
}

#ifdef ENABLE_SCREEN_POWER_OFF_STRATEGY
void DisplayPowerMgrService::InvokerDeathRecipient::OnRemoteDied(const wptr<IRemoteObject>& remote)
{
    DISPLAY_HILOGI(COMP_SVC, "OnRemoteDied Called");
    auto remoteObj = remote.promote();
    if (!remoteObj) {
        DISPLAY_HILOGI(COMP_SVC, "proxy no longer exists, return early");
        return;
    }
    DISPLAY_HILOGI(COMP_SVC, "the client using %{public}s has died", interfaceName_.c_str());
    auto dpms = DelayedSpSingleton<DisplayPowerMgrService>::GetInstance();
    if (!dpms) {
        DISPLAY_HILOGE(COMP_SVC, "cannot get DisplayPowerMgrService, return early");
        return;
    }
    if (!callback_) {
        DISPLAY_HILOGE(COMP_SVC, "callback is null");
        return;
    }
    callback_(dpms);
}
#endif

/**
* @brief Function to limit maximum screen brightness
* @param value  The max brightness level that needs to be restricted
* @param displayId  The id of the display to set max brightness
* @param mode  0 = default mode, set param value as maxBrightness;
*               1 = enter testMode, when running unittest set maxBrightness to default value;
*               2 = exit testMode
* @return false = set failed; true = set Sucess
*/
bool DisplayPowerMgrService::SetMaxBrightnessInner(double value, uint32_t displayId, uint32_t mode)
{
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        DISPLAY_HILOGE(COMP_SVC, "SetMaxBrightness Permission Error!");
        return false;
    }
    CHECK_PARAM_WITH_RET(value, 0.0, 1.0, false);
    if (mode == TEST_MODE) {
        isInTestMode_ = true;
        DISPLAY_HILOGI(COMP_SVC, "SetMaxBrightness enter TestMode");
    }
    if (mode == NORMAL_MODE) {
        isInTestMode_ = false;
        DISPLAY_HILOGI(COMP_SVC, "SetMaxBrightness cancel TestMode");
    }
    if (isInTestMode_) {
        DISPLAY_HILOGI(COMP_SVC, "in the TestMode SetMaxBrightness to Default Value!");
        double maxBrightness = 1.0;
        return BrightnessManager::Get().SetMaxBrightness(maxBrightness, displayId);
    }
    return BrightnessManager::Get().SetMaxBrightness(value, displayId);
}

/**
* @brief Function to limit maximum screen brightness
* @param maxNit  The max brightness Nit that needs to be restricted
* @param mode  0 = default mode, set param value as maxBrightness;
*               1 = enter testMode, when running unittest set maxBrightness to default value;
*               2 = exit testMode
* @return false = set failed; true = set Sucess
*/
bool DisplayPowerMgrService::SetMaxBrightnessNitInner(uint32_t maxNit, uint32_t mode)
{
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        DISPLAY_HILOGE(COMP_SVC, "SetMaxBrightness Permission Error!");
        return false;
    }
    CHECK_PARAM_WITH_RET(maxNit, 0, 100 * 1000, false);
    if (mode == TEST_MODE) {
        isInTestMode_ = true;
        DISPLAY_HILOGI(COMP_SVC, "SetMaxBrightness enter TestMode");
    }
    if (mode == NORMAL_MODE) {
        isInTestMode_ = false;
        DISPLAY_HILOGI(COMP_SVC, "SetMaxBrightness cancel TestMode");
    }
    if (isInTestMode_) {
        DISPLAY_HILOGI(COMP_SVC, "in the TestMode SetMaxBrightness to Default Value!");
        uint32_t default_max_nit = 600;
        return BrightnessManager::Get().SetMaxBrightnessNit(default_max_nit);
    }
    return BrightnessManager::Get().SetMaxBrightnessNit(maxNit);
}

int DisplayPowerMgrService::NotifyScreenPowerStatusInner(uint32_t displayId, uint32_t displayPowerStatus)
{
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return -1; // -1 means failed
    }
    DISPLAY_HILOGI(COMP_SVC, "[UL_POWER]NotifyScreenPowerStatus displayId=%{public}u, Status=%{public}u", displayId,
        displayPowerStatus);
    return BrightnessManager::Get().NotifyScreenPowerStatus(displayId, displayPowerStatus);
}

#ifdef ENABLE_SCREEN_POWER_OFF_STRATEGY
int32_t DisplayPowerMgrService::SetScreenPowerOffStrategyInner(PowerOffStrategy strategy,
    PowerMgr::StateChangeReason reason, const sptr<IRemoteObject>& token)
{
    static sptr<IRemoteObject> thisInterfaceInvoker = nullptr;
    static std::mutex localMutex_;
    static sptr<InvokerDeathRecipient> drt =
        sptr<InvokerDeathRecipient>::MakeSptr(__func__, [this](const sptr<DisplayPowerMgrService>& dpms) {
            DISPLAY_HILOGE(COMP_SVC, "client dead! reset specific screen power strategy");
            MiscellaneousDisplayPowerStrategy::GetInstance().SetStrategy(PowerOffStrategy::STRATEGY_ALL,
                PowerMgr::StateChangeReason::STATE_CHANGE_REASON_UNKNOWN);
        });
    if (!Permission::IsSystem()) {
        return static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    localMutex_.lock();
    if (token && token->IsProxyObject() && token != thisInterfaceInvoker) {
        // The strategyMutex_ only ensures that the "remove, assign, add" actions for THIS drt are thread safe.
        // AddDeathRecipient/RemoveDeathRecipient are thread safe theirselves.
        // Different remote objects(invokers) do not interfere wich each other
        // Different DeathRecipients for the same invoker do not interfere wich each other
        // Only one RemoteObject may hold the death recipient defined in this method and only once.
        if (thisInterfaceInvoker) {
            thisInterfaceInvoker->RemoveDeathRecipient(drt);
        } // removed from the old invoker
        thisInterfaceInvoker = token;
        thisInterfaceInvoker->AddDeathRecipient(drt); // added to the new invoker
    }
    localMutex_.unlock();
    DISPLAY_HILOGI(COMP_SVC, "strategy =%{public}d, reason = %{public}u, CallingPid = %{public}d, uid = %{public}d",
        strategy, reason, IPCSkeleton::GetCallingPid(), IPCSkeleton::GetCallingAppUid());
    MiscellaneousDisplayPowerStrategy::GetInstance().SetStrategy(strategy, reason);
    return static_cast<int32_t>(DisplayErrors::ERR_OK);
}
#endif

ErrCode DisplayPowerMgrService::SetScreenDisplayState(uint64_t screenId, uint32_t state, uint32_t reason)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetScreenDisplayState");
    if (!Permission::IsSystem()) {
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    Rosen::ScreenPowerState status = Rosen::ScreenPowerState::POWER_ON;
    if (state == static_cast<uint32_t>(DisplayState::DISPLAY_ON)) {
        status = Rosen::ScreenPowerState::POWER_ON;
    } else if (state == static_cast<uint32_t>(DisplayState::DISPLAY_OFF)) {
        status = Rosen::ScreenPowerState::POWER_OFF;
    } else {
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    bool ret = Rosen::DisplayManagerLite::GetInstance().SetScreenPowerById(static_cast<Rosen::ScreenId>(screenId),
        status, static_cast<Rosen::PowerStateChangeReason>(reason));
    DISPLAY_HILOGI(COMP_SVC,
        "SetScreenDisplayState, screenId: %{public}u, status: %{public}u, reason: %{public}u, ret: %{public}u",
        static_cast<uint32_t>(screenId), status, reason, ret);
    if (ret == false) {
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    if (state == static_cast<uint32_t>(DisplayState::DISPLAY_ON)) {
        BrightnessManager::Get().SetScreenOnBrightness();
    }
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetDisplayState(uint32_t id, uint32_t state, uint32_t reason, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetDisplayState");
    result = SetDisplayStateInner(id, static_cast<DisplayState>(state), reason);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetDisplayState(uint32_t id, int32_t& displayState)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetDisplayState");
    displayState = static_cast<int32_t>(GetDisplayStateInner(id));
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetDisplayIds(std::vector<uint32_t>& ids)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetDisplayIds");
    auto idsTemp = GetDisplayIdsInner();
    ids = std::move(idsTemp);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetMainDisplayId(uint32_t& id)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetMainDisplayId");
    id = GetMainDisplayIdInner();
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetForcedBrightness(double value, uint32_t displayId, uint32_t duration,
    BrightnessValueType valueType, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetForcedBrightness");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    int MAX_NITS = 1000 * 1000;
    CHECK_PARAM_WITH_RET(value, -1 * MAX_NITS, MAX_NITS, false);
    CHECK_PARAM_DURATION_WITH_RET(duration, static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID));
    DISPLAY_HILOGI(COMP_SVC, "SetForcedBrightness value=%{public}.2f, duration=%{public}u, valueType=%{public}d",
        value, duration, static_cast<int>(valueType));
    if (valueType < BrightnessValueType::DEFAULT || valueType >= BrightnessValueType::MAX) {
        DISPLAY_HILOGE(COMP_SVC, "SetForcedBrightness: invalid valueType=%{public}d",
            static_cast<int>(valueType));
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().SetForcedBrightness(value, duration, valueType, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetBrightness(uint32_t value, uint32_t displayId, bool continuous, bool& result,
    int32_t& displayError)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetBrightness");
    result = SetBrightnessInner(value, displayId, continuous);
    displayError = static_cast<int32_t>(GetError());
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::DiscountBrightness(double discount, uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::DiscountBrightness");
    result = DiscountBrightnessInner(discount, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::OverrideBrightness(uint32_t brightness, uint32_t displayId, uint32_t duration,
    bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::OverrideBrightness");
    result = OverrideBrightnessInner(brightness, displayId, duration);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::OverrideDisplayOffDelay(uint32_t delayMs, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::OverrideDisplayOffDelay");
    result = OverrideDisplayOffDelayInner(delayMs);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::RestoreBrightness(uint32_t displayId, uint32_t duration, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::RestoreBrightness");
    result = RestoreBrightnessInner(displayId, duration);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetBrightness(uint32_t displayId, uint32_t& brightness)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetBrightness");
    brightness = GetBrightnessInner(displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetDefaultBrightness(uint32_t& defaultBrightness)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetDefaultBrightness");
    defaultBrightness = GetDefaultBrightnessInner();
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetMaxBrightness(uint32_t& maxBrightness)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetMaxBrightness");
    maxBrightness = GetMaxBrightnessInner();
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetMinBrightness(uint32_t& minBrightness)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetMinBrightness");
    minBrightness = GetMinBrightnessInner();
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::AdjustBrightness(uint32_t id, int32_t value, uint32_t duration, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::AdjustBrightness");
    result = AdjustBrightnessInner(id, value, duration);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::AutoAdjustBrightness(bool enable, uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::AutoAdjustBrightness");
    result = AutoAdjustBrightnessInner(enable, true, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::IsAutoAdjustBrightness(uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::IsAutoAdjustBrightness");
    result = IsAutoAdjustBrightnessInner(displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::RegisterCallback(const sptr<IDisplayPowerCallback>& callback, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::RegisterCallback");
    result = RegisterCallbackInner(callback);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::BoostBrightness(int32_t timeoutMs, uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::BoostBrightness");
    result = BoostBrightnessInner(timeoutMs, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::CancelBoostBrightness(uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::CancelBoostBrightness");
    result = CancelBoostBrightnessInner(displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetDeviceBrightness(uint32_t displayId, bool useHbm, uint32_t& deviceBrightness)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetDeviceBrightness");
    deviceBrightness = GetDeviceBrightnessInner(displayId, useHbm);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetCoordinated(bool coordinated, uint32_t displayId, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetCoordinated");
    result = SetCoordinatedInner(coordinated, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetLightBrightnessThreshold(const std::vector<int32_t>& threshold,
    const sptr<IDisplayBrightnessCallback>& callback, uint32_t& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetLightBrightnessThreshold");
    result = SetLightBrightnessThresholdInner(threshold, callback);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetMaxBrightness(double value, uint32_t displayId, uint32_t mode, bool& result,
    int32_t& displayError)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetMaxBrightness");
    result = SetMaxBrightnessInner(value, displayId, mode);
    displayError = static_cast<int32_t>(GetError());
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetMaxBrightnessNit(uint32_t maxNit, uint32_t mode, bool& result,
    int32_t& displayError)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetMaxBrightnessNit");
    result = SetMaxBrightnessNitInner(maxNit, mode);
    displayError = static_cast<int32_t>(GetError());
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetScreenOnBrightness(bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetScreenOnBrightness");
    result = SetScreenOnBrightnessInner();
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::UpdateScreenPowerState(bool isScreenOn, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::UpdateScreenPowerState");
    if (!Permission::IsSystem()) {
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    result = UpdateScreenPowerStateInner(isScreenOn);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::NotifyScreenPowerStatus(uint32_t displayId, uint32_t displayPowerStatus,
    int32_t& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::NotifyScreenPowerStatus");
    result = NotifyScreenPowerStatusInner(displayId, displayPowerStatus);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::WaitDimmingDone(uint32_t displayId)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::WaitDimmingDone");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    BrightnessManager::Get().WaitDimmingDone(displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::GetFeatureSupport(BrightnessFeatureType feature, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::GetFeatureSupport");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    DISPLAY_HILOGI(COMP_SVC, "GetFeatureSupport feature=%{public}d", static_cast<int>(feature));
    if (feature < BrightnessFeatureType::DEFAULT || feature >= BrightnessFeatureType::MAX) {
        DISPLAY_HILOGE(COMP_SVC, "GetFeatureSupport: invalid feature=%{public}d",
            static_cast<int>(feature));
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().GetFeatureSupport(feature);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::RunJsonCommand(const std::string& request, std::string& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::RunJsonCommand");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    if (request.length() > MAX_PARAMS_LENGTH) {
        DISPLAY_HILOGE(COMP_SVC, "RunJsonCommand, params too long: %{public}zu", request.length());
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().RunJsonCommand(request);
    return ERR_OK;
}

std::string DisplayPowerMgrService::GetCallerIdWithPid(const std::string& callerId)
{
    return std::to_string(IPCSkeleton::GetCallingPid()) + "_" + callerId;
}

ErrCode DisplayPowerMgrService::RegisterDataChangeListener(const sptr<IDisplayBrightnessListener>& listener,
    DisplayDataChangeListenerType listenerType, const std::string& callerId, const std::string& params,
    uint32_t displayId, int32_t& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::RegisterDataChangeListener");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    if (callerId.length() > MAX_PARAMS_LENGTH || params.length() > MAX_PARAMS_LENGTH) {
        DISPLAY_HILOGE(COMP_SVC, "RegisterDataChangeListener, params too long: %{public}zu, %{public}zu",
            callerId.length(), params.length());
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    auto id = GetCallerIdWithPid(callerId);
    if (listenerType < DisplayDataChangeListenerType::DEFAULT || listenerType >= DisplayDataChangeListenerType::MAX) {
        DISPLAY_HILOGE(COMP_SVC, "RegisterDataChangeListener: invalid listenerType=%{public}d",
            static_cast<int>(listenerType));
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().RegisterDataChangeListener(listener, listenerType, id, params, displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::UnregisterDataChangeListener(
    DisplayDataChangeListenerType listenerType, const std::string& callerId, uint32_t displayId, int32_t& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::UnregisterDataChangeListener");
    if (!Permission::IsSystem()) {
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    if (callerId.length() > MAX_PARAMS_LENGTH) {
        DISPLAY_HILOGE(COMP_SVC, "UnregisterDataChangeListener, params too long: %{public}zu", callerId.length());
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    if (listenerType < DisplayDataChangeListenerType::DEFAULT || listenerType >= DisplayDataChangeListenerType::MAX) {
        DISPLAY_HILOGE(COMP_SVC, "UnregisterDataChangeListener: invalid listenerType=%{public}d",
            static_cast<int>(listenerType));
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().UnregisterDataChangeListener(listenerType, GetCallerIdWithPid(callerId),
        displayId);
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetScreenPowerOffStrategy(uint32_t strategy, uint32_t reason,
    const sptr<IRemoteObject>& token, int32_t& result)
{
#ifdef ENABLE_SCREEN_POWER_OFF_STRATEGY
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SpecificScreenPowerStrategy");
    result = SetScreenPowerOffStrategyInner(static_cast<PowerOffStrategy>(strategy),
        static_cast<PowerMgr::StateChangeReason>(reason), token);
#endif
    return ERR_OK;
}

ErrCode DisplayPowerMgrService::SetSceneMode(uint32_t id, SceneModeType type, bool enable, bool& result)
{
    NoCoroutineSwitchGuard threadIdGuard;
    DisplayXCollie displayXCollie("DisplayPowerMgrService::SetSceneMode");
    if (!Permission::IsSystem()) {
        result = false;
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_SYSTEM_API_DENIED);
        return static_cast<ErrCode>(DisplayErrors::ERR_SYSTEM_API_DENIED);
    }
    if (type < SceneModeType::DEFAULT || type >= SceneModeType::MAX) {
        DISPLAY_HILOGE(COMP_SVC, "SetSceneMode: invalid type=%{public}d", static_cast<int>(type));
        result = false;
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    DISPLAY_HILOGI(COMP_SVC, "SetSceneMode id=%{public}u type=%{public}d enable=%{public}d",
        id, static_cast<int>(type), enable);
    auto iterator = controllerMap_.find(id);
    if (iterator == controllerMap_.end()) {
        result = false;
        lastError_ = static_cast<int32_t>(DisplayErrors::ERR_PARAM_INVALID);
        return static_cast<ErrCode>(DisplayErrors::ERR_PARAM_INVALID);
    }
    result = BrightnessManager::Get().SetSceneMode(type, enable);
    return ERR_OK;
}
} // namespace DisplayPowerMgr
} // namespace OHOS
