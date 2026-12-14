/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *    http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <window_input_intercept_client.h>
#include <input_manager.h>
#include "key_to_touch_manager.h"
#include "multi_modal_input_mgt_service.h"
#include "skill_key_to_touch_handler.h"
#include "gamecontroller_log.h"
#include "mouse_observation_to_touch_handler.h"
#include "keyboard_observation_to_touch_handler.h"
#include "single_key_to_touch_handler.h"
#include "observation_key_to_touch_handler.h"
#include "crosshair_key_to_touch_handler.h"
#include "mouse_left_fire_to_touch_handler.h"
#include "combination_key_to_touch_handler.h"
#include "dpad_key_to_touch_handler.h"
#include "mouse_right_key_walking_to_touch_handler.h"
#include "mouse_right_key_click_to_touch_handler.h"
#include "thumb_stick_walking_to_touch_handler.h"
#include "thumb_stick_observation_to_touch_handler.h"
#include "gamepad_skill_to_touch_handler.h"
#include "gamepad_skill_cancel_to_touch_handler.h"
#include "thumb_stick_fps_observation_to_touch_handler.h"
#include "plugin_callback_manager.h"
#include "nlohmann/json.hpp"
#include <fstream>
#include <cmath>
#include "shortcut_key_handler.h"

namespace OHOS {
namespace GameController {
namespace {
const int32_t DELAY_TIME_UNIT = 1000000;// 1s = 1000ms = 1000000μs
}

KeyToTouchManager::KeyToTouchManager()
{
    handleQueue_ = std::make_unique<ffrt::queue>("KeyToTouchHandleQueue",
                                                 ffrt::queue_attr().qos(ffrt::qos_default));
    mappingHandler_[MappingTypeEnum::SINGE_KEY_TO_TOUCH] = std::make_shared<SingleKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::COMBINATION_KEY_TO_TOUCH] = std::make_shared<CombinationKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::DPAD_KEY_TO_TOUCH] = std::make_shared<DpadKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::MOUSE_RIGHT_KEY_WALKING_TO_TOUCH] =
        std::make_shared<MouseRightKeyWalkingToTouchHandler>();
    mappingHandler_[MappingTypeEnum::SKILL_KEY_TO_TOUCH] = std::make_shared<SkillKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::OBSERVATION_KEY_TO_TOUCH] = std::make_shared<ObservationKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::KEY_BOARD_OBSERVATION_TO_TOUCH] =
        std::make_shared<KeyboardObservationToTouchHandler>();
    mappingHandler_[MappingTypeEnum::MOUSE_OBSERVATION_TO_TOUCH] = std::make_shared<MouseObservationToTouchHandler>();
    mappingHandler_[MappingTypeEnum::CROSSHAIR_KEY_TO_TOUCH] = std::make_shared<CrosshairKeyToTouchHandler>();
    mappingHandler_[MappingTypeEnum::MOUSE_LEFT_FIRE_TO_TOUCH] = std::make_shared<MouseLeftFireToTouchHandler>();
    mappingHandler_[MappingTypeEnum::MOUSE_RIGHT_KEY_CLICK_TO_TOUCH]
        = std::make_shared<MouseRightKeyClickToTouchHandler>();
    mappingHandler_[MappingTypeEnum::THUMB_STICK_WALKING_TO_TOUCH]
        = std::make_shared<ThumbStickWalkingToTouchHandler>();
    mappingHandler_[MappingTypeEnum::THUMB_STICK_OBSERVATION_TO_TOUCH]
        = std::make_shared<ThumbStickObservationToTouchHandler>();
    mappingHandler_[MappingTypeEnum::GAMEPAD_SKILL_TO_TOUCH]
        = std::make_shared<GamepadSkillToTouchHandler>();
    mappingHandler_[MappingTypeEnum::GAMEPAD_SKILL_CANCEL_TO_TOUCH]
        = std::make_shared<GamepadSkillCancelToTouchHandler>();
    mappingHandler_[MappingTypeEnum::THUMB_STICK_FPS_OBSERVATION_TO_TOUCH]
        = std::make_shared<ThumbStickFpsObservationToTouchHandler>();
    mappingHandler_[MappingTypeEnum::SHORTCUT_KEY]
        = std::make_shared<ShortcutKeyHandler>();
}

KeyToTouchManager::~KeyToTouchManager()
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (curTaskHandler_ != nullptr) {
        handleQueue_->cancel(curTaskHandler_);
    }
    handleQueue_ = nullptr;
}

void KeyToTouchManager::SetSupportKeyMapping(bool isSupportKeyMapping,
                                             const std::unordered_set<int32_t> &deviceTypeSet)
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    HILOGI("SetSupportKeyMapping. isSupportKeyMapping_ is [%{public}d]", isSupportKeyMapping);
    isSupportKeyMapping_ = isSupportKeyMapping;
    supportDeviceTypeSet_ = deviceTypeSet;
}

