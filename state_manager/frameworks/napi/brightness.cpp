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

#include <algorithm>
#include <optional>

#include "brightness.h"
#include "napi/native_common.h"
#include "display_common.h"
#include "display_log.h"
#include "display_power_mgr_client.h"
#include "extract_napi_args.h"
#include "ipc_sync_call.h"

using namespace OHOS::PowerMgr;

namespace OHOS {
namespace DisplayPowerMgr {
namespace {
const uint32_t MAX_ARGC = 3;
const uint32_t CALLBACK_ARGC = 1;
const uint32_t ERR_DATA_INDEX = 0;
const uint32_t ERR_CODE_INDEX = 1;
const uint32_t MAX_FAIL_ARGC = 2;
const uint32_t MAX_BRIGHTNESS = DisplayPowerMgrClient::GetInstance().GetMaxBrightness();
const uint32_t MIN_BRIGHTNESS = DisplayPowerMgrClient::GetInstance().GetMinBrightness();
const uint32_t DEFAULT_BRIGHTNESS = DisplayPowerMgrClient::GetInstance().GetDefaultBrightness();
const uint32_t MAIN_DISPLAY_ID = DisplayPowerMgrClient::GetInstance().GetMainDisplayId();

const std::string FUNC_SUCEESS_NAME = "success";
const std::string FUNC_FAIL_NAME = "fail";
const std::string FUNC_COMPLETE_NAME = "complete";

const int32_t COMMON_ERROR_COED = 200;
const int32_t INPUT_ERROR_CODE = 202;

const std::string SET_VALUE_ERROR_MGR = "value is not an available number";
const std::string GET_VALUE_ERROR_MGR = "get system screen brightness fail";
const std::string SET_MODE_ERROR_MGR = "value is not an available number";
const std::string SET_MODE_NOT_SUPPORTED_ERROR_MGR = "Auto adjusting brightness is not supported";
const std::string SET_KEEP_SCREENON_ERROR_MGR = "value is not an available boolean";
} // namespace

std::map<DisplayErrors, std::string> Brightness::Result::errorTable_ = {
    {DisplayErrors::ERR_CONNECTION_FAIL,   "Failed to connect to the service."},
    {DisplayErrors::ERR_PERMISSION_DENIED, "Permission is denied"             },
    {DisplayErrors::ERR_SYSTEM_API_DENIED, "System permission is denied"      },
    {DisplayErrors::ERR_PARAM_INVALID,     "Invalid input parameter."         },
    {DisplayErrors::ERR_STATE_CHANGE_FAILED, "Failed to change state"          }
};

Brightness::Brightness(napi_env env, std::shared_ptr<RunningLock> runningLock) : env_(env), runningLock_(runningLock) {}

Brightness::~Brightness()
{
    ReleaseReference(successRef_);
    ReleaseReference(failRef_);
    ReleaseReference(completeRef_);
    ReleaseReference(napiValRef_);
}

void Brightness::GetValue()
{
    uint32_t brightness = brightnessInfo_.GetBrightness();
    if (brightness < MIN_BRIGHTNESS || brightness > MAX_BRIGHTNESS) {
        result_.Error(COMMON_ERROR_COED, GET_VALUE_ERROR_MGR);
    } else {
        result_.SetResult(BRIGHTNESS_VALUE, brightness);
    }
    ExecuteCallback();
}

napi_value Brightness::SetValue(napi_callback_info& info)
{
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "Brightness interface");
    // Legacy behaviour: an explicit undefined first argument is silently ignored.
    if (GetCallbackInfo(info, 0, napi_undefined) != nullptr) {
        return nullptr;
    }
    auto [isOk, value, continuous, displayId] =
        NapiArgs::ExtractNapiArgs<double, std::optional<bool>, std::optional<uint32_t>>(env_, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to get the input number");
        return ThrowNapiError(env_, DisplayErrors::ERR_PARAM_INVALID);
    }
    // Legacy behaviour: a fractional brightness is truncated (89.7 -> 89) after clamping it into the valid
    // range, so the double -> int32_t conversion can never overflow.
    int32_t clamped = static_cast<int32_t>(
        std::clamp(value, static_cast<double>(MIN_BRIGHTNESS), static_cast<double>(MAX_BRIGHTNESS)));
    bool isContinuous = continuous.value_or(false);
    uint32_t id = displayId.value_or(0);
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "Set brightness: id=%{public}u, %{public}d, %{public}d",
        id, clamped, isContinuous);

