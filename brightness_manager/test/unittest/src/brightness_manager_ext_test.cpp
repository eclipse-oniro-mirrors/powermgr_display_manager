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
#include "display_brightness_listener_stub.h"
#include "mock_brightness_manager_interface.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::DisplayPowerMgr;
using namespace std;
using ChangeType = OHOS::DisplayPowerMgr::DisplayDataChangeListenerType;

namespace {
    const double NO_DISCOUNT = 1.00;
    const uint32_t MAX_DEFAULT_BRIGHTNESS_LEVEL = 255;
    const uint32_t MIN_DEFAULT_BRIGHTNESS_LEVEL = 1;
    const uint32_t TEST_MODE = 1;
    const uint32_t NORMAL_MODE = 2;
    const uint32_t INIT_WAITING = 50 * 1000; // 50ms
}

BrightnessManagerExt g_BrightnessManagerExt;

class BrightnessManagerExtTest : public Test {};

namespace {
HWTEST_F(BrightnessManagerExtTest, NoInit001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.NoInit001 function start!");
    g_BrightnessManagerExt.CloseBrightnessExtLibrary();
    EXPECT_EQ(g_BrightnessManagerExt.GetState(), DisplayState::DISPLAY_UNKNOWN);

    bool retBool = g_BrightnessManagerExt.AutoAdjustBrightness(true);
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.SetBrightness(90);
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.DiscountBrightness(0.8);
    EXPECT_FALSE(retBool);

    double discount = g_BrightnessManagerExt.GetDiscount();
    EXPECT_EQ(1.0, discount);

    g_BrightnessManagerExt.SetScreenOnBrightness();

    uint32_t value = g_BrightnessManagerExt.GetScreenOnBrightness();
    EXPECT_EQ(0, value);

    g_BrightnessManagerExt.ClearOffset();

    retBool = g_BrightnessManagerExt.OverrideBrightness(255);
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.RestoreBrightness();
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.BoostBrightness(10000);
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.CancelBoostBrightness();
    EXPECT_FALSE(retBool);

    uint32_t brightness = g_BrightnessManagerExt.GetBrightness();
    EXPECT_EQ(0, brightness);

    uint32_t deviceBrightness = g_BrightnessManagerExt.GetDeviceBrightness();
    EXPECT_EQ(0, value);

    retBool = g_BrightnessManagerExt.IsBrightnessOverridden();
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.IsBrightnessBoosted();
    EXPECT_FALSE(retBool);

    uint32_t currentDisplayId = g_BrightnessManagerExt.GetCurrentDisplayId(0);
    EXPECT_EQ(0, currentDisplayId);

    retBool = g_BrightnessManagerExt.SetBrightness(100);
    EXPECT_FALSE(retBool);

    retBool = g_BrightnessManagerExt.SetMaxBrightnessNit(100);
    EXPECT_FALSE(retBool);

    // Not initialized, ProcessOnFirstBooted should be a no-op
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.NoInit001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, MockInit001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit001 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    MockClearValues();

    g_BrightnessManagerExt.SetDisplayState(0, DisplayState::DISPLAY_OFF, 0);

    MockSetValue(1.0);
    bool retBool = g_BrightnessManagerExt.AutoAdjustBrightness(true);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(2.0);
    retBool = g_BrightnessManagerExt.SetBrightness(0, 0, true);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(3.0);
    retBool = g_BrightnessManagerExt.DiscountBrightness(91.0);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(4.0);
    auto ret = g_BrightnessManagerExt.GetDiscount();
    MockClearValues();
    EXPECT_EQ(ret, 4.0);

    g_BrightnessManagerExt.SetScreenOnBrightness();

    MockSetValue(5.0);
    int onBrightness= g_BrightnessManagerExt.GetScreenOnBrightness();
    MockClearValues();
    EXPECT_EQ(onBrightness, 5);

    g_BrightnessManagerExt.ClearOffset();

    MockSetValue(6.0);
    retBool = g_BrightnessManagerExt.OverrideBrightness(0, 0);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(7.0);
    retBool = g_BrightnessManagerExt.RestoreBrightness(0);
    MockClearValues();
    EXPECT_TRUE(retBool);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, MockInit002, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit002 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    MockClearValues();

    MockSetValue(8.0);
    bool retBool = g_BrightnessManagerExt.BoostBrightness(0, 0);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(9.0);
    retBool = g_BrightnessManagerExt.CancelBoostBrightness(0);
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(10.0);
    int brightness= g_BrightnessManagerExt.GetBrightness();
    MockClearValues();
    EXPECT_EQ(brightness, 10);

    MockSetValue(11.0);
    int deviceBrightness= g_BrightnessManagerExt.GetDeviceBrightness();
    MockClearValues();
    EXPECT_EQ(deviceBrightness, 11);

    MockSetValue(12.0);
    retBool = g_BrightnessManagerExt.IsBrightnessOverridden();
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(13.0);
    retBool = g_BrightnessManagerExt.IsBrightnessBoosted();
    MockClearValues();
    EXPECT_TRUE(retBool);

    MockSetValue(14.0);
    int currentDisplayId= g_BrightnessManagerExt.GetCurrentDisplayId(1);
    MockClearValues();
    EXPECT_EQ(currentDisplayId, 14);

    MockSetValue(15.0);
    retBool = g_BrightnessManagerExt.SetMaxBrightness(1.0);
    MockClearValues();
    EXPECT_TRUE(retBool);

    g_BrightnessManagerExt.SetDisplayId(1);

    MockSetValue(16.0);
    retBool = g_BrightnessManagerExt.SetMaxBrightnessNit(1.0);
    MockClearValues();
    EXPECT_TRUE(retBool);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit002 function end!");
}

HWTEST_F(BrightnessManagerExtTest, MockInit003, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit003 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    MockClearValues();

    g_BrightnessManagerExt.WaitDimmingDone();
    EXPECT_GT(g_BrightnessManagerExt.RunJsonCommand("").length(), 0);
    // Legal values after MockInit, ensure no crash
    g_BrightnessManagerExt.GetFeatureSupport(BrightnessFeatureType::DEFAULT);
    g_BrightnessManagerExt.SetForcedBrightness(0.5, 0, BrightnessValueType::RELATIVE_TO_CURRENT_RANGE);
    g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_BUSINESS, true);
    g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_CONSTANT, true);
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    sptr<IDisplayBrightnessListener> listener = new DisplayBrightnessListenerStub();
    EXPECT_EQ(g_BrightnessManagerExt.RegisterDataChangeListener(listener, ChangeType::STABLE_LUX, "", ""), 0);
    EXPECT_EQ(g_BrightnessManagerExt.UnregisterDataChangeListener(ChangeType::STABLE_LUX, ""), 0);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.MockInit003 function end!");
}

