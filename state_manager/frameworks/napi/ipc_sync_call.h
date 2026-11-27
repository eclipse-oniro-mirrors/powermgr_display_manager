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

#ifndef POWERMGR_NAPI_IPC_SYNC_CALL_H
#define POWERMGR_NAPI_IPC_SYNC_CALL_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>

#include "display_log.h"

namespace OHOS {
namespace DisplayPowerMgr {
// A blocking IPC call that takes longer than this would freeze the JS thread, so it is abandoned.
constexpr int64_t DEFAULT_IPC_WAIT_TIME_MS = 300;
// Guards the process against a flood of stuck IPC calls: each in-flight call holds one OS thread.
constexpr int32_t MAX_IN_FLIGHT_IPC_CALLS = 10;

class IpcCallLimiter {
public:
    static IpcCallLimiter& GetInstance()
    {
        static IpcCallLimiter instance;
        return instance;
    }

    bool TryAcquire()
    {
        int32_t current = inFlight_.load(std::memory_order_relaxed);
        while (current < MAX_IN_FLIGHT_IPC_CALLS) {
            if (inFlight_.compare_exchange_weak(current, current + 1, std::memory_order_acq_rel)) {
                return true;
            }
        }
        return false;
    }

    void Release()
    {
        inFlight_.fetch_sub(1, std::memory_order_acq_rel);
    }

private:
    IpcCallLimiter() = default;
    ~IpcCallLimiter() = default;
    IpcCallLimiter(const IpcCallLimiter&) = delete;
    IpcCallLimiter& operator=(const IpcCallLimiter&) = delete;

    std::atomic<int32_t> inFlight_ {0};
};

/**
 * Run a blocking IPC call on a detached worker thread and wait at most `timeout` for its result.
 *
 * Returns std::nullopt when the limiter refuses the call or the call does not finish in time. The callable
 * must capture only plain values: it keeps running after a timeout, so capturing `this`, a napi_env or any
 * stack reference would dangle.
 *
 * This module is built with exceptions disabled, so the implementation deliberately avoids std::promise /
 * std::future: an abandoned future would make the worker throw std::future_error on set_value and terminate
 * the process. The shared state below stays alive through the worker's shared_ptr instead.
 */
template <typename Func>
auto TrySyncCallWithTimeout(Func&& func, const char* tag,
    std::chrono::milliseconds timeout = std::chrono::milliseconds(DEFAULT_IPC_WAIT_TIME_MS))
    -> std::optional<std::invoke_result_t<Func>>
{
    using ResultType = std::invoke_result_t<Func>;
    static_assert(!std::is_void_v<ResultType>, "TrySyncCallWithTimeout requires a non-void callable");

    if (!IpcCallLimiter::GetInstance().TryAcquire()) {
        DISPLAY_HILOGE(COMP_FWK, "%{public}s: too many in-flight ipc calls, skip", tag);
        return std::nullopt;
    }

    struct SharedState {
        std::mutex mutex;
        std::condition_variable cv;
        bool done {false};
        std::optional<ResultType> result;
    };
    auto state = std::make_shared<SharedState>();
    std::thread([state, funcTmp = std::forward<Func>(func)]() mutable {
        ResultType value = funcTmp();
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->result = std::move(value);
            state->done = true;
        }
        state->cv.notify_one();
        IpcCallLimiter::GetInstance().Release();
    }).detach();

    std::unique_lock<std::mutex> lock(state->mutex);
    if (!state->cv.wait_for(lock, timeout, [&state]() { return state->done; })) {
        DISPLAY_HILOGE(COMP_FWK, "%{public}s: ipc call timeout after %{public}lld ms", tag,
            static_cast<long long>(timeout.count()));
        return std::nullopt;
    }
    return state->result;
}
} // namespace DisplayPowerMgr
} // namespace OHOS

#endif // POWERMGR_NAPI_IPC_SYNC_CALL_H