    auto result = TrySyncCallWithTimeout([clamped, isContinuous, id]() {
        return DisplayPowerMgrClient::GetInstance().SetBrightness(clamped, id, isContinuous);
    }, "SetValue");
    if (!result.has_value()) {
        return ThrowNapiError(env_, DisplayErrors::ERR_CONNECTION_FAIL);
    }
    if (!*result) {
        DisplayErrors error = DisplayPowerMgrClient::GetInstance().GetError();
        return ThrowNapiError(env_, error == DisplayErrors::ERR_OK ? DisplayErrors::ERR_STATE_CHANGE_FAILED : error);
    }
    return nullptr;
}

napi_value Brightness::SetAutoModeEnabled(napi_callback_info& info)
{
    auto [isOk, enable, displayId] = NapiArgs::ExtractNapiArgs<bool, std::optional<uint32_t>>(env_, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to get the auto mode parameter");
        return ThrowNapiError(env_, DisplayErrors::ERR_PARAM_INVALID);
    }

    uint32_t id = displayId.value_or(0);
    bool autoModeEnabled = enable;
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "Set auto mode: id=%{public}u, enable=%{public}d", id, autoModeEnabled);
    auto result = TrySyncCallWithTimeout([autoModeEnabled, id]() {
        return DisplayPowerMgrClient::GetInstance().AutoAdjustBrightness(autoModeEnabled, id);
    }, "SetAutoModeEnabled");
    if (!result.has_value()) {
        return ThrowNapiError(env_, DisplayErrors::ERR_CONNECTION_FAIL);
    }
    if (!*result) {
        return ThrowNapiError(env_, DisplayErrors::ERR_STATE_CHANGE_FAILED);
    }
    return nullptr;
}

napi_value Brightness::GetAutoModeEnabled(napi_callback_info& info)
{
    auto [isOk, displayId] = NapiArgs::ExtractNapiArgs<std::optional<uint32_t>>(env_, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to get the display id parameter");
        return ThrowNapiError(env_, DisplayErrors::ERR_PARAM_INVALID);
    }

    uint32_t id = displayId.value_or(0);
    auto result = TrySyncCallWithTimeout([id]() {
        return DisplayPowerMgrClient::GetInstance().IsAutoAdjustBrightness(id);
    }, "GetAutoModeEnabled");
    if (!result.has_value()) {
        return ThrowNapiError(env_, DisplayErrors::ERR_CONNECTION_FAIL);
    }
    napi_value enabled = nullptr;
    napi_get_boolean(env_, *result, &enabled);
    return enabled;
}

napi_value Brightness::ThrowNapiError(napi_env env, DisplayErrors code)
{
    Result result;
    return result.ThrowError(env, code);
}

void Brightness::SystemSetValue()
{
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "System brightness interface");
    if (napiValRef_ == nullptr) {
        result_.Error(INPUT_ERROR_CODE, SET_VALUE_ERROR_MGR);
    } else {
        int32_t brightness = MIN_BRIGHTNESS;
        napi_value napiVal = nullptr;
        napi_get_reference_value(env_, napiValRef_, &napiVal);
        napi_get_value_int32(env_, napiVal, &brightness);
        brightnessInfo_.SetBrightness(brightness, false);
        ReleaseReference(napiValRef_);
    }
    ExecuteCallback();
}

void Brightness::GetMode()
{
    int32_t isAuto = brightnessInfo_.GetAutoMode();
    result_.SetResult(BRIGHTNESS_MODE, isAuto);
    ExecuteCallback();
}

void Brightness::SetMode()
{
    DISPLAY_HILOGD(COMP_FWK, "Set auto brightness");
    if (napiValRef_ == nullptr) {
        result_.Error(INPUT_ERROR_CODE, SET_MODE_ERROR_MGR);
    } else {
        int32_t mode = 0;
        napi_value napiMode = nullptr;
        napi_get_reference_value(env_, napiValRef_, &napiMode);
        napi_get_value_int32(env_, napiMode, &mode);
        if (!brightnessInfo_.SetAutoMode(static_cast<bool>(mode))) {
            result_.Error(COMMON_ERROR_COED, SET_MODE_NOT_SUPPORTED_ERROR_MGR);
        }
        ReleaseReference(napiValRef_);
    }
    ExecuteCallback();
}

void Brightness::SetKeepScreenOn()
{
    DISPLAY_HILOGD(COMP_FWK, "Set keep screen on");
    if (napiValRef_ == nullptr) {
        result_.Error(INPUT_ERROR_CODE, SET_KEEP_SCREENON_ERROR_MGR);
    } else {
        napi_value napiKeep = nullptr;
        napi_get_reference_value(env_, napiValRef_, &napiKeep);
        bool screenOn = false;
        napi_get_value_bool(env_, napiKeep, &screenOn);
        brightnessInfo_.ScreenOn(screenOn, runningLock_);
        ReleaseReference(napiValRef_);
    }
    ExecuteCallback();
}

