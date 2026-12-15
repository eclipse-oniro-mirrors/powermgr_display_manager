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

/* This files contains faultlog fuzzer test modules. */

#define FUZZ_PROJECT_NAME "discountbrightnessseq_fuzzer"

#include "display_fuzzer.h"
#include "idisplay_power_mgr.h"

using namespace OHOS::DisplayPowerMgr;

namespace {
constexpr size_t MAX_SEQUENCE_COUNT = 10;
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data with different sequences */
    DisplayFuzzerTest g_serviceTest;

    // Test discount brightness with different sequences
    for (size_t i = 0; i < size && i < MAX_SEQUENCE_COUNT; i++) {
        g_serviceTest.TestDisplayServiceStub(
            static_cast<uint32_t>(IDisplayPowerMgrIpcCode::COMMAND_DISCOUNT_BRIGHTNESS), data, size);
        // Use different data portions for each iteration to test various scenarios
        const uint8_t* subset = data + i;
        size_t subsetSize = size - i;
        if (subsetSize > 0) {
            g_serviceTest.TestDisplayServiceStub(
                static_cast<uint32_t>(IDisplayPowerMgrIpcCode::COMMAND_DISCOUNT_BRIGHTNESS), subset, subsetSize);
        }
    }

    return 0;
}