bool KeyToTouchManager::DispatchKeyEvent(const std::shared_ptr<MMI::KeyEvent> &keyEvent)
{
    if (keyEvent->GetKeyAction() != KeyEvent::KEY_ACTION_DOWN
        && keyEvent->GetKeyAction() != KeyEvent::KEY_ACTION_UP
        && keyEvent->GetKeyAction() != KeyEvent::KEY_ACTION_CANCEL) {
        return IsDispatchToPluginMode(keyEvent);
    }
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (!IsCanEnableKeyMapping()) {
        return IsDispatchToPluginMode(keyEvent);
    }
    int32_t keyCode = keyEvent->GetKeyCode();
    if (allMonitorKeys_.find(keyCode) == allMonitorKeys_.end()) {
        return IsDispatchToPluginMode(keyEvent);
    }

    DeviceInfo deviceInfo = DelayedSingleton<MultiModalInputMgtService>::GetInstance()->GetDeviceInfo(
        keyEvent->GetDeviceId());
    if (deviceInfo.UniqIsEmpty() || deviceInfo.name == VIRTUAL_KEYBOARD_DEVICE_NAME) {
        // 閹舵ê褰擯C閻ㄥ嫯娅勯幏鐔兼暛閻╂ü绗夐柅鍌氭値閻溾晜鐖堕幋?
        return IsDispatchToPluginMode(keyEvent);
    }
    std::unordered_set<DeviceTypeEnum> deviceTypeSet = allMonitorKeys_[keyCode];
    DeviceTypeEnum deviceType;
    if (deviceInfo.deviceType == UNKNOWN) {
        /*
         * When the device type is unknown,
         * if keyboard keys are being monitored, handle them as keyboard inputs.
         */
        if (deviceTypeSet.find(GAME_KEY_BOARD) != deviceTypeSet.end()) {
            deviceType = GAME_KEY_BOARD;
        } else {
            return IsDispatchToPluginMode(keyEvent);
        }
    } else {
        if (deviceTypeSet.find(deviceInfo.deviceType) != deviceTypeSet.end()) {
            deviceType = deviceInfo.deviceType;
        } else {
            return IsDispatchToPluginMode(keyEvent);
        }
    }
    if (!DeviceIsSupportKeyMapping(deviceType)) {
        return IsDispatchToPluginMode(keyEvent);
    }
    handleQueue_->submit([keyEvent, deviceType, deviceInfo, this] {
        HandleKeyEvent(keyEvent, deviceType, deviceInfo);
    });
    return true;
}

bool KeyToTouchManager::IsDispatchToPluginMode(const std::shared_ptr<MMI::KeyEvent> &keyEvent)
{
    if (isPluginMode_) {
        DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, keyEvent, false);
        return true;
    }
    return false;
}

bool KeyToTouchManager::DispatchPointerEvent(const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    // current only handle mouse event
    if (IsGamePadAxisEvent(pointerEvent)) {
        std::lock_guard<ffrt::mutex> lock(checkMutex_);
        if (IsCanEnableKeyMapping() && gamePadContext_ != nullptr && DeviceIsSupportKeyMapping(GAME_PAD)) {
            handleQueue_->submit([pointerEvent, this] {
                HandleGamePadAxisEvent(pointerEvent);
            });
            return true;
        }
        return false;
    }
    if (!BaseKeyToTouchHandler::IsMouseLeftButtonEvent(pointerEvent)
        && !BaseKeyToTouchHandler::IsMouseRightButtonEvent(pointerEvent)
        && !BaseKeyToTouchHandler::IsMouseMoveEvent(pointerEvent)) {
        return false;
    }

    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (IsCanEnableKeyMapping() && isMonitorMouse_ && DeviceIsSupportKeyMapping(GAME_KEY_BOARD)) {
        handleQueue_->submit([pointerEvent, this] {
            HandlePointerEvent(pointerEvent, GAME_MOUSE);
        });
        return true;
    }

    if (isPluginMode_) {
        DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, pointerEvent, false);
        return true;
    }
    return false;
}

void KeyToTouchManager::UpdateTemplateConfig(const DeviceTypeEnum &deviceType,
                                             const std::string &bundleName,
                                             const std::vector<KeyToTouchMappingInfo> &mappingInfos)
{
    handleQueue_->submit([bundleName, deviceType, mappingInfos, this] {
        if (bundleName != bundleName_) {
            HILOGW("discard UpdateTemplateConfig. bundleName is [%{public}s]; bundleName_ is [%{public}s]",
                   bundleName.c_str(), bundleName_.c_str());
            return;
        }

        HandleTemplateConfig(deviceType, mappingInfos);
    });
}

void KeyToTouchManager::UpdateWindowInfo(const WindowInfoEntity &windowInfoEntity)
{
    handleQueue_->submit([windowInfoEntity, this] {
        if (isPluginMode_) {
            if (windowInfoEntity.bundleName != bundleName_) {
                HILOGW("discard windowInfo. bundleName is [%{public}s]; bundleName_ is [%{public}s]",
                       windowInfoEntity.bundleName.c_str(), bundleName_.c_str());
                return;
            }
        }

        HandleWindowInfo(windowInfoEntity);
    });
}

