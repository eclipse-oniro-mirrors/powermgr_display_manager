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

#include "lightluxmanagercoverage_fuzzer.h"

#include "light_lux_manager.h"
#include <cmath>
#include <limits>

using namespace OHOS::DisplayPowerMgr;

namespace {
const float LUX_LOW = 1.0f;
const float LUX_MEDIUM = 1000.0f;
const float LUX_HIGH = 10000.0f;
const float LUX_MAX = 100000.0f;
const float LUX_NEGATIVE = -1.0f;
const float NOISE_FACTOR = 0.1f;
const int32_t LOOP_COUNT = 100;
const int32_t LOOP_STEP_CLEAR = 10;
const int32_t LOOP_STEP_MODE = 20;
const int32_t LOOP_COUNT_MODE = 50;
const int32_t MODE_COUNT = 3;
const int32_t FLOAT_SIZE_TWO = 2;
const int32_t FLOAT_SIZE_THREE = 3;

BrightnessSceneMode g_modes[] = {
    BrightnessSceneMode::MODE_DEFAULT,
    BrightnessSceneMode::MODE_GAME,
    BrightnessSceneMode::MODE_VIDEO
};

void TestBasicLuxOperations(LightLuxManager& manager, float luxValue)
{
    manager.SetLux(luxValue);
    manager.GetLux();
    manager.SetLux(0.0f);
    manager.SetLux(LUX_NEGATIVE);
    manager.SetLux(LUX_LOW);
    manager.SetLux(LUX_MEDIUM);
    manager.SetLux(LUX_HIGH);
    manager.SetLux(LUX_MAX);
    manager.GetFilteredLux();
    manager.GetSmoothedLux();
    manager.UpdateSmoothedLux(luxValue);
    manager.UpdateSmoothedLux(0.0f);
    manager.UpdateSmoothedLux(LUX_NEGATIVE);
    manager.UpdateSmoothedLux(LUX_MAX);
    manager.IsNeedUpdateBrightness(luxValue);
    manager.IsNeedUpdateBrightness(0.0f);
    manager.IsNeedUpdateBrightness(LUX_NEGATIVE);
    manager.IsNeedUpdateBrightness(LUX_LOW);
    manager.IsNeedUpdateBrightness(LUX_MEDIUM);
}

void TestNoiseLoop(LightLuxManager& manager, const uint8_t* data, size_t size)
{
    for (size_t i = 0; i < size && i < LOOP_COUNT; i++) {
        float noiseLux = static_cast<float>(data[i]) + (static_cast<float>(i) * NOISE_FACTOR);
        manager.SetLux(noiseLux);
        manager.UpdateSmoothedLux(noiseLux);
        manager.IsNeedUpdateBrightness(noiseLux);
        if (i % LOOP_STEP_CLEAR == 0) {
            manager.ClearLuxData();
        }
        if (i % LOOP_STEP_MODE == 0) {
            manager.SetSceneMode(g_modes[i % MODE_COUNT]);
        }
    }
}

void TestDualLuxValues(LightLuxManager& manager, const uint8_t* data)
{
    float lux1 = *reinterpret_cast<const float*>(data);
    float lux2 = *reinterpret_cast<const float*>(data + sizeof(float));
    manager.SetLux(lux1);
    manager.UpdateSmoothedLux(lux1);
    manager.IsNeedUpdateBrightness(lux1);
    manager.SetLux(lux2);
    manager.UpdateSmoothedLux(lux2);
    manager.IsNeedUpdateBrightness(lux2);
    manager.SetLux(-lux1);
    manager.UpdateSmoothedLux(-lux1);
    manager.SetLux(0.0f);
    manager.UpdateSmoothedLux(0.0f);
}

void TestModeLoop(LightLuxManager& manager, const uint8_t* data, size_t size)
{
    for (size_t i = 0; i < size && i < LOOP_COUNT_MODE; i++) {
        manager.SetSceneMode(g_modes[i % MODE_COUNT]);
        if (i + sizeof(float) < size) {
            float lux = *reinterpret_cast<const float*>(data + i);
            manager.SetLux(lux);
            manager.UpdateSmoothedLux(lux);
            manager.IsNeedUpdateBrightness(lux);
            manager.SetLux(manager.GetFilteredLux());
            manager.UpdateSmoothedLux(manager.GetSmoothedLux());
            manager.IsNeedUpdateBrightness(manager.GetLux());
        }
    }
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (data == nullptr || size < sizeof(float)) {
        return 0;
    }

    LightLuxManager manager;
    manager.InitParameters();

    for (size_t i = 0; i < size && i < MODE_COUNT; i++) {
        manager.SetSceneMode(g_modes[i % MODE_COUNT]);
    }

    float luxValue = *reinterpret_cast<const float*>(data);
    TestBasicLuxOperations(manager, luxValue);

    manager.GetIsFirstLux();
    manager.ClearLuxData();

    TestNoiseLoop(manager, data, size);

    if (size >= sizeof(float) * FLOAT_SIZE_TWO) {
        TestDualLuxValues(manager, data);
    }

    manager.GetLux();
    manager.GetFilteredLux();
    manager.GetSmoothedLux();
    manager.GetIsFirstLux();

    TestModeLoop(manager, data, size);

    manager.ClearLuxData();
    manager.SetLux(LUX_MEDIUM);
    manager.ClearLuxData();
    manager.SetLux(-LUX_MEDIUM);
    manager.ClearLuxData();
    manager.InitParameters();

    if (size >= sizeof(float) * FLOAT_SIZE_THREE) {
        float lux1 = *reinterpret_cast<const float*>(data);
        float lux2 = *reinterpret_cast<const float*>(data + sizeof(float));
        float lux3 = *reinterpret_cast<const float*>(data + sizeof(float) * FLOAT_SIZE_TWO);
        manager.SetLux(lux1);
        manager.SetLux(lux2);
        manager.SetLux(lux3);
        manager.UpdateSmoothedLux(lux1);
        manager.UpdateSmoothedLux(lux2);
        manager.UpdateSmoothedLux(lux3);
    }

    return 0;
}
