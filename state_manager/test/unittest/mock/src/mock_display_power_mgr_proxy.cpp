/*
 * Copyright (C) 2025 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "mock_display_power_mgr_proxy.h"
namespace {
constexpr int32_t ERR_FAIL = -1;
}
namespace OHOS {
namespace DisplayPowerMgr {
int32_t MockDisplayPowerMgrProxy::SetDisplayState(uint32_t id, uint32_t state, uint32_t reason, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetDisplayState(uint32_t id, int32_t& displayState)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetDisplayIds(std::vector<uint32_t>& ids)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetMainDisplayId(uint32_t& id)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::SetForcedBrightness(double value, uint32_t displayId, uint32_t duration,
    BrightnessValueType valueType, bool& result)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetBrightness(uint32_t value, uint32_t displayId, bool continuous, bool& isResult,
    int32_t& retCode)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetMaxBrightness(double value, uint32_t displayId, uint32_t enterTestMode,
    bool& isResult, int32_t& retCode)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetMaxBrightnessNit(uint32_t maxNit, uint32_t enterTestMode, bool& isResult,
    int32_t& retCode)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::DiscountBrightness(double value, uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::OverrideBrightness(uint32_t value, uint32_t displayId, uint32_t duration,
    bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::OverrideDisplayOffDelay(uint32_t delayMs, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::RestoreBrightness(uint32_t displayId, uint32_t duration, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetBrightness(uint32_t displayId, uint32_t& brightness)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetDefaultBrightness(uint32_t& defaultBrightness)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetMaxBrightness(uint32_t& maxBrightness)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetMinBrightness(uint32_t& minBrightness)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::AdjustBrightness(uint32_t id, int32_t value, uint32_t duration, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::AutoAdjustBrightness(bool enable, uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::IsAutoAdjustBrightness(uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::BoostBrightness(int32_t timeoutMs, uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::CancelBoostBrightness(uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::GetDeviceBrightness(uint32_t displayId, bool useHbm, uint32_t& deviceBrightness)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetCoordinated(bool coordinated, uint32_t displayId, bool& isResult)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::WaitDimmingDone(uint32_t displayId)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::GetFeatureSupport(BrightnessFeatureType feature, bool& result)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::RunJsonCommand(const std::string& request, std::string& result)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::RegisterDataChangeListener(const sptr<IDisplayBrightnessListener>& listener,
    DisplayDataChangeListenerType listenerType, const std::string& callerId, const std::string& params,
    uint32_t displayId, int32_t& result)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::UnregisterDataChangeListener(
    DisplayDataChangeListenerType listenerType, const std::string& callerId, uint32_t displayId, int32_t& result)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetLightBrightnessThreshold(const std::vector<int32_t>& threshold,
    const sptr<IDisplayBrightnessCallback>& displayBrightnessCallback, uint32_t& retCode)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::RegisterCallback(const sptr<IDisplayPowerCallback>& displayPowercallback,
    bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetScreenOnBrightness(bool& isResult)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::UpdateScreenPowerState(bool isScreenOn, bool& isResult)
{
    static std::vector<int32_t> vec{ERR_FAIL, ERR_OK};
    static int32_t count = 0;
    int32_t ret = vec[count++ % vec.size()];
    if (ret == ERR_OK) {
        isResult = true;
    }
    return ret;
}

int32_t MockDisplayPowerMgrProxy::NotifyScreenPowerStatus(uint32_t displayId, uint32_t displayPowerStatus,
    int32_t& retCode)
{
    return ERR_FAIL;
}

int32_t MockDisplayPowerMgrProxy::SetScreenDisplayState(uint64_t screenId, uint32_t status, uint32_t reason)
{
    if (status == static_cast<uint32_t>(DisplayState::DISPLAY_ON) ||
        status == static_cast<uint32_t>(DisplayState::DISPLAY_OFF)) {
        return ERR_OK;
    }
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::SetSceneMode(uint32_t id, SceneModeType type, bool enable, bool& result)
{
    return ERR_FAIL;
}

ErrCode MockDisplayPowerMgrProxy::GetAllMultiScreenDisplayState(std::map<uint64_t, int32_t>& states,
    int32_t& retCode)
{
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    // Key matches TEST_MULTI_DISPLAY_ID (= 1) in mock_display_client_test.cpp.
    retCode = mockMultiScreenRetCode;
    if (mockMultiScreenRet == ERR_OK) {
        states[static_cast<uint64_t>(1)] = mockMultiScreenState;
    }
    return mockMultiScreenRet;
#else
    return ERR_FAIL;
#endif
}

#ifdef ENABLE_SCREEN_POWER_OFF_STRATEGY
int32_t MockDisplayPowerMgrProxy::SetScreenPowerOffStrategy(uint32_t strategy, uint32_t reason,
    const sptr<IRemoteObject>& token, int32_t& result)
{
    if (strategy == static_cast<uint32_t>(PowerOffStrategy::STRATEGY_SPECIFIC)) {
        result = 0;
        return ERR_OK;
    }
    return ERR_FAIL;
}
#endif

#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
int32_t MockDisplayPowerMgrProxy::mockMultiScreenRet = ERR_FAIL;
int32_t MockDisplayPowerMgrProxy::mockMultiScreenRetCode = ERR_OK;
int32_t MockDisplayPowerMgrProxy::mockMultiScreenState = static_cast<int32_t>(DisplayState::DISPLAY_UNKNOWN);

void MockDisplayPowerMgrProxy::ResetMultiScreenMock()
{
    mockMultiScreenRet = ERR_FAIL;
    mockMultiScreenRetCode = ERR_OK;
    mockMultiScreenState = static_cast<int32_t>(DisplayState::DISPLAY_UNKNOWN);
}

int32_t MockDisplayPowerMgrProxy::SetMultiScreenDisplayState(uint64_t displayId, const std::string& screenName,
    uint32_t state, uint32_t reason, int32_t& retCode)
{
    retCode = mockMultiScreenRetCode;
    return mockMultiScreenRet;
}

int32_t MockDisplayPowerMgrProxy::GetMultiScreenDisplayState(uint64_t displayId, int32_t& displayState,
    int32_t& retCode)
{
    displayState = mockMultiScreenState;
    retCode = mockMultiScreenRetCode;
    return mockMultiScreenRet;
}

int32_t MockDisplayPowerMgrProxy::RegisterMultiScreenDisplayStateCallback(
    const sptr<IMultiScreenDisplayStateCallback>& callback, uint64_t displayId, int32_t& retCode)
{
    retCode = mockMultiScreenRetCode;
    return mockMultiScreenRet;
}

int32_t MockDisplayPowerMgrProxy::UnregisterMultiScreenDisplayStateCallback(
    const sptr<IMultiScreenDisplayStateCallback>& callback, uint64_t displayId, int32_t& retCode)
{
    retCode = mockMultiScreenRetCode;
    return mockMultiScreenRet;
}
#endif
} // namespace DisplayPowerMgr
} // namespace OHOS