HWTEST_F(BrightnessManagerExtTest, ProcessOnFirstBootedDisabled001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedDisabled001 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    g_BrightnessManagerExt.CloseBrightnessExtLibrary();

    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 0);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedDisabled001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, ProcessOnFirstBootedNullFunc001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedNullFunc001 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    g_BrightnessManagerExt.mProcessOnFirstBootedFunc = nullptr;

    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 0);

    // The once flag should not be consumed when the symbol is not ready.
    g_BrightnessManagerExt.mProcessOnFirstBootedFunc = reinterpret_cast<void*>(ProcessOnFirstBooted);
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedNullFunc001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, ProcessOnFirstBootedOnlyOnce001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedOnlyOnce001 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 0);

    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);

    // ProcessOnFirstBooted only needs to handle once per ext lifetime.
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedOnlyOnce001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, ProcessOnFirstBootedResetByInit001, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedResetByInit001 function start!");
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);

    // Re-init should make ProcessOnFirstBooted handle once again.
    MockInitBrightnessManagerExt(g_BrightnessManagerExt);
    g_BrightnessManagerExt.ProcessOnFirstBooted();
    EXPECT_EQ(MockGetProcessOnFirstBootedCount(), 1);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.ProcessOnFirstBootedResetByInit001 function end!");
}

