/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "brightness_listener.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cJSON.h"

#include "brightness.h"
#include "display_common.h"
#include "display_log.h"
#include "display_mgr_errors.h"
#include "display_power_mgr_client.h"
#include "extract_napi_args.h"
#include "ipc_sync_call.h"

namespace OHOS {
namespace DisplayPowerMgr {
namespace {
const char* const CALLER_ID_PREFIX = "BrightnessNapi_";
const char* const EVENT_TASK_NAME = "BrightnessAutoMode";
const char* const JSON_DISPLAY_ID = "displayId";
const char* const JSON_EVENT = "event";
// Upper bound for acquiring mutex_, whose holder may be blocked on IPC.
constexpr int32_t LOCK_WAIT_TIME_MS = 300;

// Returns the parsed display id; nullopt when the field is absent, null or invalid.
std::optional<uint32_t> ParseDisplayId(const cJSON* item)
{
    if (item == nullptr || cJSON_IsNull(item) || !cJSON_IsNumber(item)) {
        return std::nullopt;
    }
    double number = item->valuedouble;
    if (number < 0 || number > 10000) { // valid displayId range is [0, 10000]
        return std::nullopt;
    }
    uint32_t parsed = static_cast<uint32_t>(number);
    if (static_cast<double>(parsed) != number) {
        return std::nullopt;
    }
    return parsed;
}

// Returns the parsed switch state; nullopt when the event is missing or not "on"/"off".
std::optional<bool> ParseEvent(const cJSON* item)
{
    if (!cJSON_IsString(item) || item->valuestring == nullptr) {
        return std::nullopt;
    }
    std::string event = item->valuestring;
    if (event == "on") {
        return true;
    } else if (event == "off") {
        return false;
    }
    return std::nullopt;
}

// Returns true when the payload is a valid auto mode event for `expectedDisplayId` and fills `enabled`.
bool ParseAutoModeEvent(const std::string& params, uint32_t expectedDisplayId, bool& enabled)
{
    cJSON* root = cJSON_Parse(params.c_str());
    if (root == nullptr) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to parse auto mode event");
        return false;
    }
    std::optional<uint32_t> displayId = ParseDisplayId(cJSON_GetObjectItemCaseSensitive(root, JSON_DISPLAY_ID));
    std::optional<bool> event = ParseEvent(cJSON_GetObjectItemCaseSensitive(root, JSON_EVENT));
    bool parsed = event.has_value() && displayId == expectedDisplayId;
    if (parsed) {
        enabled = *event;
    }
    cJSON_Delete(root);
    return parsed;
}

bool IsSameCallback(napi_env env, napi_ref ref, napi_value callback)
{
    if (ref == nullptr || callback == nullptr) {
        return false;
    }
    napi_value existing = nullptr;
    if (napi_get_reference_value(env, ref, &existing) != napi_ok || existing == nullptr) {
        return false;
    }
    bool equal = false;
    return napi_strict_equals(env, existing, callback, &equal) == napi_ok && equal;
}

std::pair<int32_t, sptr<AutoModeListenerStub>> TryRegisterService(uint32_t displayId, const std::string& callerId)
{
    auto abandoned = std::make_shared<std::atomic<bool>>(false);
    auto result = TrySyncCallWithTimeout([displayId, callerId, abandoned]() {
        sptr<AutoModeListenerStub> stub = new (std::nothrow) AutoModeListenerStub(displayId);
        int32_t ret = static_cast<int32_t>(DisplayErrors::ERR_CONNECTION_FAIL);
        if (stub.GetRefPtr() != nullptr) {
            ret = DisplayPowerMgrClient::GetInstance().RegisterDataChangeListener(
                stub, DisplayDataChangeListenerType::AUTO_ADJUST_SWITCH, callerId, "", displayId);
        }
        // The IPC may still complete after the caller timed out; undo such a registration.
        if (ret == 0 && abandoned->load()) {
            DisplayPowerMgrClient::GetInstance().UnregisterDataChangeListener(
                DisplayDataChangeListenerType::AUTO_ADJUST_SWITCH, callerId, displayId);
            stub = nullptr;
        }
        return std::make_pair(ret, stub);
    }, "RegisterAutoModeListener");
    if (!result.has_value()) {
        abandoned->store(true);
        DISPLAY_HILOGE(COMP_FWK, "Register auto mode listener timeout, displayId=%{public}u", displayId);
        return std::make_pair(static_cast<int32_t>(DisplayErrors::ERR_CONNECTION_FAIL), sptr<AutoModeListenerStub>());
    }
    return *result;
}

void TryUnregisterService(uint32_t displayId, const std::string& callerId)
{
    auto result = TrySyncCallWithTimeout([displayId, callerId]() {
        return DisplayPowerMgrClient::GetInstance().UnregisterDataChangeListener(
            DisplayDataChangeListenerType::AUTO_ADJUST_SWITCH, callerId, displayId);
    }, "UnregisterAutoModeListener");
    if (!result.has_value()) {
        DISPLAY_HILOGE(COMP_FWK, "Unregister auto mode listener timeout, displayId=%{public}u", displayId);
    }
}

napi_value ThrowRegisterResult(napi_env env, bool success)
{
    return success ? nullptr : Brightness::ThrowNapiError(env, DisplayErrors::ERR_CONNECTION_FAIL);
}
} // namespace

void AutoModeListenerStub::OnDataChanged(const std::string& params)
{
    bool enabled = false;
    if (!ParseAutoModeEvent(params, displayId_, enabled)) {
        DISPLAY_HILOGW(COMP_FWK, "Ignore auto mode event for displayId=%{public}u: %{public}s",
            displayId_, params.c_str());
        return;
    }
    BrightnessListenerManager::GetInstance().Dispatch(displayId_, enabled);
}

BrightnessListenerManager& BrightnessListenerManager::GetInstance()
{
    static BrightnessListenerManager instance;
    return instance;
}

napi_value BrightnessListenerManager::Register(napi_env env, napi_callback_info info)
{
    auto [isOk, callback] = NapiArgs::ExtractNapiArgs<NapiArgs::NapiCallback>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Register auto mode listener: invalid callback");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    return ThrowRegisterResult(env, RegisterListener(env, callback.value, 0));
}

napi_value BrightnessListenerManager::RegisterByDisplayId(napi_env env, napi_callback_info info)
{
    auto [isOk, displayId, callback] = NapiArgs::ExtractNapiArgs<uint32_t, NapiArgs::NapiCallback>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Register auto mode listener: invalid display id or callback");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    return ThrowRegisterResult(env, RegisterListener(env, callback.value, displayId));
}

napi_value BrightnessListenerManager::Unregister(napi_env env, napi_callback_info info)
{
    auto [isOk, callback] = NapiArgs::ExtractNapiArgs<std::optional<NapiArgs::NapiCallback>>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Unregister auto mode listener: invalid callback");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    bool hasCallback = callback.has_value();
    UnregisterListener(env, hasCallback ? callback->value : nullptr, hasCallback, 0);
    return nullptr;
}

napi_value BrightnessListenerManager::UnregisterByDisplayId(napi_env env, napi_callback_info info)
{
    auto [isOk, displayId, callback] =
        NapiArgs::ExtractNapiArgs<uint32_t, std::optional<NapiArgs::NapiCallback>>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Unregister auto mode listener: invalid display id or callback");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    bool hasCallback = callback.has_value();
    UnregisterListener(env, hasCallback ? callback->value : nullptr, hasCallback, displayId);
    return nullptr;
}

// Caller must hold mutex_.
bool BrightnessListenerManager::FindExistingListener(napi_env env, napi_value callback,
    uint32_t displayId) const
{
    auto displayIt = displays_.find(displayId);
    if (displayIt == displays_.end()) {
        return false;
    }
    for (const auto& item : displayIt->second.listeners) {
        if (item.second.env == env && IsSameCallback(env, item.second.ref, callback)) {
            return true;
        }
    }
    return false;
}

// The lock is held across the IPC on purpose: the stub the IPC creates has to land in the registry that
// the same call updates. The wait for the lock is bounded by LOCK_WAIT_TIME_MS.
bool BrightnessListenerManager::RegisterListener(napi_env env, napi_value callback, uint32_t displayId)
{
    std::unique_lock lock(mutex_, std::defer_lock);
    if (!lock.try_lock_for(std::chrono::milliseconds(LOCK_WAIT_TIME_MS))) {
        DISPLAY_HILOGE(COMP_FWK, "Register auto mode listener: wait lock timeout after %{public}d ms,"
            " displayId=%{public}u", LOCK_WAIT_TIME_MS, displayId);
        return false;
    }
    EnsureCleanupHook(env);
    if (FindExistingListener(env, callback, displayId)) {
        DISPLAY_HILOGI(COMP_FWK, "Auto mode listener already registered, displayId=%{public}u", displayId);
        return true;
    }
    napi_ref ref = nullptr;
    if (napi_create_reference(env, callback, 1, &ref) != napi_ok) {
        DISPLAY_HILOGE(COMP_FWK, "Failed to create auto mode callback reference");
        return false;
    }
    auto displayIt = displays_.find(displayId);
    if (displayIt == displays_.end()) {
        std::string callerId = std::string(CALLER_ID_PREFIX) + std::to_string(nextListenerId_);
        auto outcome = TryRegisterService(displayId, callerId);
        if (outcome.first != 0 || outcome.second == nullptr) {
            DISPLAY_HILOGE(COMP_FWK, "Register auto mode listener failed: %{public}d, displayId=%{public}u",
                outcome.first, displayId);
            napi_delete_reference(env, ref);
            return false;
        }
        displayIt = displays_.emplace(displayId, DisplayListeners {callerId, outcome.second, {}}).first;
    }
    int32_t listenerId = nextListenerId_++;
    displayIt->second.listeners[listenerId] = ListenerInfo {env, ref};
    DISPLAY_HILOGI(COMP_FWK, "Register auto mode listener: id=%{public}d, displayId=%{public}u",
        listenerId, displayId);
    return true;
}

// The service registration is released outside the lock, keyed by the removed registration's callerId so a
// concurrent re-registration of the same display is unaffected.
void BrightnessListenerManager::UnregisterListener(napi_env env, napi_value callback, bool hasCallback,
    uint32_t displayId)
{
    std::optional<std::string> callerIdToRelease;
    bool found = false;
    {
        std::lock_guard lock(mutex_);
        auto displayIt = displays_.find(displayId);
        if (displayIt == displays_.end()) {
            DISPLAY_HILOGW(COMP_FWK, "Unregister auto mode listener: displayId=%{public}u not found", displayId);
            return;
        }
        auto& listeners = displayIt->second.listeners;
        for (auto it = listeners.begin(); it != listeners.end();) {
            if (it->second.env != env || (hasCallback && !IsSameCallback(env, it->second.ref, callback))) {
                ++it;
                continue;
            }
            found = true;
            if (it->second.ref != nullptr) {
                napi_delete_reference(env, it->second.ref);
            }
            it = listeners.erase(it);
        }
        if (listeners.empty()) {
            callerIdToRelease = displayIt->second.callerId;
            displays_.erase(displayIt);
        }
    }
    DISPLAY_HILOGI(COMP_FWK, "Unregister auto mode listener: displayId=%{public}u, byCallback=%{public}d,"
        " found=%{public}d", displayId, hasCallback, found);
    if (callerIdToRelease.has_value()) {
        TryUnregisterService(displayId, *callerIdToRelease);
    }
}

void BrightnessListenerManager::Dispatch(uint32_t displayId, bool enabled)
{
    std::vector<std::pair<napi_env, int32_t>> targets;
    {
        std::lock_guard lock(mutex_);
        auto displayIt = displays_.find(displayId);
        if (displayIt == displays_.end()) {
            return;
        }
        for (const auto& [listenerId, info] : displayIt->second.listeners) {
            targets.emplace_back(info.env, listenerId);
        }
    }
    for (const auto& target : targets) {
        auto task = [env = target.first, listenerId = target.second, displayId, enabled]() {
            BrightnessListenerManager::GetInstance().InvokeCallback(env, displayId, listenerId, enabled);
        };
        if (napi_send_event(target.first, task, napi_eprio_low, EVENT_TASK_NAME) != napi_ok) {
            DISPLAY_HILOGW(COMP_FWK, "Failed to post auto mode event, listenerId=%{public}d", target.second);
        }
    }
}

void BrightnessListenerManager::InvokeCallback(napi_env env, uint32_t displayId, int32_t listenerId,
    bool enabled)
{
    napi_ref ref = nullptr;
    {
        std::lock_guard lock(mutex_);
        auto displayIt = displays_.find(displayId);
        if (displayIt == displays_.end()) {
            return;
        }
        auto it = displayIt->second.listeners.find(listenerId);
        if (it == displayIt->second.listeners.end() || it->second.env != env || it->second.ref == nullptr) {
            return;
        }
        ref = it->second.ref;
    }
    napi_handle_scope scope = nullptr;
    if (napi_open_handle_scope(env, &scope) != napi_ok) {
        return;
    }
    napi_value callback = nullptr;
    if (napi_get_reference_value(env, ref, &callback) == napi_ok && callback != nullptr) {
        napi_value argument = nullptr;
        if (napi_get_boolean(env, enabled, &argument) == napi_ok) {
            napi_value argv[1] = {argument};
            napi_value result = nullptr;
            if (napi_call_function(env, nullptr, callback, 1, argv, &result) != napi_ok) {
                DISPLAY_HILOGW(COMP_FWK, "Auto mode callback failed, listenerId=%{public}d", listenerId);
            }
        }
    }
    napi_close_handle_scope(env, scope);
}

void BrightnessListenerManager::EnsureCleanupHook(napi_env env)
{
    if (hookedEnvs_.count(env) != 0) {
        return;
    }
    auto* context = new (std::nothrow) std::pair<BrightnessListenerManager*, napi_env>(this, env);
    if (context == nullptr) {
        return;
    }
    if (napi_add_env_cleanup_hook(env, CleanupHook, context) != napi_ok) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to add napi env cleanup hook");
        delete context;
        return;
    }
    hookedEnvs_.insert(env);
}

