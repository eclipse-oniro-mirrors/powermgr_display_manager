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

#ifndef POWERMGR_BRIGHTNESS_LISTENER_H
#define POWERMGR_BRIGHTNESS_LISTENER_H

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>

#include "napi/native_api.h"

#include "display_brightness_listener_stub.h"

namespace OHOS {
namespace DisplayPowerMgr {
/**
 * One instance per registered display. The service pushes an AUTO_ADJUST_SWITCH event to it and the stub
 * fans the event out to every JS listener registered on that display.
 */
class AutoModeListenerStub : public DisplayBrightnessListenerStub {
public:
    explicit AutoModeListenerStub(uint32_t displayId) : displayId_(displayId) {}
    ~AutoModeListenerStub() override = default;
    void OnDataChanged(const std::string& params) override;

private:
    uint32_t displayId_;
};

/**
 * Process-wide registry that bridges JS listeners to the service-side data change listener.
 *
 * For every display only the first JS listener triggers RegisterDataChangeListener; later listeners on the
 * same display share that single service registration. The service registration is dropped once the last
 * JS listener of that display is gone (or its napi_env is destroyed).
 *
 * Registering and unregistering are serialised: the whole operation, including the blocking IPC, is
 * performed while mutex_ is held, so a second register/unregister only starts after the previous one
 * returned. This keeps the registry free of in-flight registration state.
 */
class BrightnessListenerManager {
public:
    static BrightnessListenerManager& GetInstance();

    napi_value Register(napi_env env, napi_callback_info info);
    napi_value RegisterByDisplayId(napi_env env, napi_callback_info info);
    napi_value Unregister(napi_env env, napi_callback_info info);
    napi_value UnregisterByDisplayId(napi_env env, napi_callback_info info);
    void Dispatch(uint32_t displayId, bool enabled);
    void InvokeCallback(napi_env env, uint32_t displayId, int32_t listenerId, bool enabled);

private:
    BrightnessListenerManager() = default;
    ~BrightnessListenerManager() = default;
    BrightnessListenerManager(const BrightnessListenerManager&) = delete;
    BrightnessListenerManager& operator=(const BrightnessListenerManager&) = delete;

    struct ListenerInfo {
        napi_env env;
        napi_ref ref;
    };
    struct DisplayListeners {
        std::string callerId;
        sptr<AutoModeListenerStub> stub;
        std::map<int32_t, ListenerInfo> listeners;
    };

    bool RegisterListener(napi_env env, napi_value callback, uint32_t displayId);
    void UnregisterListener(napi_env env, napi_value callback, bool hasCallback, uint32_t displayId);
    bool FindExistingListener(napi_env env, napi_value callback, uint32_t displayId) const;
    void OnEnvDestroy(napi_env env);
    void EnsureCleanupHook(napi_env env);
    static void CleanupHook(void* arg);

    std::mutex mutex_;
    int32_t nextListenerId_ {30000};
    std::map<uint32_t, DisplayListeners> displays_;
    std::set<napi_env> hookedEnvs_;
};
} // namespace DisplayPowerMgr
} // namespace OHOS

#endif // POWERMGR_BRIGHTNESS_LISTENER_H
