/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

/* This files contains faultlog fuzzer test modules. */

#include "calculationmanagercoverage_fuzzer.h"

#include "calculation_manager.h"
#include <cmath>
#include <limits>

using namespace OHOS::DisplayPowerMgr;

namespace {
const float LUX_LOW = 1.0f;
const float LUX_MEDIUM = 1000.0f;
const float LUX_HIGH = 10000.0f;
const float LUX_MAX = 100000.0f;
const int32_t BRIGHTNESS_MAX = 255;
const int32_t LOOP_COUNT = 100;
const int32_t LOOP_STEP = 10;
const int32_t MODE_DIVISOR_TWO = 2;
const int32_t MODE_DIVISOR_THREE = 3;
const int32_t FOLD_STATUS_UNKNOWN = 0;
const int32_t FOLD_STATUS_EXPAND = 1;
const int32_t FOLD_STATUS_FOLDED = 2;
const int32_t FOLD_STATUS_HALF_FOLD = 3;
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr || size < sizeof(float)) {
        return 0;
    }

    BrightnessCalculationManager manager;
    manager.InitParameters();

    if (size >= sizeof(float)) {
        float luxValue = *reinterpret_cast<const float*>(data);
        manager.GetInterpolatedValue(luxValue);
        manager.GetInterpolatedValue(0.0f);
        manager.GetInterpolatedValue(LUX_LOW);
        manager.GetInterpolatedValue(LUX_MEDIUM);
        manager.GetInterpolatedValue(LUX_HIGH);
        manager.GetInterpolatedValue(-LUX_LOW);
    }

    if (size >= sizeof(int32_t)) {
        int32_t userId = *reinterpret_cast<const int32_t*>(data);
        manager.UpdateCurrentUserId(userId);
        manager.UpdateCurrentUserId(0);
        manager.UpdateCurrentUserId(-1);
        manager.UpdateCurrentUserId(1);
    }

    if (size >= sizeof(float) * MODE_DIVISOR_TWO) {
        float posBrightness = *reinterpret_cast<const float*>(data);
        float lux = *reinterpret_cast<const float*>(data + sizeof(float));
        manager.UpdateBrightnessOffset(posBrightness, lux);
        manager.UpdateBrightnessOffset(0.0f, lux);
        manager.UpdateBrightnessOffset(static_cast<float>(BRIGHTNESS_MAX), lux);
        manager.UpdateBrightnessOffset(posBrightness, 0.0f);
        manager.UpdateBrightnessOffset(posBrightness, LUX_MAX);
    }

    manager.SetGameModeEnable(true);
    manager.SetGameModeEnable(false);
    manager.SetCameraModeEnable(true);
    manager.SetCameraModeEnable(false);

    if (size >= sizeof(uint8_t)) {
        bool gameEnable = (data[0] % MODE_DIVISOR_TWO) == 0;
        bool cameraEnable = (data[0] % MODE_DIVISOR_THREE) == 0;
        manager.SetGameModeEnable(gameEnable);
        manager.SetCameraModeEnable(cameraEnable);
    }

    if (size >= sizeof(int32_t) * MODE_DIVISOR_THREE) {
        int32_t isOffsetResetEnable = *reinterpret_cast<const int32_t*>(data);
        int32_t minOffset = *reinterpret_cast<const int32_t*>(data + sizeof(int32_t));
        int32_t maxOffset = *(reinterpret_cast<const int32_t*>(
            data + sizeof(int32_t) * MODE_DIVISOR_TWO));
        manager.ResetOffsetFromHumanFactor(isOffsetResetEnable != 0, minOffset, maxOffset);
        manager.ResetOffsetFromHumanFactor(true, 0, BRIGHTNESS_MAX);
        manager.ResetOffsetFromHumanFactor(false, 0, BRIGHTNESS_MAX);
    }

    if (size >= sizeof(int32_t)) {
        int32_t displayMode = *reinterpret_cast<const int32_t*>(data);
        manager.GetDisplayIdWithDisplayMode(displayMode);
        manager.GetSensorIdWithDisplayMode(displayMode);
        manager.GetDisplayIdWithDisplayMode(0);
        manager.GetDisplayIdWithDisplayMode(1);
        manager.GetDisplayIdWithDisplayMode(-1);
        manager.GetSensorIdWithDisplayMode(0);
        manager.GetSensorIdWithDisplayMode(1);
        manager.GetSensorIdWithDisplayMode(-1);
    }

    if (size >= sizeof(int32_t)) {
        int32_t foldStatus = *reinterpret_cast<const int32_t*>(data);
        manager.GetDisplayIdWithFoldstatus(foldStatus);
        manager.GetSensorIdWithFoldstatus(foldStatus);
        manager.GetDisplayIdWithFoldstatus(FOLD_STATUS_UNKNOWN);
        manager.GetDisplayIdWithFoldstatus(FOLD_STATUS_EXPAND);
        manager.GetDisplayIdWithFoldstatus(FOLD_STATUS_FOLDED);
        manager.GetDisplayIdWithFoldstatus(FOLD_STATUS_HALF_FOLD);
        manager.GetSensorIdWithFoldstatus(FOLD_STATUS_UNKNOWN);
        manager.GetSensorIdWithFoldstatus(FOLD_STATUS_EXPAND);
        manager.GetSensorIdWithFoldstatus(FOLD_STATUS_FOLDED);
        manager.GetSensorIdWithFoldstatus(FOLD_STATUS_HALF_FOLD);
    }

    for (size_t i = 0; i < size && i < LOOP_COUNT; i++) {
        bool gameEnable = (data[i] % MODE_DIVISOR_TWO) == 0;
        bool cameraEnable = (data[i] % MODE_DIVISOR_THREE) == 0;
        manager.SetGameModeEnable(gameEnable);
        manager.SetCameraModeEnable(cameraEnable);
        if (i % LOOP_STEP == 0 && i + sizeof(float) < size) {
            float lux = *reinterpret_cast<const float*>(data + i);
            manager.GetInterpolatedValue(lux);
        }
    }

    if (size >= sizeof(float) * MODE_DIVISOR_THREE) {
        float lux1 = *reinterpret_cast<const float*>(data);
        float lux2 = *reinterpret_cast<const float*>(data + sizeof(float));
        float brightness = *(reinterpret_cast<const float*>(
            data + sizeof(float) * MODE_DIVISOR_TWO));
        manager.UpdateBrightnessOffset(brightness, lux1);
        manager.GetInterpolatedValue(lux2);
        manager.UpdateBrightnessOffset(0.0f, 0.0f);
        manager.GetInterpolatedValue(0.0f);
        manager.UpdateBrightnessOffset(static_cast<float>(BRIGHTNESS_MAX), LUX_MAX);
        manager.GetInterpolatedValue(LUX_MAX);
    }

    return 0;
}
