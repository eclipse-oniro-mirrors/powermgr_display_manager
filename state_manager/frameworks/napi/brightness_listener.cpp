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

#include <algorithm>
#include <chrono>
#include <new>
#include <optional>
#include <utility>
#include <vector>

#include "cJSON.h"

#include "brightness.h"
#include "display_common.h"
#include "display_log.h"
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
const int32_t REGISTER_INVALID_ARGS = -1;
const int32_t REGISTER_IPC_FAILED = -2;

napi_value CreateInt32(napi_env env, int32_t value)
{
    napi_value result = nullptr;
    napi_create_int32(env, value, &result);
    return result;
}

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

// Returns true and fills `enabled` when the payload is a valid auto mode event for `expectedDisplayId`.
bool ParseAutoModeEvent(const std::string& params, uint32_t expectedDisplayId, bool& enabled)
{
    cJSON* root = cJSON_Parse(params.c_str());
    if (root == nullptr) {
        DISPLAY_HILOGW(COMP_FWK, "Failed to parse auto mode event");
        return false;
    }
    std::optional<uint32_t> displayId = ParseDisplayId(cJSON_GetObjectItemCaseSensitive(root, JSON_DISPLAY_ID));
    std::optional<bool> event = ParseEvent(cJSON_GetObjectItemCaseSensitive(root, JSON_EVENT));
    bool parsed = event.has_value() && (!displayId.has_value() || *displayId == expectedDisplayId);
    if (parsed) {
        enabled = *event;
    }
    cJSON_Delete(root);
    return parsed;
}