void BrightnessListenerManager::CleanupHook(void* arg)
{
    auto* context = static_cast<std::pair<BrightnessListenerManager*, napi_env>*>(arg);
    if (context == nullptr) {
        return;
    }
    if (context->first != nullptr) {
        context->first->OnEnvDestroy(context->second);
    }
    delete context;
}

void BrightnessListenerManager::OnEnvDestroy(napi_env env)
{
    std::vector<std::pair<uint32_t, std::string>> releases;
    {
        std::lock_guard lock(mutex_);
        hookedEnvs_.erase(env);

        for (auto displayIt = displays_.begin(); displayIt != displays_.end();) {
            auto& listeners = displayIt->second.listeners;
            for (auto it = listeners.begin(); it != listeners.end();) {
                if (it->second.env != env) {
                    ++it;
                    continue;
                }
                if (it->second.ref != nullptr) {
                    napi_delete_reference(env, it->second.ref);
                }
                it = listeners.erase(it);
            }
            if (listeners.empty()) {
                releases.emplace_back(displayIt->first, displayIt->second.callerId);
                displayIt = displays_.erase(displayIt);
            } else {
                ++displayIt;
            }
        }
    }
    for (const auto& [displayId, callerId] : releases) {
        TryUnregisterService(displayId, callerId);
    }
}
} // namespace DisplayPowerMgr
} // namespace OHOS