void KeyToTouchManager::HandleKeyEvent(const std::shared_ptr<MMI::KeyEvent> &keyEvent,
                                       const DeviceTypeEnum &deviceType,
                                       const DeviceInfo &deviceInfo)
{
    if (!isEnableKeyMapping_) {
        DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, keyEvent, false);
        return;
    }
    std::shared_ptr<InputToTouchContext> context = nullptr;
    if (deviceType == GAME_KEY_BOARD) {
        context = gcKeyboardContext_;
    } else if (deviceType == HOVER_TOUCH_PAD) {
        context = hoverTouchPadContext_;
    } else if (deviceType == GAME_PAD) {
        context = gamePadContext_;
    }
    if (context == nullptr) {
        DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, keyEvent, false);
        return;
    }
    KeyToTouchMappingInfo keyToTouchMappingInfo;
    bool isSuccess = GetMappingInfoByKeyCode(context, keyEvent, deviceInfo, keyToTouchMappingInfo);
    if (!isSuccess) {
        return;
    }

    ExecuteHandle(context, keyToTouchMappingInfo, keyEvent, deviceInfo);
}

void KeyToTouchManager::HandlePointerEvent(const std::shared_ptr<MMI::PointerEvent> &pointerEvent,
                                           const DeviceTypeEnum &deviceType)
{
    if (!isEnableKeyMapping_ || !isMonitorMouse_ || gcKeyboardContext_ == nullptr) {
        DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, pointerEvent, false);
        return;
    }

    if (IsHandleMouseMove(gcKeyboardContext_, pointerEvent) ||
        IsHandleMouseRightButtonEvent(gcKeyboardContext_, pointerEvent) ||
        IsHandleMouseLeftButtonEvent(gcKeyboardContext_, pointerEvent)) {
        return;
    }
    DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, pointerEvent, false);
}

void KeyToTouchManager::HandleTemplateConfig(const DeviceTypeEnum &deviceType,
                                             const std::vector<KeyToTouchMappingInfo> &mappingInfos)
{
    HILOGI("HandleTemplateConfig deviceType is [%{public}d], mappingInfos size is [%{public}d]",
           deviceType, static_cast<int32_t>(mappingInfos.size()));
    for (const auto &mappingInfo: mappingInfos) {
        HILOGI("mappingInfos [%{public}s]", mappingInfo.GetKeyToTouchMappingInfoDesc().c_str());
    }
    if (deviceType == GAME_KEY_BOARD) {
        InitGcKeyboardContext(mappingInfos);
    } else if (deviceType == HOVER_TOUCH_PAD) {
        InitHoverTouchPadContext(mappingInfos);
    } else if (deviceType == GAME_PAD) {
        InitGpInputToTouchContext(mappingInfos);
    }
    ResetMonitor();
}

void KeyToTouchManager::HandleWindowInfo(const WindowInfoEntity &windowInfoEntity)
{
    HILOGI("windowInfo is [%{public}s]", windowInfoEntity.ToString().c_str());
    {
        std::lock_guard<ffrt::mutex> lock(checkMutex_);
        windowInfoEntity_ = windowInfoEntity;
    }
    UpdateContextWindowInfo(gcKeyboardContext_);
    UpdateContextWindowInfo(hoverTouchPadContext_);
    UpdateContextWindowInfo(gamePadContext_);
}

void KeyToTouchManager::UpdateContextWindowInfo(const std::shared_ptr<InputToTouchContext> &context)
{
    if (context == nullptr) {
        return;
    }
    /*
     * windowInfoEntity is read by the timer threads (via GetWindowInfoSnapshot) when
     * sending touch events, so the update must go through the locked accessor.
     */
    context->UpdateWindowInfo(windowInfoEntity_);
}

void KeyToTouchManager::InitGcKeyboardContext(const std::vector<KeyToTouchMappingInfo> &mappingInfos)
{
    if (gcKeyboardContext_ != nullptr) {
        DelayedSingleton<MouseRightKeyWalkingDelayHandleTask>::GetInstance()->CancelDelayHandle();
        DelayedSingleton<KeyboardObservationToTouchHandlerTask>::GetInstance()->StopTask();
        ReleaseContext(gcKeyboardContext_);
    }
    if (mappingInfos.empty()) {
        gcKeyboardContext_ = nullptr;
        return;
    }
    gcKeyboardContext_ = std::make_shared<InputToTouchContext>(GAME_KEY_BOARD,
                                                               windowInfoEntity_, mappingInfos);
}

void KeyToTouchManager::InitHoverTouchPadContext(const std::vector<KeyToTouchMappingInfo> &mappingInfos)
{
    if (hoverTouchPadContext_ != nullptr) {
        ReleaseContext(hoverTouchPadContext_);
    }
    if (mappingInfos.empty()) {
        hoverTouchPadContext_ = nullptr;
        return;
    }
    hoverTouchPadContext_ = std::make_shared<InputToTouchContext>(HOVER_TOUCH_PAD,
                                                                  windowInfoEntity_, mappingInfos);
}

void KeyToTouchManager::CancelGamePadHandlerTimers()
{
    auto walking = std::static_pointer_cast<ThumbStickWalkingToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_WALKING_TO_TOUCH]);
    if (walking) {
        walking->ResetState();
    }
    auto obs = std::static_pointer_cast<ThumbStickObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_OBSERVATION_TO_TOUCH]);
    if (obs) {
        obs->ResetState();
    }
    auto fps = std::static_pointer_cast<ThumbStickFpsObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_FPS_OBSERVATION_TO_TOUCH]);
    if (fps) {
        fps->ResetState();
    }
}