std::pair<int32_t, sptr<AutoModeListenerStub>> TryRegisterService(uint32_t displayId,
    const std::string& callerId)
{
    auto result = TrySyncCallWithTimeout([displayId, callerId]() {
        sptr<AutoModeListenerStub> stub = new (std::nothrow) AutoModeListenerStub(displayId);
        int32_t ret = REGISTER_INVALID_ARGS;
        if (stub.GetRefPtr() != nullptr) {
            ret = DisplayPowerMgrClient::GetInstance().RegisterDataChangeListener(
                stub, DisplayDataChangeListenerType::AUTO_ADJUST_SWITCH, callerId, "", displayId);
        }
        return std::make_pair(ret, stub);
    }, "RegisterAutoModeListener");
    if (!result.has_value()) {
        DISPLAY_HILOGE(COMP_FWK, "Register auto mode listener timeout, displayId=%{public}u", displayId);
        return std::make_pair(REGISTER_IPC_FAILED, sptr<AutoModeListenerStub>());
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
    auto [isOk, callback, displayId] =
        NapiArgs::ExtractNapiArgs<NapiArgs::NapiCallback, std::optional<uint32_t>>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Register auto mode listener: invalid callback or display id");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    return CreateInt32(env, RegisterListener(env, callback.value, displayId.value_or(0)));
}

napi_value BrightnessListenerManager::Unregister(napi_env env, napi_callback_info info)
{
    auto [isOk, listenerId] = NapiArgs::ExtractNapiArgs<int32_t>(env, info);
    if (!isOk) {
        DISPLAY_HILOGW(COMP_FWK, "Unregister auto mode listener: invalid listener id");
        return Brightness::ThrowNapiError(env, DisplayErrors::ERR_PARAM_INVALID);
    }
    UnregisterListener(env, listenerId);
    return nullptr;
}

// Caller must hold mutex_. Returns the existing listener id, or REGISTER_INVALID_ARGS.
int32_t BrightnessListenerManager::FindExistingListener(napi_env env, napi_value callback, uint32_t displayId) const
{
    for (const auto& [id, info] : listeners_) {
        if (info.env != env || info.displayId != displayId || info.ref == nullptr) {
            continue;
        }
        napi_value existing = nullptr;
        if (napi_get_reference_value(env, info.ref, &existing) != napi_ok || existing == nullptr) {
            continue;
        }
        bool equal = false;
        if (napi_strict_equals(env, existing, callback, &equal) == napi_ok && equal) {
            return id;
        }
    }
    return REGISTER_INVALID_ARGS;
}

// Registers the local listener: dedup, reserve the per-display registration, keep the callback ref.
BrightnessListenerManager::PreparedListener BrightnessListenerManager::PrepareListener(
    napi_env env, napi_value callback, uint32_t displayId)
{
    PreparedListener prepared;
    std::unique_lock<std::mutex> lock(mutex_);
    EnsureCleanupHook(env);

    int32_t existing = FindExistingListener(env, callback, displayId);
    if (existing >= 0) {
        prepared.listenerId = existing;
        return prepared;
    }

    // Another env may already be registering this display; wait for it to settle.
    auto regIt = registrations_.find(displayId);
    if (regIt != registrations_.end() && regIt->second.pending) {
        bool settled = registrationCv_.wait_for(lock, std::chrono::milliseconds(DEFAULT_IPC_WAIT_TIME_MS),
            [this, displayId]() {
                auto it = registrations_.find(displayId);
                return it == registrations_.end() || !it->second.pending;
            });
        if (!settled) {
            DISPLAY_HILOGW(COMP_FWK, "Wait for pending registration timeout, displayId=%{public}u", displayId);
            return prepared;
        }
        regIt = registrations_.find(displayId);
    }
    if (regIt == registrations_.end()) {
        prepared.callerId = std::string(CALLER_ID_PREFIX) + std::to_string(nextListenerId_);
        registrations_[displayId] = RegistrationInfo {prepared.callerId, sptr<AutoModeListenerStub>(), true};
    }

    if (napi_create_reference(env, callback, 1, &prepared.ref) != napi_ok) {
        DISPLAY_HILOGE(COMP_FWK, "Failed to create auto mode callback reference");
        if (!prepared.callerId.empty()) {
            registrations_.erase(displayId);
            registrationCv_.notify_all();
        }
        prepared.ref = nullptr;
        return prepared;
    }

    prepared.listenerId = nextListenerId_++;
    listeners_[prepared.listenerId] = ListenerInfo {displayId, env, prepared.ref};
    return prepared;
}

// Applies the service registration result: keep the reservation on success, roll it back on failure.
BrightnessListenerManager::CommitResult BrightnessListenerManager::CommitRegistration(uint32_t displayId,
    const std::string& callerId, int32_t listenerId, const ServiceRegisterResult& outcome)
{
    std::lock_guard<std::mutex> lock(mutex_);
    CommitResult result;
    auto regIt = registrations_.find(displayId);
    if (outcome.first != 0) {
        if (regIt != registrations_.end() && regIt->second.callerId == callerId) {
            registrations_.erase(regIt);
        }
        listeners_.erase(listenerId);
        return result;
    }

    if (regIt != registrations_.end() && regIt->second.callerId == callerId) {
        regIt->second.stub = outcome.second;
        regIt->second.pending = false;
        // Every local listener went away while we were registering.
        result.orphan = !HasListenerOnDisplay(displayId);
        if (result.orphan) {
            registrations_.erase(regIt);
        }
    } else {
        result.orphan = true;
    }
    result.committed = true;
    return result;
}

int32_t BrightnessListenerManager::RegisterListener(napi_env env, napi_value callback, uint32_t displayId)
{
    PreparedListener prepared = PrepareListener(env, callback, displayId);
    if (prepared.listenerId < 0) {
        return prepared.listenerId;
    }

    if (!prepared.callerId.empty()) {
        // Blocking IPC must stay outside the lock.
        auto outcome = TryRegisterService(displayId, prepared.callerId);
        CommitResult commit = CommitRegistration(displayId, prepared.callerId, prepared.listenerId, outcome);
        // The reservation is no longer pending on either path; wake anyone waiting on it.
        registrationCv_.notify_all();
        if (!commit.committed) {
            napi_delete_reference(env, prepared.ref);
            DISPLAY_HILOGE(COMP_FWK, "Register auto mode listener failed: %{public}d, displayId=%{public}u",
                outcome.first, displayId);
            return outcome.first == REGISTER_INVALID_ARGS ? REGISTER_INVALID_ARGS : REGISTER_IPC_FAILED;
        }
        if (commit.orphan) {
            TryUnregisterService(displayId, prepared.callerId);
        }
    }

    DISPLAY_HILOGI(COMP_FWK, "Register auto mode listener: id=%{public}d, displayId=%{public}u",
        prepared.listenerId, displayId);
    return prepared.listenerId;
}

bool BrightnessListenerManager::UnregisterListener(napi_env env, int32_t listenerId)
{
    napi_ref ref = nullptr;
    uint32_t displayId = 0;
    std::string callerId;
    bool releaseService = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = listeners_.find(listenerId);
        if (it == listeners_.end() || it->second.env != env) {
            DISPLAY_HILOGW(COMP_FWK, "Unregister auto mode listener: id=%{public}d not found", listenerId);
            return false;
        }

        ref = it->second.ref;
        displayId = it->second.displayId;
        listeners_.erase(it);
        if (!HasListenerOnDisplay(displayId)) {
            auto regIt = registrations_.find(displayId);
            // A pending registration is released by the registering thread once it notices there is no
            // listener left on this display.
            if (regIt != registrations_.end() && !regIt->second.pending) {
                callerId = regIt->second.callerId;
                registrations_.erase(regIt);
                releaseService = true;
            }
        }
    }

    if (ref != nullptr) {
        napi_delete_reference(env, ref);
    }
    if (releaseService) {
        TryUnregisterService(displayId, callerId);
    }
    DISPLAY_HILOGI(COMP_FWK, "Unregister auto mode listener: id=%{public}d, displayId=%{public}u",
        listenerId, displayId);
    return true;
}