napi_value Brightness::GetCallbackInfo(napi_callback_info& info, uint32_t index, napi_valuetype checkType)
{
    size_t argc = MAX_ARGC;
    napi_value argv[MAX_ARGC];
    napi_value thisVar = nullptr;
    void* data = nullptr;
    if (napi_ok != napi_get_cb_info(env_, info, &argc, argv, &thisVar, &data)) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to get the input parameter");
        return nullptr;
    }

    if (argc > MAX_ARGC || index >= argc) {
        DISPLAY_HILOGW(COMP_FWK, "parameter %{public}u is invalid", index);
        return nullptr;
    }

    napi_value options = argv[index];
    RETURN_IF_WITH_RET(!CheckValueType(options, checkType), nullptr);
    return options;
}

bool Brightness::CreateCallbackRef(napi_value& options)
{
    RETURN_IF_WITH_RET(!CheckValueType(options, napi_object), false);

    napi_value succCallBack = GetOptions(options, FUNC_SUCEESS_NAME, napi_function);
    if (succCallBack != nullptr) {
        napi_create_reference(env_, succCallBack, 1, &successRef_);
    }

    napi_value failCallBack = GetOptions(options, FUNC_FAIL_NAME, napi_function);
    if (failCallBack != nullptr) {
        napi_create_reference(env_, failCallBack, 1, &failRef_);
    }

    napi_value completeCallBack = GetOptions(options, FUNC_COMPLETE_NAME, napi_function);
    if (completeCallBack != nullptr) {
        napi_create_reference(env_, completeCallBack, 1, &completeRef_);
    }
    return true;
}

void Brightness::CreateValueRef(napi_value& options, const std::string& valName, napi_valuetype checkType)
{
    napi_value value = GetOptions(options, valName, checkType);
    if (value != nullptr) {
        napi_create_reference(env_, value, 1, &napiValRef_);
    }
}

void Brightness::Result::Error(int32_t code, const std::string& msg)
{
    code_ = code;
    msg_ = msg;
    DISPLAY_HILOGW(COMP_FWK, "Error message, code: %{public}d, msg: %{public}s", code_, msg_.c_str());
}

void Brightness::Result::GetError(napi_env env, napi_value* error, size_t& size) const
{
    if (!error) {
        DISPLAY_HILOGW(COMP_FWK, "error is null");
        return;
    }
    napi_value data = nullptr;
    napi_value code = nullptr;
    napi_create_string_utf8(env, msg_.c_str(), msg_.size(), &data);
    napi_create_int32(env, code_, &code);
    size = MAX_FAIL_ARGC;
    error[ERR_DATA_INDEX] = data;
    error[ERR_CODE_INDEX] = code;
}

napi_value Brightness::Result::GetError(napi_env& env)
{
    napi_value napiError = nullptr;
    if (!IsError()) {
        napi_get_undefined(env, &napiError);
        return napiError;
    }

    std::string msg;
    auto item = errorTable_.find(static_cast<DisplayErrors>(code_));
    if (item != errorTable_.end()) {
        msg = item->second;
    }
    napi_value napiMsg;
    NAPI_CALL(env, napi_create_string_utf8(env, msg.c_str(), msg.size(), &napiMsg));
    NAPI_CALL(env, napi_create_error(env, nullptr, napiMsg, &napiError));

    napi_value napiCode;
    NAPI_CALL(env, napi_create_int32(env, code_, &napiCode));

    napi_set_named_property(env, napiError, "code", napiCode);
    napi_set_named_property(env, napiError, "message", napiMsg);

    DISPLAY_HILOGW(COMP_FWK, "throw error code: %{public}d, msg: %{public}s,", code_, msg.c_str());
    return napiError;
}

napi_value Brightness::Result::ThrowError(napi_env& env, DisplayErrors code)
{
    Error(static_cast<int32_t>(code));
    napi_value error = GetError(env);
    RETURN_IF_WITH_RET(error == nullptr, nullptr);
    napi_throw(env, error);
    return nullptr;
}

napi_value Brightness::Result::GetResult(napi_env env)
{
    napi_value result = nullptr;
    NAPI_CALL(env, napi_create_object(env, &result));
    for (const auto& it : mapResult_) {
        napi_value napiValue = 0;
        NAPI_CALL(env, napi_create_int32(env, it.second, &napiValue));
        NAPI_CALL(env, napi_set_named_property(env, result, it.first.c_str(), napiValue));
    }
    return result;
}

uint32_t Brightness::BrightnessInfo::GetBrightness() const
{
    uint32_t brightness = DisplayPowerMgrClient::GetInstance().GetBrightness(MAIN_DISPLAY_ID);
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "Get brightness: %{public}d", brightness);
    return brightness;
}