void KeyToTouchManager::InitGpInputToTouchContext(const std::vector<KeyToTouchMappingInfo> &mappingInfos)
{
    CancelGamePadHandlerTimers();
    if (gamePadContext_ != nullptr) {
        ReleaseContext(gamePadContext_);
    }
    if (mappingInfos.empty()) {
        gamePadContext_ = nullptr;
        return;
    }
    gamePadContext_ = std::make_shared<InputToTouchContext>(GAME_PAD,
                                                            windowInfoEntity_, mappingInfos);
}

void KeyToTouchManager::ReleaseContext(const std::shared_ptr<InputToTouchContext> &inputToTouchContext)
{
    /*
     * Take a locked snapshot before iterating, so the timer threads' locked writes
     * cannot interleave with an unlocked traversal of the shared containers.
     */
    std::vector<PointerEvent::PointerItem> pointerItems;
    inputToTouchContext->SnapshotPointerItems(pointerItems);
    if (!pointerItems.empty()) {
        // send pointer up event for all pointers
        for (
            auto &pointerItem: pointerItems) {
            std::shared_ptr<PointerEvent> pointerEvent = PointerEvent::Create();
            if (pointerEvent == nullptr) {
                HILOGE("Create PointerEvent failed.");
                continue;
            }
            pointerEvent->AddPointerItem(pointerItem);
            pointerEvent->SetDeviceId(pointerItem.GetDeviceId());
            pointerEvent->SetActionTime(pointerItem.GetDownTime());
            pointerEvent->SetAgentWindowId(inputToTouchContext->windowInfoEntity.windowId);
            pointerEvent->SetTargetWindowId(inputToTouchContext->windowInfoEntity.windowId);
            pointerEvent->SetTargetDisplayId(inputToTouchContext->windowInfoEntity.displayId);
            pointerEvent->SetId(inputToTouchContext->GetEventId());
            pointerEvent->SetPointerAction(PointerEvent::POINTER_ACTION_UP);
            pointerEvent->SetPointerId(pointerItem.GetPointerId());
            pointerEvent->SetSourceType(PointerEvent::SOURCE_TYPE_TOUCHSCREEN);
            HILOGI("ReleaseContext pointer is [%{public}s].", pointerEvent->ToString().c_str());
            DelayedSingleton<PluginCallbackManager>::GetInstance()->SendInputEvent(bundleName_, pointerEvent, true);
            DelayedSingleton<PointerManager>::GetInstance()->ReleasePointerId(pointerItem.GetPointerId());
        }
    }
    if (inputToTouchContext->isEnterCrosshairInfo) {
        if (mappingHandler_.find(MappingTypeEnum::CROSSHAIR_KEY_TO_TOUCH) != mappingHandler_.end()) {
            mappingHandler_[MappingTypeEnum::CROSSHAIR_KEY_TO_TOUCH]->ExitCrosshairKeyStatus(inputToTouchContext);
        }
    }
}

void KeyToTouchManager::ResetMonitor()
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    allMonitorKeys_.clear();
    isMonitorMouse_ = false;
    ResetAllMonitorKeysAndMouseMonitor(gcKeyboardContext_);
    ResetAllMonitorKeysAndMouseMonitor(hoverTouchPadContext_);
    ResetAllMonitorKeysAndMouseMonitor(gamePadContext_);
}

void KeyToTouchManager::ResetAllMonitorKeysAndMouseMonitor(const std::shared_ptr<InputToTouchContext> &context)
{
    if (context == nullptr) {
        return;
    }

    if (context->isMonitorMouse) {
        isMonitorMouse_ = true;
    }
    AddToMonitorKeys(context->deviceType, context->singleKeyMappings);
    AddToMonitorKeys(context->deviceType, context->mouseBtnKeyMappings);
    for (const auto &combinationKeyMapping: context->combinationKeyMappings) {
        AddToMonitorKeys(context->deviceType, combinationKeyMapping.first);
    }
}

void KeyToTouchManager::AddToMonitorKeys(const DeviceTypeEnum &deviceType,
                                         const std::unordered_map<int32_t, KeyToTouchMappingInfo> &keyMap)
{
    for (const auto &pair: keyMap) {
        AddToMonitorKeys(deviceType, pair.first);
    }
}

void KeyToTouchManager::AddToMonitorKeys(const DeviceTypeEnum &deviceType,
                                         const int32_t &keyCode)
{
    if (allMonitorKeys_.find(keyCode) == allMonitorKeys_.end()) {
        std::unordered_set<DeviceTypeEnum> deviceTypeSet;
        deviceTypeSet.insert(deviceType);
        allMonitorKeys_[keyCode] = deviceTypeSet;
    } else {
        std::unordered_set<DeviceTypeEnum> deviceTypeSet = allMonitorKeys_[keyCode];
        deviceTypeSet.insert(deviceType);
        allMonitorKeys_[keyCode] = deviceTypeSet;
    }
}