void BrightnessListenerManager::Dispatch(uint32_t displayId, bool enabled)
{
    std::vector<std::pair<napi_env, int32_t>> targets;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [listenerId, info] : listeners_) {
            if (info.displayId == displayId) {
                targets.emplace_back(info.env, listenerId);
            }
        }
    }

    for (const auto& target : targets) {
        auto task = [env = target.first, listenerId = target.second, enabled]() {
            BrightnessListenerManager::GetInstance().InvokeCallback(env, listenerId, enabled);
        };
        if (napi_send_event(target.first, task, napi_eprio_low, EVENT_TASK_NAME) != napi_ok) {
            DISPLAY_HILOGW(COMP_FWK, "Failed to post auto mode event, listenerId=%{public}d", target.second);
        }
    }
}

void BrightnessListenerManager::InvokeCallback(napi_env env, int32_t listenerId, bool enabled)
{
    napi_ref ref = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = listeners_.find(listenerId);
        if (it == listeners_.end() || it->second.env != env || it->second.ref == nullptr) {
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
    std::vector<napi_ref> refs;
    std::vector<std::pair<uint32_t, std::string>> releases;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hookedEnvs_.erase(env);

        std::set<uint32_t> affectedDisplays;
        for (auto it = listeners_.begin(); it != listeners_.end();) {
            if (it->second.env != env) {
                ++it;
                continue;
            }
            affectedDisplays.insert(it->second.displayId);
            if (it->second.ref != nullptr) {
                refs.push_back(it->second.ref);
            }
            it = listeners_.erase(it);
        }

        for (uint32_t displayId : affectedDisplays) {
            if (HasListenerOnDisplay(displayId)) {
                continue;
            }
            auto regIt = registrations_.find(displayId);
            if (regIt != registrations_.end() && !regIt->second.pending) {
                releases.emplace_back(displayId, regIt->second.callerId);
                registrations_.erase(regIt);
            }
        }
    }

    for (napi_ref ref : refs) {
        napi_delete_reference(env, ref);
    }
    for (const auto& [displayId, callerId] : releases) {
        TryUnregisterService(displayId, callerId);
    }
}

bool BrightnessListenerManager::HasListenerOnDisplay(uint32_t displayId) const
{
    return std::any_of(listeners_.begin(), listeners_.end(),
        [displayId](const auto& item) { return item.second.displayId == displayId; });
}
} // namespace DisplayPowerMgr
} // namespace OHOS
