/*
 * Copyright (c) 2022-2024 Huawei Device Co., Ltd.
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

#include <gtest/gtest.h>
#include "display_log.h"
#include "display_power_mgr_client.h"
#include "mock_brightness_manager_interface.h"
#include "brightness_manager.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::DisplayPowerMgr;
using namespace std;

namespace {
    const double NO_DISCOUNT = 1.00;
}

class BrightnessManagerTest : public Test {
public:
    void SetUp()
    {
        DisplayPowerMgrClient::GetInstance().SetDisplayState(DisplayState::DISPLAY_ON);
        DisplayPowerMgrClient::GetInstance().DiscountBrightness(NO_DISCOUNT);
    }

    void TearDown()
    {
        DisplayPowerMgrClient::GetInstance().RestoreBrightness();
        DisplayPowerMgrClient::GetInstance().CancelBoostBrightness();
    }
};

namespace {
HWTEST_F(BrightnessManagerTest, BrightnessManagerGet001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGet001 function start!");
    auto& brightnessManager = BrightnessManager::Get();
    EXPECT_NE(&brightnessManager, nullptr);
    const int sleepTime = 100000;
    usleep(sleepTime);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGet001 function end!");
}

HWTEST_F(BrightnessManagerTest, BrightnessManagerGetDiscount001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGetDiscount001 function start!");
    EXPECT_NE(BrightnessManager::Get().GetDiscount(), 0);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGetDiscount001 function end!");
}

// ==================== GetFeatureSupport Tests ====================

HWTEST_F(BrightnessManagerTest, BrightnessManagerGetFeatureSupport001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGetFeatureSupport001 function start!");
    // Legal feature type, call to ensure no crash
    BrightnessManager::Get().GetFeatureSupport(BrightnessFeatureType::DEFAULT);
    // Out-of-range sentinel BrightnessFeatureType::MAX, should return false
    EXPECT_FALSE(BrightnessManager::Get().GetFeatureSupport(BrightnessFeatureType::MAX));
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerGetFeatureSupport001 function end!");
}

// ==================== SetForcedBrightness Tests ====================

HWTEST_F(BrightnessManagerTest, BrightnessManagerSetForcedBrightness001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerSetForcedBrightness001 function start!");
    // Legal value type, call to ensure no crash
    BrightnessManager::Get().SetForcedBrightness(0.5, 0, BrightnessValueType::RELATIVE_TO_CURRENT_RANGE);
    // Out-of-range sentinel BrightnessValueType::MAX, should return false
    EXPECT_FALSE(BrightnessManager::Get().SetForcedBrightness(0.5, 0, BrightnessValueType::MAX));
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerSetForcedBrightness001 function end!");
}

// ==================== SetSceneMode Tests ====================

HWTEST_F(BrightnessManagerTest, BrightnessManagerSetSceneMode001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerSetSceneMode001 function start!");
    BrightnessManager::Get().SetSceneMode(SceneModeType::SCENE_MODE_BUSINESS, true);
    BrightnessManager::Get().SetSceneMode(SceneModeType::SCENE_MODE_CONSTANT, true);
    EXPECT_FALSE(BrightnessManager::Get().SetSceneMode(SceneModeType::MAX, true));
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerSetSceneMode001 function end!");
}

// ==================== DataReady Tests ====================

HWTEST_F(BrightnessManagerTest, BrightnessManagerDataReady001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerDataReady001 function start!");
    BrightnessManager::Get().SetDataReady(true);
    EXPECT_TRUE(BrightnessManager::Get().mDataReady.load());

    BrightnessManager::Get().SetDataReady(false);
    EXPECT_FALSE(BrightnessManager::Get().mDataReady.load());
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerDataReady001 function end!");
}

// ==================== ProcessOnFirstBooted Tests ====================

HWTEST_F(BrightnessManagerTest, BrightnessManagerProcessOnFirstBooted001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerProcessOnFirstBooted001 function start!");
#ifdef OHOS_BUILD_ENABLE_BRIGHTNESS_WRAPPER
#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
    auto& manager = BrightnessManager::Get();
    auto ext = std::make_shared<BrightnessManagerExt>();
    MockInitBrightnessManagerExt(*ext);
    {
        std::unique_lock<std::shared_mutex> lock(manager.mMutex);
        manager.mMultiBrtMgrExt[0] = ext;
        manager.mMultiBrtMgrExt[1] = nullptr;
    }

    // All non-null ext should be handled, null ext should be skipped.
    manager.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);

    {
        std::unique_lock<std::shared_mutex> lock(manager.mMutex);
        manager.mMultiBrtMgrExt.clear();
    }
#else
    MockInitBrightnessManagerExt(BrightnessManager::Get().mBrightnessManagerExt);
    BrightnessManager::Get().ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);
    BrightnessManager::Get().DeInit();
#endif
#else
    // Non-wrapper build forwards to BrightnessService, call to ensure no crash.
    BrightnessManager::Get().ProcessOnFirstBooted();
#endif
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerProcessOnFirstBooted001 function end!");
}

#ifdef DISPLAY_MANAGER_ENABLE_MULTI_SCREEN_STATE
HWTEST_F(BrightnessManagerTest, BrightnessManagerCreateExtExisted001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerCreateExtExisted001 function start!");
    auto& manager = BrightnessManager::Get();
    auto ext = std::make_shared<BrightnessManagerExt>();
    MockInitBrightnessManagerExt(*ext);
    {
        std::unique_lock<std::shared_mutex> lock(manager.mMutex);
        manager.mMultiBrtMgrExt[10] = ext;
    }

    // The ext already exists, CreateExt should not init or run ProcessOnFirstBooted again.
    manager.CreateExt(10, true);
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 0);

    {
        std::unique_lock<std::shared_mutex> lock(manager.mMutex);
        manager.mMultiBrtMgrExt.erase(10);
    }
    manager.SetDataReady(false);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerCreateExtExisted001 function end!");
}
#endif
} // namespace