bool KeyToTouchManager::GetMappingInfoByKeyCode(const std::shared_ptr<InputToTouchContext> &context,
                                                const std::shared_ptr<MMI::KeyEvent> &keyEvent,
                                                const DeviceInfo &deviceInfo,
                                                KeyToTouchMappingInfo &keyToTouchMappingInfo)
{
    if (keyEvent->GetKeyAction() == KeyEvent::KEY_ACTION_DOWN) {
        return GetMappingInfoByKeyCodeWhenKeyDown(context, keyEvent, deviceInfo, keyToTouchMappingInfo);
    } else if (BaseKeyToTouchHandler::IsKeyUpEvent(keyEvent)) {
        return GetMappingInfoByKeyCodeWhenKeyUp(context, keyEvent, keyToTouchMappingInfo);
    } else {
        HILOGE("unknown KeyAction [%{public}d].", keyEvent->GetKeyAction());
        return false;
    }
}

bool KeyToTouchManager::GetMappingInfoByKeyCodeWhenKeyDown(const std::shared_ptr<InputToTouchContext> &context,
                                                           const std::shared_ptr<MMI::KeyEvent> &keyEvent,
                                                           const DeviceInfo &deviceInfo,
                                                           KeyToTouchMappingInfo &keyToTouchMappingInfo)
{
    int32_t keycode = keyEvent->GetKeyCode();

    /**
     * It's key up event.
     * If the current state is combinationKeyOperating and the current key pressed is the last key of the combination,
     * then keyToTouchMappingInfo is context->currentCombinationKey, otherwise obtain keyToTouchMappingInfo from
     * context->singleKeyMappings
     */
    if (context->isCombinationKeyOperating) {
        if (context->currentCombinationKey.combinationKeys.size() != MAX_COMBINATION_KEYS) {
            return false;
        }
        if (context->currentCombinationKey.combinationKeys[COMBINATION_LAST_KEYCODE_IDX] == keycode) {
            keyToTouchMappingInfo = context->currentCombinationKey;
            return true;
        }
    } else {
        if (GetMappingInfoByKeyCodeFromCombinationKey(context, keyEvent, deviceInfo, keyToTouchMappingInfo)) {
            return true;
        }
    }

    if (context->singleKeyMappings.find(keycode) != context->singleKeyMappings.end()) {
        keyToTouchMappingInfo = context->singleKeyMappings[keycode];
        return true;
    }
    return false;
}

bool KeyToTouchManager::GetMappingInfoByKeyCodeWhenKeyUp(const std::shared_ptr<InputToTouchContext> &context,
                                                         const std::shared_ptr<MMI::KeyEvent> &keyEvent,
                                                         KeyToTouchMappingInfo &keyToTouchMappingInfo)
{
    int32_t keycode = keyEvent->GetKeyCode();
    if (context->isCombinationKeyOperating) {
        /**
         * If the current state is combinationKeyOperating
         * and the current key is a combination key,
         * then keyToTouchMappingInfo is context->currentCombinationKey,
         * otherwise obtain keyToTouchMappingInfo from context->singleKeyMappings
         */
        if (context->currentCombinationKey.combinationKeys.size() != MAX_COMBINATION_KEYS) {
            return false;
        }
        if (context->currentCombinationKey.combinationKeys[COMBINATION_LAST_KEYCODE_IDX] == keycode) {
            keyToTouchMappingInfo = context->currentCombinationKey;
            return true;
        }

        if (context->singleKeyMappings.find(keycode) != context->singleKeyMappings.end()) {
            keyToTouchMappingInfo = context->singleKeyMappings[keycode];
            return true;
        }
        return false;
    }

    if (context->singleKeyMappings.find(keycode) != context->singleKeyMappings.end()) {
        keyToTouchMappingInfo = context->singleKeyMappings[keycode];
        return true;
    }
    return false;
}

bool KeyToTouchManager::GetMappingInfoByKeyCodeFromCombinationKey(const std::shared_ptr<InputToTouchContext> &context,
                                                                  const std::shared_ptr<MMI::KeyEvent> &keyEvent,
                                                                  const DeviceInfo &deviceInfo,
                                                                  KeyToTouchMappingInfo &keyToTouchMappingInfo)
{
    int32_t keycode = keyEvent->GetKeyCode();
    if (context->combinationKeyMappings.find(keycode) == context->combinationKeyMappings.end()) {
        return false;
    }
    int64_t keyDownTime = keyEvent->GetActionTime();
    int32_t deviceId = keyEvent->GetDeviceId();
    bool isCombinationKey = false;
    int64_t combinationKeyDownTime = 0;
    std::unordered_map<int32_t, KeyToTouchMappingInfo> combinationMap = context->combinationKeyMappings[keycode];
    for (const auto &keyItem: keyEvent->GetKeyItems()) {
        if (keyItem.GetDeviceId() == deviceId
            && keyItem.GetDownTime() >= deviceInfo.onlineTime
            && keyItem.GetDownTime() < keyDownTime
            && combinationMap.find(keyItem.GetKeyCode()) != combinationMap.end()) {
            isCombinationKey = true;
            if (combinationKeyDownTime == 0 || keyItem.GetDownTime() < combinationKeyDownTime) {
                /**
                 * for example, the combinationKey can be shift+B or alt+B,
                 * If we press Shift, Alt, and B in sequence,
                 * we will select Shift+B as the combination key.
                 */
                combinationKeyDownTime = keyItem.GetDownTime();
                keyToTouchMappingInfo = combinationMap[keyItem.GetKeyCode()];
                continue;
            }
        }
    }
    if (isCombinationKey) {
        return true;
    }
    return false;
}

