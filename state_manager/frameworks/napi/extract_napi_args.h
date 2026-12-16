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

#ifndef POWERMGR_NAPI_EXTRACT_NAPI_ARGS_H
#define POWERMGR_NAPI_EXTRACT_NAPI_ARGS_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

#include "napi/native_api.h"

namespace OHOS {
namespace DisplayPowerMgr {
namespace NapiArgs {
/**
 * Extracts a JS function argument (napi_function). The handle is only valid inside the current callback scope.
 */
struct NapiCallback {
    napi_value value {nullptr};
};

namespace Detail {
// Upper bound used to probe how many arguments the JS caller actually passed. Anything above this is
// rejected anyway, so it only needs to be larger than the widest signature handled here.
constexpr size_t MAX_PROBE_ARGC = 16;

inline bool IsType(napi_env env, napi_value value, napi_valuetype expected)
{
    napi_valuetype type = napi_undefined;
    return napi_typeof(env, value, &type) == napi_ok && type == expected;
}

template <typename T>
struct ArgTraits {
    static constexpr bool isOptional = false;
    using ValueType = T;
};

template <typename T>
struct ArgTraits<std::optional<T>> {
    static constexpr bool isOptional = true;
    using ValueType = T;
};

template <typename T>
bool ExtractValue(napi_env env, napi_value value, T& out);

template <>
inline bool ExtractValue<NapiCallback>(napi_env env, napi_value value, NapiCallback& out)
{
    if (!IsType(env, value, napi_function)) {
        return false;
    }
    out.value = value;
    return true;
}

template <>
inline bool ExtractValue<bool>(napi_env env, napi_value value, bool& out)
{
    if (!IsType(env, value, napi_boolean)) {
        return false;
    }
    return napi_get_value_bool(env, value, &out) == napi_ok;
}

template <>
inline bool ExtractValue<int32_t>(napi_env env, napi_value value, int32_t& out)
{
    if (!IsType(env, value, napi_number)) {
        return false;
    }
    double number = 0.0;
    if (napi_get_value_double(env, value, &number) != napi_ok || !std::isfinite(number)) {
        return false;
    }
    int32_t parsed = 0;
    if (napi_get_value_int32(env, value, &parsed) != napi_ok) {
        return false;
    }
    // Reject fractional values instead of silently truncating them.
    if (static_cast<double>(parsed) != number) {
        return false;
    }
    out = parsed;
    return true;
}

template <>
inline bool ExtractValue<double>(napi_env env, napi_value value, double& out)
{
    if (!IsType(env, value, napi_number)) {
        return false;
    }
    double number = 0.0;
    if (napi_get_value_double(env, value, &number) != napi_ok || !std::isfinite(number)) {
        return false;
    }
    out = number;
    return true;
}

template <>
inline bool ExtractValue<uint32_t>(napi_env env, napi_value value, uint32_t& out)
{
    if (!IsType(env, value, napi_number)) {
        return false;
    }
    double number = 0.0;
    if (napi_get_value_double(env, value, &number) != napi_ok || !std::isfinite(number)) {
        return false;
    }
    // napi_get_value_uint32 wraps negatives into huge values, so range-check the double first.
    if (number < 0.0 || number > (double)UINT32_MAX) {
        return false;
    }
    uint32_t parsed = 0;
    if (napi_get_value_uint32(env, value, &parsed) != napi_ok || static_cast<double>(parsed) != number) {
        return false;
    }
    out = parsed;
    return true;
}

template <typename T>
bool ExtractOneArg(napi_env env, size_t totalArgc, size_t argIndex, napi_value* argv, T& out)
{
    using Traits = ArgTraits<T>;
    using ValueType = typename Traits::ValueType;
    if (argIndex >= totalArgc) {
        if (Traits::isOptional) {
            out = T {};
            return true;
        }
        return false;
    }

    // An optional argument may only be omitted. Passing it explicitly as undefined/null is a type
    // mismatch, so callers get a parameter error instead of silently falling back to the default.
    ValueType parsed {};
    if (!ExtractValue<ValueType>(env, argv[argIndex], parsed)) {
        return false;
    }
    out = T(parsed);
    return true;
}
} // namespace Detail

/**
 * Extract positional arguments from a napi callback.
 *
 * A plain type is mandatory, std::optional<T> may be omitted (a missing argument yields std::nullopt;
 * an explicit undefined/null is still a type mismatch), and NapiCallback extracts a JS function (e.g.
 * the listener callback). Returns std::tuple<bool, Types...>; the first element is false when the
 * caller passed too many arguments or a value does not match the expected type. No exception is
 * thrown here, the caller decides how to report the failure.
 */
template <typename... Types>
std::tuple<bool, Types...> ExtractNapiArgs(napi_env env, napi_callback_info info)
{
    constexpr size_t allowedArgc = sizeof...(Types);
    napi_value argv[Detail::MAX_PROBE_ARGC] = {};
    napi_value thisVar = nullptr;
    void* data = nullptr;
    size_t totalArgc = Detail::MAX_PROBE_ARGC;
    if (napi_get_cb_info(env, info, &totalArgc, argv, &thisVar, &data) != napi_ok ||
        totalArgc > allowedArgc) {
        return std::tuple<bool, Types...>(false, Types {}...);
    }

    std::tuple<Types...> values {};
    bool ok = true;
    size_t argIndex = 0;
    // The comma-expression keeps every argument extracted instead of short-circuiting on the first
    // failure, so the returned tuple is always fully initialised.
    std::apply([&](auto&... args) {
            (void)std::initializer_list<int> {
                (ok = Detail::ExtractOneArg(env, totalArgc, argIndex++, argv, args) && ok, 0)...
            };
        }, values);
    return std::tuple_cat(std::make_tuple(ok), values);
}
} // namespace NapiArgs
} // namespace DisplayPowerMgr
} // namespace OHOS

#endif // POWERMGR_NAPI_EXTRACT_NAPI_ARGS_H