HWTEST_F(BrightnessManagerExtTest, NoInit002, TestSize.Level0)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.NoInit002 function start!");
    g_BrightnessManagerExt.CloseBrightnessExtLibrary();
    EXPECT_EQ(g_BrightnessManagerExt.GetState(), DisplayState::DISPLAY_UNKNOWN);

    g_BrightnessManagerExt.WaitDimmingDone();
    EXPECT_GT(g_BrightnessManagerExt.RunJsonCommand("").length(), 0);
    // Library closed, expected to return false even with legal inputs
    EXPECT_FALSE(g_BrightnessManagerExt.GetFeatureSupport(BrightnessFeatureType::DEFAULT));
    EXPECT_FALSE(g_BrightnessManagerExt.SetForcedBrightness(0.5, 0, BrightnessValueType::RELATIVE_TO_CURRENT_RANGE));
    EXPECT_FALSE(g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_BUSINESS, true));
    EXPECT_FALSE(g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_CONSTANT, true));
    sptr<IDisplayBrightnessListener> listener = new DisplayBrightnessListenerStub();
    EXPECT_NE(g_BrightnessManagerExt.RegisterDataChangeListener(listener, ChangeType::STABLE_LUX, "", ""), 0);
    EXPECT_NE(g_BrightnessManagerExt.UnregisterDataChangeListener(ChangeType::STABLE_LUX, ""), 0);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.NoInit002 function end!");
}

HWTEST_F(BrightnessManagerExtTest, InitWithDlopen001, TestSize.Level1)
{
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.InitWithDlopen001 function start!");
    g_BrightnessManagerExt.CloseBrightnessExtLibrary();
    EXPECT_EQ(g_BrightnessManagerExt.GetState(), DisplayState::DISPLAY_UNKNOWN);

    g_BrightnessManagerExt.Init(MIN_DEFAULT_BRIGHTNESS_LEVEL, MAX_DEFAULT_BRIGHTNESS_LEVEL);
    usleep(INIT_WAITING);
    double discount = g_BrightnessManagerExt.GetDiscount();
    EXPECT_EQ(1.0, discount);
    g_BrightnessManagerExt.WaitDimmingDone();
    EXPECT_GT(g_BrightnessManagerExt.RunJsonCommand("").length(), 0);
    // Legal values after re-init (dlopen), ensure no crash
    g_BrightnessManagerExt.GetFeatureSupport(BrightnessFeatureType::DEFAULT);
    g_BrightnessManagerExt.SetForcedBrightness(0.5, 0, BrightnessValueType::RELATIVE_TO_CURRENT_RANGE);
    g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_BUSINESS, true);
    g_BrightnessManagerExt.SetSceneMode(SceneModeType::SCENE_MODE_CONSTANT, true);
    sptr<IDisplayBrightnessListener> listener = new DisplayBrightnessListenerStub();
    EXPECT_NE(g_BrightnessManagerExt.RegisterDataChangeListener(listener, ChangeType::STABLE_LUX, "", ""), 0);
    EXPECT_NE(g_BrightnessManagerExt.UnregisterDataChangeListener(ChangeType::STABLE_LUX, ""), 0);
    auto callerId = "1645_";
    EXPECT_EQ(g_BrightnessManagerExt.RegisterDataChangeListener(listener, ChangeType::STABLE_LUX, callerId, ""), 0);
    EXPECT_EQ(g_BrightnessManagerExt.UnregisterDataChangeListener(ChangeType::STABLE_LUX, callerId), 0);
    DISPLAY_HILOGI(LABEL_TEST, "BrightnessManagerExtTest.InitWithDlopen001 function end!");
}

} // namespace