void KeyToTouchManager::ExecuteHandle(std::shared_ptr<InputToTouchContext> &context,
                                      const KeyToTouchMappingInfo &mappingInfo,
                                      const std::shared_ptr<MMI::KeyEvent> &keyEvent, const DeviceInfo &deviceInfo)
{
    if (mappingHandler_.find(mappingInfo.mappingType) == mappingHandler_.end()) {
        return;
    }
    mappingHandler_[mappingInfo.mappingType]->HandleKeyEvent(context, keyEvent,
                                                             deviceInfo, mappingInfo);
}

void KeyToTouchManager::ExecuteHandle(std::shared_ptr<InputToTouchContext> &context,
                                      const KeyToTouchMappingInfo &mappingInfo,
                                      const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (mappingHandler_.find(mappingInfo.mappingType) == mappingHandler_.end()) {
        HILOGE("cannot find mappingHandler [%{public}d]", mappingInfo.mappingType);
        return;
    }
    mappingHandler_[mappingInfo.mappingType]->HandlePointerEvent(context, pointerEvent, mappingInfo);
}

bool KeyToTouchManager::IsHandleMouseMove(std::shared_ptr<InputToTouchContext> &context,
                                          const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (!BaseKeyToTouchHandler::IsMouseMoveEvent(pointerEvent)) {
        return false;
    }

    bool isNeedHandle = false;
    if (context->isSkillOperating) {
        mappingHandler_[SKILL_KEY_TO_TOUCH]->HandlePointerEvent(context, pointerEvent,
                                                                context->currentSkillKeyInfo);
        isNeedHandle = true;
    }

    if (context->isCrosshairMode) {
        if (context->isEnterCrosshairInfo) {
            ExecuteHandle(context, context->currentCrosshairInfo, pointerEvent);
            isNeedHandle = true;
        }
    }

    if (context->IsMouseRightWalking()) {
        if (context->mouseBtnKeyMappings.find(MOUSE_RIGHT_BUTTON_KEYCODE) != context->mouseBtnKeyMappings.end()) {
            ExecuteHandle(context, context->mouseBtnKeyMappings[MOUSE_RIGHT_BUTTON_KEYCODE],
                          pointerEvent);
            isNeedHandle = true;
        }
    }

    if (context->isPerspectiveObserving &&
        (context->currentPerspectiveObserving.mappingType == OBSERVATION_KEY_TO_TOUCH ||
            context->currentPerspectiveObserving.mappingType == MOUSE_OBSERVATION_TO_TOUCH)) {
        ExecuteHandle(context, context->currentPerspectiveObserving, pointerEvent);
        isNeedHandle = true;
    }
    return isNeedHandle;
}

bool KeyToTouchManager::IsHandleMouseRightButtonEvent(std::shared_ptr<InputToTouchContext> &context,
                                                      const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (!BaseKeyToTouchHandler::IsMouseRightButtonEvent(pointerEvent)) {
        return false;
    }

    if (context->mouseBtnKeyMappings.find(MOUSE_RIGHT_BUTTON_KEYCODE) != context->mouseBtnKeyMappings.end()) {
        ExecuteHandle(context, context->mouseBtnKeyMappings[MOUSE_RIGHT_BUTTON_KEYCODE], pointerEvent);
        return true;
    }
    return false;
}

bool KeyToTouchManager::IsHandleMouseLeftButtonEvent(std::shared_ptr<InputToTouchContext> &context,
                                                     const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (!BaseKeyToTouchHandler::IsMouseLeftButtonEvent(pointerEvent)) {
        return false;
    }

    if (context->isCrosshairMode
        && context->mouseBtnKeyMappings.find(MOUSE_LEFT_BUTTON_KEYCODE) != context->mouseBtnKeyMappings.end()) {
        // Perform mouse left button events in crosshair-mode
        ExecuteHandle(context, context->mouseBtnKeyMappings[MOUSE_LEFT_BUTTON_KEYCODE], pointerEvent);
        return true;
    }

    if (pointerEvent->GetPointerAction() == PointerEvent::POINTER_ACTION_BUTTON_UP
        && context->isMouseLeftFireOperating
        && context->mouseBtnKeyMappings.find(MOUSE_LEFT_BUTTON_KEYCODE) != context->mouseBtnKeyMappings.end()) {
        /*
         * When it's not in crosshair-mode, if it is a up event and the mouse leftButton was pressed,
         * perform mouse left button events.
         */
        ExecuteHandle(context, context->mouseBtnKeyMappings[MOUSE_LEFT_BUTTON_KEYCODE], pointerEvent);
        return true;
    }
    return false;
}

void KeyToTouchManager::SetCurrentBundleName(const std::string &bundleName, bool isEnable, bool isPluginMode)
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    handleQueue_->submit([bundleName, isEnable, isPluginMode, this] {
        std::lock_guard<ffrt::mutex> lock(checkMutex_);
        HILOGI("SetCurrentBundleName bundleName[%{public}s] isEnableKeyMapping[%{public}d]",
               bundleName.c_str(), isEnable);
        isPluginMode_ = isPluginMode;
        bundleName_ = bundleName;
        isEnableKeyMapping_ = isEnable;
    });
}