bool Brightness::BrightnessInfo::SetBrightness(int32_t value, bool continuous, uint32_t displayId)
{
    DISPLAY_HILOGI(FEAT_BRIGHTNESS, "Set brightness: id=%{public}u, %{public}d, %{public}d",
        displayId, value, continuous);
    value = value > static_cast<int32_t>(MAX_BRIGHTNESS) ? static_cast<int32_t>(MAX_BRIGHTNESS) : value;
    value = value < static_cast<int32_t>(MIN_BRIGHTNESS) ? static_cast<int32_t>(MIN_BRIGHTNESS) : value;
    bool isSucc = DisplayPowerMgrClient::GetInstance().SetBrightness(value, displayId, continuous);
    if (!isSucc) {
        DISPLAY_HILOGW(FEAT_BRIGHTNESS, "Failed to set brightness: %{public}d", value);
    }
    return isSucc;
}

int32_t Brightness::BrightnessInfo::GetAutoMode() const
{
    bool isAuto = DisplayPowerMgrClient::GetInstance().IsAutoAdjustBrightness();
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "Automatic brightness adjustment: %{public}d", isAuto);
    return static_cast<int32_t>(isAuto);
}

bool Brightness::BrightnessInfo::SetAutoMode(bool mode)
{
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "AutoAdjustBrightness begin");
    bool isSucc = DisplayPowerMgrClient::GetInstance().AutoAdjustBrightness(mode);
    DISPLAY_HILOGD(FEAT_BRIGHTNESS, "set auto brightness mode: %{public}d, succ: %{public}d", mode, isSucc);
    return isSucc;
}

void Brightness::BrightnessInfo::ScreenOn(bool keep, std::shared_ptr<RunningLock>& runningLock)
{
    if (runningLock != nullptr) {
        DISPLAY_HILOGD(COMP_FWK, "Keep screen on, keep: %{public}d, isUsed: %{public}d", keep, runningLock->IsUsed());
        keep ? runningLock->Lock() : runningLock->UnLock();
    }
}

DisplayErrors Brightness::BrightnessInfo::GetServiceError() const
{
    return DisplayPowerMgrClient::GetInstance().GetError();
}

void Brightness::ExecuteCallback()
{
    bool error = result_.IsError();
    if (!error) {
        DISPLAY_HILOGD(COMP_FWK, "Call the js success method");
        napi_value result = result_.GetResult(env_);
        size_t argc = result ? CALLBACK_ARGC : 0;
        CallFunction(successRef_, argc, result ? &result : nullptr);
    }

    if (error) {
        DISPLAY_HILOGD(COMP_FWK, "Call the js fail method");
        size_t argc = MAX_FAIL_ARGC;
        napi_value argv[MAX_FAIL_ARGC];
        result_.GetError(env_, argv, argc);
        CallFunction(failRef_, argc, argv);
    }
    DISPLAY_HILOGD(COMP_FWK, "Call the js complete method");
    CallFunction(completeRef_, 0, nullptr);
}

bool Brightness::CheckValueType(napi_value& value, napi_valuetype checkType)
{
    napi_valuetype valueType = napi_undefined;
    napi_typeof(env_, value, &valueType);
    if (valueType != checkType) {
        DISPLAY_HILOGD(COMP_FWK, "Check input parameter error");
        return false;
    }
    return true;
}

napi_value Brightness::GetOptions(napi_value& options, const std::string& name, napi_valuetype checkType)
{
    napi_value property = nullptr;
    napi_status status = napi_get_named_property(env_, options, name.c_str(), &property);
    if (status != napi_ok) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to get the %{public}s Options property", name.c_str());
        return nullptr;
    }
    if (!CheckValueType(property, checkType)) {
        DISPLAY_HILOGW(COMP_FWK, "Get %{public}s Options property type mismatch", name.c_str());
        return nullptr;
    }
    return property;
}

void Brightness::CallFunction(napi_ref& callbackRef, size_t argc, napi_value* response)
{
    RETURN_IF(callbackRef == nullptr);

    napi_value callResult = 0;
    napi_value callback = nullptr;
    napi_get_reference_value(env_, callbackRef, &callback);
    napi_status status = napi_call_function(env_, nullptr, callback, argc, response, &callResult);
    if (status != napi_ok) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to call the callback function");
    }
    ReleaseReference(callbackRef);
}

void Brightness::ReleaseReference(napi_ref& ref)
{
    if (ref != nullptr) {
        napi_delete_reference(env_, ref);
        ref = nullptr;
    }
}
} // namespace DisplayPowerMgr
} // namespace OHOS
