/*
 * Copyright (c) 2024-2024 Huawei Device Co., Ltd.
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

#include <dlfcn.h>
#include "brightness_manager_ext.h"
#ifdef HAS_HIVIEWDFX_HISYSEVENT_PART
#include <hisysevent.h>
#endif

namespace OHOS {
namespace DisplayPowerMgr {
BrightnessManagerExt::~BrightnessManagerExt()
{
    CloseBrightnessExtLibrary();
}

void BrightnessManagerExt::Init(uint32_t defaultMax, uint32_t defaultMin, uint32_t displayId)
{
    if (!LoadBrightnessExtLibrary(displayId)) {
        return;
    }
    mFirstBooted = false;
    auto init = reinterpret_cast<void (*)(uint32_t, uint32_t, uint32_t)>(mBrightnessManagerInitFunc);
    if (init) {
        init(defaultMax, defaultMin, displayId);
    }
}

void BrightnessManagerExt::ProcessOnFirstBooted()
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto processOnFirstBootedFunc = reinterpret_cast<void (*)()>(mProcessOnFirstBootedFunc);
    if (processOnFirstBootedFunc == nullptr || mFirstBooted.exchange(true)) {
        return;
    }
    processOnFirstBootedFunc();
}

void BrightnessManagerExt::DeInit()
{
    auto deInit = reinterpret_cast<void (*)()>(mBrightnessManagerDeInitFunc);
    if (deInit) {
        deInit();
    }
    CloseBrightnessExtLibrary();
}

bool BrightnessManagerExt::LoadBrightnessExtLibrary(uint32_t displayId)
{
#if !defined(DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE) || defined(FUZZ_TEST)
    (void)displayId;
#endif
#ifndef FUZZ_TEST
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    Dl_namespace brt;
    Dl_namespace defaultNs;
    std::string nsName = "bm_ns_" + std::to_string(displayId);
    dlns_init(&brt, nsName.c_str());
    dlns_init(&defaultNs, "ndk");
    dlns_create(&brt, "/system/lib64");
    dlns_inherit(&brt, &defaultNs, "allow_all_shared_libs");
    mBrightnessManagerExtHandle = dlopen_ns(&brt, "libbrightness_wrapper.z.so", RTLD_NOW);
#else
    mBrightnessManagerExtHandle = dlopen("libbrightness_wrapper.z.so", RTLD_NOW);
#endif
#endif
    if (!mBrightnessManagerExtHandle) {
#ifdef HAS_HIVIEWDFX_HISYSEVENT_PART
        HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::POWER, "ABNORMAL_FAULT",
            HiviewDFX::HiSysEvent::EventType::FAULT, "TYPE", "SCREEN_ON_OFF", "REASON",
            "dlopen brightness.so failed");
#endif // HAS_HIVIEWDFX_HISYSEVENT_PART
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlopen libbrightness_wrapper.z.so failed!");
        return false;
    }
    if (LoadBrightnessOps() && LoadBrightnessOpsEx1() && LoadBrightnessStatus() && LoadBrightnessControl()) {
        mBrightnessManagerExtEnable = true;
    } else {
        mBrightnessManagerExtEnable = false;
        CloseBrightnessExtLibrary();
    }
    return mBrightnessManagerExtEnable;
}

bool BrightnessManagerExt::LoadBrightnessOps()
{
    mBrightnessManagerInitFunc = dlsym(mBrightnessManagerExtHandle, "Init");
    if (!mBrightnessManagerInitFunc) {
        return false;
    }
    mBrightnessManagerDeInitFunc = dlsym(mBrightnessManagerExtHandle, "DeInit");
    if (!mBrightnessManagerDeInitFunc) {
        return false;
    }
    mProcessOnFirstBootedFunc = dlsym(mBrightnessManagerExtHandle, "ProcessOnFirstBooted");
    if (!mProcessOnFirstBootedFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym ProcessOnFirstBooted func failed!");
        return false;
    }
    mGetCurrentDisplayIdFunc = dlsym(mBrightnessManagerExtHandle, "GetCurrentDisplayId");
    if (!mGetCurrentDisplayIdFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetCurrentDisplayId func failed!");
        return false;
    }
    mSetDisplayIdFunc = dlsym(mBrightnessManagerExtHandle, "SetDisplayId");
    if (!mSetDisplayIdFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetDisplayId func failed!");
        return false;
    }
    mSetLightBrightnessThresholdFunc = dlsym(mBrightnessManagerExtHandle, "SetLightBrightnessThreshold");
    if (!mSetLightBrightnessThresholdFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetLightBrightnessThreshold func failed!");
        return false;
    }
    mSetMaxBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "SetMaxBrightness");
    if (!mSetMaxBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetMaxBrightness func failed!");
        return false;
    }
    mSetMaxBrightnessNitFunc = dlsym(mBrightnessManagerExtHandle, "SetMaxBrightnessNit");
    if (!mSetMaxBrightnessNitFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetMaxBrightnessNit func failed!");
        return false;
    }
    mSetSceneModeFunc = dlsym(mBrightnessManagerExtHandle, "SetSceneMode");
    if (!mSetSceneModeFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetSceneMode func failed!");
        return false;
    }
    return true;
}

bool BrightnessManagerExt::LoadBrightnessOpsEx1()
{
    mIsSupportLightSensorFunc = dlsym(mBrightnessManagerExtHandle, "IsSupportLightSensor");
    if (!mIsSupportLightSensorFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym IsSupportLightSensor func failed!");
        return false;
    }
    mIsAutoAdjustBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "IsAutoAdjustBrightness");
    if (!mIsAutoAdjustBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym IsAutoAdjustBrightness func failed!");
        return false;
    }
    mWaitDimmingDoneFunc = dlsym(mBrightnessManagerExtHandle, "WaitDimmingDone");
    if (!mWaitDimmingDoneFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym WaitDimmingDone func failed!");
        return false;
    }
    mGetFeatureSupportFunc = dlsym(mBrightnessManagerExtHandle, "GetFeatureSupport");
    if (!mGetFeatureSupportFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetFeatureSupport func failed!");
        return false;
    }
    mSetForcedBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "SetForcedBrightness");
    if (!mSetForcedBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetForcedBrightness func failed!");
        return false;
    }
    mRunJsonCommandFunc = dlsym(mBrightnessManagerExtHandle, "RunJsonCommand");
    if (!mRunJsonCommandFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym RunJsonCommand func failed!");
        return false;
    }
    mRegisterDataChangeListenerFunc = dlsym(mBrightnessManagerExtHandle, "RegisterDataChangeListener");
    if (!mRegisterDataChangeListenerFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym RegisterDataChangeListener func failed!");
        return false;
    }
    mUnregisterDataChangeListenerFunc = dlsym(mBrightnessManagerExtHandle, "UnregisterDataChangeListener");
    if (!mUnregisterDataChangeListenerFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym UnregisterDataChangeListener func failed!");
        return false;
    }
    return true;
}

bool BrightnessManagerExt::LoadBrightnessStatus()
{
    mSetDisplayStateFunc = dlsym(mBrightnessManagerExtHandle, "SetDisplayState");
    if (!mSetDisplayStateFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetDisplayState func failed!");
        return false;
    }
    mGetDisplayStateFunc = dlsym(mBrightnessManagerExtHandle, "GetDisplayState");
    if (!mGetDisplayStateFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetDisplayState func failed!");
        return false;
    }
    mGetDiscountFunc = dlsym(mBrightnessManagerExtHandle, "GetDiscount");
    if (!mGetDiscountFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetDiscount func failed!");
        return false;
    }
    mGetScreenOnBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "GetScreenOnBrightness");
    if (!mGetScreenOnBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetScreenOnBrightness func failed!");
        return false;
    }
    mCancelBoostBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "CancelBoostBrightness");
    if (!mCancelBoostBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym CancelBoostBrightness func failed!");
        return false;
    }
    mIsBrightnessOverriddenFunc = dlsym(mBrightnessManagerExtHandle, "IsBrightnessOverridden");
    if (!mIsBrightnessOverriddenFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym IsBrightnessOverridden func failed!");
        return false;
    }
    mIsBrightnessBoostedFunc = dlsym(mBrightnessManagerExtHandle, "IsBrightnessBoosted");
    if (!mIsBrightnessBoostedFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym IsBrightnessBoosted func failed!");
        return false;
    }
    mGetBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "GetBrightness");
    if (!mGetBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetBrightness func failed!");
        return false;
    }
    mGetDeviceBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "GetDeviceBrightness");
    if (!mGetDeviceBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym GetDeviceBrightness func failed!");
        return false;
    }
    return true;
}

bool BrightnessManagerExt::LoadBrightnessControl()
{
    mAutoAdjustBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "AutoAdjustBrightness");
    if (!mAutoAdjustBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym AutoAdjustBrightness func failed!");
        return false;
    }
    mSetBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "SetBrightness");
    if (!mSetBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetBrightness func failed!");
        return false;
    }
    mDiscountBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "DiscountBrightness");
    if (!mDiscountBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym DiscountBrightness func failed!");
        return false;
    }
    mSetScreenOnBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "SetScreenOnBrightness");
    if (!mSetScreenOnBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym SetScreenOnBrightness func failed!");
        return false;
    }
    mOverrideBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "OverrideBrightness");
    if (!mOverrideBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym OverrideBrightness func failed!");
        return false;
    }
    mRestoreBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "RestoreBrightness");
    if (!mRestoreBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym RestoreBrightness func failed!");
        return false;
    }
    mBoostBrightnessFunc = dlsym(mBrightnessManagerExtHandle, "BoostBrightness");
    if (!mBoostBrightnessFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym BoostBrightness func failed!");
        return false;
    }
    mClearOffsetFunc = dlsym(mBrightnessManagerExtHandle, "ClearOffset");
    if (!mClearOffsetFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym ClearOffset func failed!");
        return false;
    }
    mNotifyScreenPowerStatusFunc = dlsym(mBrightnessManagerExtHandle, "NotifyScreenPowerStatus");
    if (!mNotifyScreenPowerStatusFunc) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "dlsym mNotifyScreenPowerStatusFunc func failed!");
        return false;
    }
    return true;
}

void BrightnessManagerExt::CloseBrightnessExtLibrary()
{
    if (mBrightnessManagerExtHandle) {
#ifndef FUZZ_TEST
        dlclose(mBrightnessManagerExtHandle);
#endif
        mBrightnessManagerExtHandle = nullptr;
    }
    mBrightnessManagerExtEnable = false;
    mFirstBooted = false;
    mBrightnessManagerInitFunc = nullptr;
    mBrightnessManagerDeInitFunc = nullptr;
    mProcessOnFirstBootedFunc = nullptr;
    mSetDisplayStateFunc = nullptr;
    mGetDisplayStateFunc = nullptr;
    mIsSupportLightSensorFunc = nullptr;
    mIsAutoAdjustBrightnessFunc = nullptr;
    mAutoAdjustBrightnessFunc = nullptr;
    mSetBrightnessFunc = nullptr;
    mDiscountBrightnessFunc = nullptr;
    mGetDiscountFunc = nullptr;
    mSetScreenOnBrightnessFunc = nullptr;
    mGetScreenOnBrightnessFunc = nullptr;
    mOverrideBrightnessFunc = nullptr;
    mRestoreBrightnessFunc = nullptr;
    mBoostBrightnessFunc = nullptr;
    mCancelBoostBrightnessFunc = nullptr;
    mIsBrightnessOverriddenFunc = nullptr;
    mIsBrightnessBoostedFunc = nullptr;
    mGetBrightnessFunc = nullptr;
    mGetDeviceBrightnessFunc = nullptr;
    mWaitDimmingDoneFunc = nullptr;
    mGetFeatureSupportFunc = nullptr;
    mSetForcedBrightnessFunc = nullptr;
    mClearOffsetFunc = nullptr;
    mGetCurrentDisplayIdFunc = nullptr;
    mSetDisplayIdFunc = nullptr;
    mSetMaxBrightnessFunc = nullptr;
    mSetMaxBrightnessNitFunc = nullptr;
    mNotifyScreenPowerStatusFunc = nullptr;
    mRunJsonCommandFunc = nullptr;
    mRegisterDataChangeListenerFunc = nullptr;
    mUnregisterDataChangeListenerFunc = nullptr;
    mSetSceneModeFunc = nullptr;
}

bool BrightnessManagerExt::GetFeatureSupport(BrightnessFeatureType feature)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto getFeatureSupportFunc = reinterpret_cast<bool (*)(BrightnessFeatureType)>(mGetFeatureSupportFunc);
    return getFeatureSupportFunc(feature);
}

void BrightnessManagerExt::SetDisplayState(uint32_t id, DisplayState state, uint32_t reason)
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto setDisplayStateFunc = reinterpret_cast<void (*)(uint32_t, DisplayState state, uint32_t reason)>
        (mSetDisplayStateFunc);
    setDisplayStateFunc(id, state, reason);
}

DisplayState BrightnessManagerExt::GetState()
{
    if (!mBrightnessManagerExtEnable) {
        return DisplayState::DISPLAY_UNKNOWN;
    }
    auto getDisplayStateFunc = reinterpret_cast<DisplayState (*)()>(mGetDisplayStateFunc);
    return getDisplayStateFunc();
}

bool BrightnessManagerExt::IsSupportLightSensor(void)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto isSupportLightSensorFunc = reinterpret_cast<bool (*)()>(mIsSupportLightSensorFunc);
    return isSupportLightSensorFunc();
}

bool BrightnessManagerExt::IsAutoAdjustBrightness(void)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto isAutoAdjustBrightnessFunc = reinterpret_cast<bool (*)()>(mIsAutoAdjustBrightnessFunc);
    return isAutoAdjustBrightnessFunc();
}

bool BrightnessManagerExt::AutoAdjustBrightness(bool enable)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto autoAdjustBrightnessFunc = reinterpret_cast<bool (*)(bool)>(mAutoAdjustBrightnessFunc);
    return autoAdjustBrightnessFunc(enable);
}

bool BrightnessManagerExt::SetForcedBrightness(double value, uint32_t duration, BrightnessValueType valueType)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    using SetForcedBrightnessFunc = bool (*)(double, uint32_t, BrightnessValueType);
    return reinterpret_cast<SetForcedBrightnessFunc>(mSetForcedBrightnessFunc)(value, duration, valueType);
}

bool BrightnessManagerExt::SetBrightness(uint32_t value, uint32_t gradualDuration, bool continuous)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto setBrightnessFunc = reinterpret_cast<bool (*)(uint32_t, uint32_t, bool)>(mSetBrightnessFunc);
    return setBrightnessFunc(value, gradualDuration, continuous);
}

bool BrightnessManagerExt::DiscountBrightness(double discount)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto discountBrightnessFunc = reinterpret_cast<bool (*)(double)>(mDiscountBrightnessFunc);
    return discountBrightnessFunc(discount);
}

double BrightnessManagerExt::GetDiscount() const
{
    if (!mBrightnessManagerExtEnable) {
        return 1.0;
    }
    auto getDiscountFunc = reinterpret_cast<double (*)()>(mGetDiscountFunc);
    return getDiscountFunc();
}

void BrightnessManagerExt::SetScreenOnBrightness()
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto setScreenOnBrightnessFunc = reinterpret_cast<void (*)()>(mSetScreenOnBrightnessFunc);
    setScreenOnBrightnessFunc();
}

uint32_t BrightnessManagerExt::GetScreenOnBrightness() const
{
    if (!mBrightnessManagerExtEnable) {
        return 0;
    }
    auto getScreenOnBrightnessFunc = reinterpret_cast<uint32_t (*)(bool)>(mGetScreenOnBrightnessFunc);
    return getScreenOnBrightnessFunc(false);
}

void BrightnessManagerExt::ClearOffset()
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto clearOffsetFunc = reinterpret_cast<void (*)()>(mClearOffsetFunc);
    clearOffsetFunc();
}

bool BrightnessManagerExt::OverrideBrightness(uint32_t value, uint32_t gradualDuration)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto overrideBrightnessFunc = reinterpret_cast<bool (*)(uint32_t, uint32_t)>(mOverrideBrightnessFunc);
    return overrideBrightnessFunc(value, gradualDuration);
}

bool BrightnessManagerExt::RestoreBrightness(uint32_t gradualDuration)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto restoreBrightnessFunc = reinterpret_cast<bool (*)(uint32_t)>(mRestoreBrightnessFunc);
    return restoreBrightnessFunc(gradualDuration);
}

bool BrightnessManagerExt::BoostBrightness(uint32_t timeoutMs, uint32_t gradualDuration)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto boostBrightnessFunc = reinterpret_cast<bool (*)(uint32_t, uint32_t)>(mBoostBrightnessFunc);
    return boostBrightnessFunc(timeoutMs, gradualDuration);
}

bool BrightnessManagerExt::CancelBoostBrightness(uint32_t gradualDuration)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto cancelBoostBrightnessFunc = reinterpret_cast<bool (*)(uint32_t)>(mCancelBoostBrightnessFunc);
    return cancelBoostBrightnessFunc(gradualDuration);
}

uint32_t BrightnessManagerExt::GetBrightness()
{
    if (!mBrightnessManagerExtEnable) {
        return 0;
    }
    auto getBrightnessFunc = reinterpret_cast<uint32_t (*)()>(mGetBrightnessFunc);
    return getBrightnessFunc();
}

uint32_t BrightnessManagerExt::GetDeviceBrightness(bool useHbm)
{
    if (!mBrightnessManagerExtEnable) {
        return 0;
    }
    auto getDeviceBrightnessFunc = reinterpret_cast<uint32_t (*)(bool)>(mGetDeviceBrightnessFunc);
    return getDeviceBrightnessFunc(useHbm);
}

void BrightnessManagerExt::WaitDimmingDone() const
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto waitDimmingDoneFunc = reinterpret_cast<uint32_t (*)()>(mWaitDimmingDoneFunc);
    waitDimmingDoneFunc();
}

bool BrightnessManagerExt::IsBrightnessOverridden() const
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto isBrightnessOverriddenFunc = reinterpret_cast<bool (*)()>(mIsBrightnessOverriddenFunc);
    return isBrightnessOverriddenFunc();
}

bool BrightnessManagerExt::IsBrightnessBoosted() const
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto isBrightnessBoostedFunc = reinterpret_cast<bool (*)()>(mIsBrightnessBoostedFunc);
    return isBrightnessBoostedFunc();
}

uint32_t BrightnessManagerExt::GetCurrentDisplayId(uint32_t defaultId) const
{
    if (!mBrightnessManagerExtEnable) {
        return defaultId;
    }
    auto getCurrentDisplayIdFunc = reinterpret_cast<uint32_t (*)(uint32_t)>(mGetCurrentDisplayIdFunc);
    return getCurrentDisplayIdFunc(defaultId);
}

void BrightnessManagerExt::SetDisplayId(uint32_t id)
{
    if (!mBrightnessManagerExtEnable) {
        return;
    }
    auto setDisplayIdFunc = reinterpret_cast<void (*)(uint32_t)>(mSetDisplayIdFunc);
    setDisplayIdFunc(id);
}

std::string BrightnessManagerExt::RunJsonCommand(const std::string& request)
{
    if (!mBrightnessManagerExtEnable) {
        return R"({"ret": -1, "error": "BrightnessManagerExt init fail"})";
    }
    std::string result = "";
    reinterpret_cast<void (*)(const std::string&, std::string&)>(mRunJsonCommandFunc)(request, result);
    return result;
}

int32_t BrightnessManagerExt::RegisterDataChangeListener(const sptr<IDisplayBrightnessListener>& listener,
    DisplayDataChangeListenerType listenerType, const std::string& callerId, const std::string& params)
{
    if (!mBrightnessManagerExtEnable) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "RegisterDataChangeListener not available");
        return -1;
    }
    auto func = reinterpret_cast<int32_t (*)(const sptr<IDisplayBrightnessListener>&, DisplayDataChangeListenerType,
        const std::string&, const std::string&)>(mRegisterDataChangeListenerFunc);
    return func(listener, listenerType, callerId, params);
}

int32_t BrightnessManagerExt::UnregisterDataChangeListener(
    DisplayDataChangeListenerType listenerType, const std::string& callerId)
{
    if (!mBrightnessManagerExtEnable) {
        DISPLAY_HILOGE(FEAT_BRIGHTNESS, "UnregisterDataChangeListener not available");
        return -1;
    }
    auto func = reinterpret_cast<int32_t (*)(DisplayDataChangeListenerType, const std::string&)>(
        mUnregisterDataChangeListenerFunc);
    return func(listenerType, callerId);
}

uint32_t BrightnessManagerExt::SetLightBrightnessThreshold(
    std::vector<int32_t> threshold, sptr<IDisplayBrightnessCallback> callback)
{
    uint32_t result = 0;
    if (!mBrightnessManagerExtEnable) {
        return result;
    }
    auto setLightBrightnessThresholdFunc =
        reinterpret_cast<uint32_t (*)(std::vector<int32_t>, sptr<IDisplayBrightnessCallback>)>(
        mSetLightBrightnessThresholdFunc);
    if (!setLightBrightnessThresholdFunc) {
        return result;
    }
    return setLightBrightnessThresholdFunc(threshold, callback);
}

bool BrightnessManagerExt::SetMaxBrightness(double value)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto setMaxBrightnessFunc = reinterpret_cast<bool (*)(double)>(mSetMaxBrightnessFunc);
    return setMaxBrightnessFunc(value);
}

bool BrightnessManagerExt::SetMaxBrightnessNit(uint32_t nit)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto setMaxBrightnessNitFunc = reinterpret_cast<bool (*)(uint32_t)>(mSetMaxBrightnessNitFunc);
    return setMaxBrightnessNitFunc(nit);
}

int BrightnessManagerExt::NotifyScreenPowerStatus(uint32_t displayId, uint32_t status)
{
    if (!mBrightnessManagerExtEnable) {
        return -1; // -1 means return failed
    }
    auto NotifyScreenPowerStatusFunc =
        reinterpret_cast<int (*)(uint32_t, uint32_t)>(mNotifyScreenPowerStatusFunc);
    return NotifyScreenPowerStatusFunc(displayId, status);
}

bool BrightnessManagerExt::SetSceneMode(SceneModeType type, bool enable)
{
    if (!mBrightnessManagerExtEnable) {
        return false;
    }
    auto setSceneModeFunc = reinterpret_cast<bool (*)(SceneModeType, bool)>(mSetSceneModeFunc);
    return setSceneModeFunc(type, enable);
}
} // namespace DisplayPowerMgr
} // namespace OHOS