void KeyToTouchManager::EnableKeyMapping(const std::string &bundleName, bool isEnable)
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    handleQueue_->submit([bundleName, isEnable, this] {
        std::lock_guard<ffrt::mutex> lock(checkMutex_);
        if (bundleName != bundleName_) {
            HILOGW("Discard the EnableKeyMapping Operate. Because the bundleName[%{public}s] is not same "
                   "with bundleName_[%{public}s]", bundleName.c_str(), bundleName_.c_str());
            return;
        }
        HandleEnableKeyMapping(isEnable);
    });
}

void KeyToTouchManager::HandleEnableKeyMapping(bool isEnable)
{
    isEnableKeyMapping_ = isEnable;
    HILOGI("EnableKeyMapping([%{public}d]). 1 is enable", isEnable);
    CancelStickTimers();
    /*
     * Stop the keyboard observation task and the mouse-right walking delay task first,
     * so no timer thread accesses the contexts while they are being reset (lock order:
     * taskLock_ first, then g_pointerItemsMutex inside ResetContext/ResetTempVariables).
     */
    DelayedSingleton<KeyboardObservationToTouchHandlerTask>::GetInstance()->StopTask();
    DelayedSingleton<MouseRightKeyWalkingDelayHandleTask>::GetInstance()->CancelDelayHandle();
    ResetContext(gcKeyboardContext_);
    ResetContext(hoverTouchPadContext_);
    ResetContext(gamePadContext_);
    if (!isEnableKeyMapping_) {
        HILOGI("EnableKeyMapping disabled, send reset event to gtx");
        ShortcutKeyHandler::SendKeyMappingResetNotify();
    }
}

void KeyToTouchManager::ResetContext(std::shared_ptr<InputToTouchContext> &context)
{
    if (context == nullptr) {
        return;
    }
    ReleaseContext(context);
    context->ResetTempVariables();
}

bool KeyToTouchManager::IsGamePadAxisEvent(const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (pointerEvent->GetSourceType() == PointerEvent::SOURCE_TYPE_TOUCHSCREEN) {
        return false;
    }
    int32_t action = pointerEvent->GetPointerAction();
    return action == PointerEvent::POINTER_ACTION_AXIS_BEGIN
        || action == PointerEvent::POINTER_ACTION_AXIS_UPDATE
        || action == PointerEvent::POINTER_ACTION_AXIS_END;
}

void KeyToTouchManager::HandleGamePadAxisEvent(const std::shared_ptr<MMI::PointerEvent> &pointerEvent)
{
    if (gamePadContext_ == nullptr || !isEnableKeyMapping_) {
        return;
    }
    bool hasLeftStick = pointerEvent->HasAxis(PointerEvent::AxisType::AXIS_TYPE_ABS_X)
        || pointerEvent->HasAxis(PointerEvent::AxisType::AXIS_TYPE_ABS_Y);
    bool hasRightStick = pointerEvent->HasAxis(PointerEvent::AxisType::AXIS_TYPE_ABS_Z)
        || pointerEvent->HasAxis(PointerEvent::AxisType::AXIS_TYPE_ABS_RZ);
    if (hasRightStick) {
        if (gamePadContext_->isSkillOperating
            && gamePadContext_->currentSkillKeyInfo.joystick == STICK_RIGHT) {
            ExecuteHandle(gamePadContext_, gamePadContext_->currentSkillKeyInfo, pointerEvent);
        } else {
            auto it = gamePadContext_->axisMappings_.find(STICK_RIGHT);
            if (it != gamePadContext_->axisMappings_.end()) {
                ExecuteHandle(gamePadContext_, it->second, pointerEvent);
            }
        }
    }
    if (hasLeftStick) {
        if (gamePadContext_->isSkillOperating
            && gamePadContext_->currentSkillKeyInfo.joystick == STICK_LEFT) {
            ExecuteHandle(gamePadContext_, gamePadContext_->currentSkillKeyInfo, pointerEvent);
        }
        auto it = gamePadContext_->axisMappings_.find(STICK_LEFT);
        if (it != gamePadContext_->axisMappings_.end()) {
            ExecuteHandle(gamePadContext_, it->second, pointerEvent);
        }
    }
}

void KeyToTouchManager::ResetAxisHandlerStates()
{
    auto skillHandler = std::static_pointer_cast<GamepadSkillToTouchHandler>(
        mappingHandler_[MappingTypeEnum::GAMEPAD_SKILL_TO_TOUCH]);
    CancelStickTimers();
    auto obsHandler = std::static_pointer_cast<ThumbStickObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_OBSERVATION_TO_TOUCH]);
    if (obsHandler) {
        obsHandler->SetNeedCenterFirst(
            skillHandler ? !skillHandler->IsStickCentered() : false);
    }
}

void KeyToTouchManager::CancelStickTimers()
{
    // Stop running stick timers and reset handler state.
    // needCenterFirst_ is managed by ResetAxisHandlerStates ? only set
    // when the stick was pushed during a skill and hasn't been centered.
    auto obsHandler = std::static_pointer_cast<ThumbStickObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_OBSERVATION_TO_TOUCH]);
    if (obsHandler) {
        obsHandler->ResetState();
    }
    auto fpsObsHandler = std::static_pointer_cast<ThumbStickFpsObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_FPS_OBSERVATION_TO_TOUCH]);
    if (fpsObsHandler) {
        fpsObsHandler->ResetState();
    }
}

void KeyToTouchManager::ReleaseStickObservers()
{
    auto obsHandler = std::static_pointer_cast<ThumbStickObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_OBSERVATION_TO_TOUCH]);
    if (obsHandler) {
        obsHandler->ReleaseIfActive(gamePadContext_);
    }
    auto fpsHandler = std::static_pointer_cast<ThumbStickFpsObservationToTouchHandler>(
        mappingHandler_[MappingTypeEnum::THUMB_STICK_FPS_OBSERVATION_TO_TOUCH]);
    if (fpsHandler) {
        fpsHandler->ReleaseIfActive(gamePadContext_);
    }
}

bool KeyToTouchManager::IsCanEnableKeyMapping()
{
    return handleQueue_ != nullptr && isSupportKeyMapping_ && isEnableKeyMapping_ && windowInfoEntity_.isFullScreen;
}

bool KeyToTouchManager::DeviceIsSupportKeyMapping(DeviceTypeEnum deviceTypeEnum)
{
    if (supportDeviceTypeSet_.empty()) {
        // Compatibility processing, older versions does not have supportDeviceType
        return true;
    }
    if (supportDeviceTypeSet_.count(deviceTypeEnum) == 0) {
        return false;
    }
    return true;
}

void KeyToTouchManager::UpdateByDeviceStatusChanged(const DeviceInfo &deviceInfo)
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    if (deviceInfo.status == 0
        && deviceInfo.sourceTypeSet.count(MOUSE) != 0) {
        handleQueue_->submit([this] {
            if (gcKeyboardContext_ == nullptr) {
                return;
            }

            if (gcKeyboardContext_->isEnterCrosshairInfo) {
                DelayedSingleton<PluginCallbackManager>::GetInstance()->SetPointerVisible(
                    gcKeyboardContext_->windowInfoEntity.bundleName,
                    false);
            }
        });
    }
}

void KeyToTouchManager::ClearGameKeyMapping()
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    HILOGI("do ClearGameKeyMapping. the currentBundleName is [%{public}s]", bundleName_.c_str());
    isSupportKeyMapping_ = false;
    supportDeviceTypeSet_.clear();
    allMonitorKeys_.clear();
    isMonitorMouse_ = false;
    windowInfoEntity_ = WindowInfoEntity{};
    isEnableKeyMapping_ = true;
    bundleName_ = "";
    handleQueue_->submit([this] {
        if (!isPluginMode_) {
            return;
        }
        HILOGI("do InitContext.");

        // Context must be reInited first
        std::vector<KeyToTouchMappingInfo> mappingInfos;
        InitGcKeyboardContext(mappingInfos);
        InitHoverTouchPadContext(mappingInfos);
        InitGpInputToTouchContext(mappingInfos);
    });
}

void KeyToTouchManager::CheckPointerSendInterval()
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    if (gcKeyboardContext_ != nullptr) {
        gcKeyboardContext_->CheckPointerSendInterval();
    }
    if (hoverTouchPadContext_ != nullptr) {
        hoverTouchPadContext_->CheckPointerSendInterval();
    }
    if (gamePadContext_ != nullptr) {
        gamePadContext_->CheckPointerSendInterval();
    }
    curTaskHandler_ = handleQueue_->submit_h([this] {
        CheckPointerSendInterval();
    }, ffrt::task_attr().name("pointer-check-task").delay(DELAY_TIME_UNIT));
}

void KeyToTouchManager::UpdateFocusStatus(const std::string &bundleName, bool isFocus)
{
    std::lock_guard<ffrt::mutex> lock(checkMutex_);
    if (handleQueue_ == nullptr) {
        return;
    }
    handleQueue_->submit([bundleName, isFocus, this] {
        std::lock_guard<ffrt::mutex> lock(checkMutex_);
        if (bundleName != bundleName_) {
            HILOGW("Discard the UpdateFocusStatus Operate. Because the bundleName[%{public}s] is not same "
                   "with bundleName_[%{public}s]", bundleName.c_str(), bundleName_.c_str());
            return;
        }
        if (!isFocus) {
            HILOGI("Focus lost, send reset event to gtx and clear contexts");
            ShortcutKeyHandler::SendKeyMappingResetNotify();
        }
        /*
         * Stop all timer tasks before resetting the contexts, so no timer thread
         * accesses the shared containers while they are being cleared.
         */
        CancelStickTimers();
        DelayedSingleton<KeyboardObservationToTouchHandlerTask>::GetInstance()->StopTask();
        DelayedSingleton<MouseRightKeyWalkingDelayHandleTask>::GetInstance()->CancelDelayHandle();
        ResetContext(gcKeyboardContext_);
        ResetContext(hoverTouchPadContext_);
        ResetContext(gamePadContext_);
    });
}
}
}
