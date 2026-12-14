# GameController Framework - AI 代码生成规约

## 项目概述

本项目是 OpenHarmony 游戏控制器框架，提供：

- CAPI 给游戏开发者：设备监听、手柄输入监听
- InnerAPI 给终端厂商：设备识别管理、输入转触控配置
- 系统服务(SA 8450)：设备类型识别、按键映射配置管理

### 核心架构

```
接口层 (libohgame_controller.z.so)
    └── CAPI: game_device.h, game_pad.h

框架层 (libgamecontroller_fwk_client.z.so)
    ├── Window: 输入事件拦截
    ├── MultiModalInput: 设备上下线监听
    └── KeyMapping: 输入转触控核心(17种Handler)

服务层 (libgamecontroller_service.z.so)
    ├── DeviceManager: 设备类型识别
    └── KeyMappingConfigManager: 按键映射配置
```

---

## 代码风格规范

### 语言版本

- C++11 或以上
- 使用标准库容器：`std::vector`, `std::map`, `std::unordered_map`, `std::string`
- JSON库：nlohmann/json

### 文件头注释

- **新增文件**：版权年份使用当前年份（如2026）
- **修改现有文件**：保留原有版权年份，不做修改

```cpp
/*
 *  Copyright (c) 2026 Huawei Device Co., Ltd.
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *       http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */
```

### 代码行数限制

- **方法行数**：单个方法行数不能超过 50 行

### 命名规范

#### 命名空间

```cpp
namespace OHOS {
namespace GameController {
// 实现
}
}
```

#### 类命名

- 大驼峰：`DeviceManager`, `KeyToTouchManager`
- 单例使用宏：`DECLARE_DELAYED_SINGLETON(ClassName)`

#### 函数命名

- 大驼峰：`DeviceIdentify()`, `GetGameKeyMappingConfig()`
- 私有成员函数：大驼峰，无下划线前缀

#### 变量命名

- 成员变量：小驼峰 + 下划线后缀：`mMutex_`, `identifiedDevices_`
- 局部变量：小驼峰：`deviceId`, `keyCode`
- 常量：大驼峰或全大写：`MAX_DEVICE_NUMBER`, `DEVICE_CONFIG`

#### 枚举命名

```cpp
enum DeviceTypeEnum {
    UNKNOWN = 0,
    GAME_PAD = 1,
    HOVER_TOUCH_PAD = 2,
    GAME_KEY_BOARD = 3,
    GAME_MOUSE = 4,
};

enum MappingTypeEnum {
    SINGE_KEY_TO_TOUCH = 0,
    COMBINATION_KEY_TO_TOUCH = 1,
    // ...共17种
};
```

---

## 文件组织规范

### 目录结构

```
service/
├── device_manager/
│   ├── include/device_manager.h
│   └── src/device_manager.cpp
├── key_mapping_manager/
│   ├── include/key_mapping_config_manager.h
│   └── src/key_mapping_config_manager.cpp
└── ipc/
    ├── include/gamecontroller_server_ability.h
    └── src/gamecontroller_server_ability.cpp

frameworks/native/
├── key_mapping/src/key_to_touch_manager.cpp
├── window/src/window_input_intercept.cpp
└── sa_client/src/gamecontroller_server_client.cpp

interfaces/kits/c/
├── game_device.h
├── game_pad.h
└── game_controller_type.h
```

### 头文件规范

```cpp
#ifndef GAME_CONTROLLER_MODULE_NAME_H
#define GAME_CONTROLLER_MODULE_NAME_H

// 1. 标准库头文件
#include <vector>
#include <map>
#include <string>

// 2. 第三方库头文件
#include "nlohmann/json.hpp"

// 3. 项目内部头文件
#include "singleton.h"
#include "gamecontroller_client_model.h"

namespace OHOS {
namespace GameController {

// 声明

}
}

#endif //GAME_CONTROLLER_MODULE_NAME_H
```

---

## 注释规范

### 函数注释
- **新增或修改方法时，需同步更新方法的注释**

```cpp
/**
 * Identify the device and return the identified device.
 *
 * @param deviceInfos Information about the device to be identified
 * @param identifyResult Identification result
 * @return 0: success. Other values fail.
 */
int32_t DeviceIdentify(const std::vector<DeviceInfo> &deviceInfos, 
                       std::vector<DeviceInfo> &identifyResult);
```

### 成员变量注释

```cpp
struct DeviceInfo {
    /**
     * Product Code
     */
    int32_t product = 0;
    
    /**
     * vendor code
     */
    int32_t vendor = 0;
};
```

### 行内注释

- **单行注释使用 `//`**（仅注释一条语句时）
- **多行注释（同一注释内容跨越多行）禁止使用连续 `//`，必须使用 `/* * */` 块注释**：

```cpp
/*
 * RunTask 全程持有 taskLock_，因此第一次加锁即等待在跑的回调结束；
 * 在锁内去激活后，尚未执行的回调持锁检查标志即直接返回。
 */
std::lock_guard<ffrt::mutex> lock(taskLock_);
```

---

## 错误处理规范

### 返回值

- 成功返回 `0` 或 `GAME_CONTROLLER_SUCCESS`
- 失败返回负数错误码，定义在 `gamecontroller_errors.h`

### 参数验证

```cpp
int32_t Function(const std::string &param) {
    if (param.empty()) {
        HILOGE("param is empty");
        return GAME_CONTROLLER_ERROR_INVALID_PARAM;
    }
    // 业务逻辑
}
```

### IPC序列化/反序列化

- **集合大小判断**：在序列化/反序列化集合时，需判断集合大小是否合理

```cpp
bool Marshalling(Parcel &parcel) const {
    if (deviceInfos.size() > MAX_DEVICE_NUMBER) {
        HILOGE("deviceInfos size overflow");
        return false;
    }
    if (!parcel.WriteUInt32Vector(deviceInfos)) {
        return false;
    }
    return true;
}
```

### 枚举类型转换

- **范围判断**：枚举类型转换时，需判断值是否在有效范围内

```cpp
DeviceTypeEnum ConvertToDeviceType(int32_t type) {
    if (type < DeviceTypeEnum::UNKNOWN || type > DeviceTypeEnum::GAME_MOUSE) {
        HILOGE("invalid device type: %{public}d", type);
        return DeviceTypeEnum::UNKNOWN;
    }
    return static_cast<DeviceTypeEnum>(type);
}
```

### 日志规范

```cpp
#include "gamecontroller_log.h"

HILOGD("Device identified: %{public}s", deviceName.c_str());
HILOGI("Key mapping enabled for game: %{public}s", bundleName.c_str());
HILOGW("Config file not found: %{public}s", filePath.c_str());
HILOGE("Failed to load config: %{public}d", errorCode);
```

---

## 并发安全规范

### 锁使用

- **优先使用 `ffrt::mutex`**
- **需添加依赖**：`#include <cpp/mutex.h>`

```cpp
#include <cpp/mutex.h>

ffrt::mutex mMutex_;

int32_t SyncConfig() {
    std::lock_guard<ffrt::mutex> lock(mMutex_);
    // 访问共享资源
}
```

### 异步处理

```cpp
// 使用 ffrt 队列异步处理事件
auto handleQueue_ = std::make_unique<ffrt::queue>("KeyToTouchHandleQueue");
handleQueue_->submit([this]() {
// 异步处理逻辑
});
```

---

## 测试规范

### 单元测试位置

```
test/unittest/
├── service/
│   ├── device_manager/device_manager_test.cpp
│   └── key_mapping/key_mapping_config_manager_test.cpp
└── key_mapping/
    └── key_to_touch_manager_test.cpp
```

### 测试命名

```cpp
namespace OHOS {
namespace GameController {
namespace {
using namespace testing::ext;

class DeviceManagerTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

/**
 * @tc.name: DeviceManagerTest_DeviceIdentify_001
 * @tc.desc: Test device identify with valid input
 * @tc.type: FUNC
 * @tc.require: issueNumber
 */
HWTEST_F(DeviceManagerTest, DeviceManagerTest_DeviceIdentify_001, TestSize.Level1)
{
    // 测试实现
}
}
}
}
```

---

## 架构约束

### 禁止事项

1. **禁止在接口层暴露内部实现细节**
2. **禁止跨层调用**：接口层 → 框架层 → 服务层，不可反向
3. **禁止在循环中执行IPC调用**
4. **禁止在单例析构函数中访问其它单例**
5. **禁止使用异常捕获**（try-catch）

### 设计模式要求

1. **单例模式**：管理器类使用 `DelayedSingleton`
2. **策略模式**：17种 `KeyToTouchHandler` 继承体系
3. **观察者模式**：设备监听、输入监听回调

### IPC通信

```cpp
// SA 注册
REGISTER_SYSTEM_ABILITY_BY_ID(GameControllerServerAbility, GAME_CONTROLLER_SA_ID, true);

// SA 获取代理
sptr<IGameControllerServerInterface> GetServiceProxy() {
    auto object = samgr->CheckSystemAbility(GAME_CONTROLLER_SA_ID);
    // ...
}
```

### 代码生成约束

- **未知结构体或类定义**：遇到使用未知的结构体或类定义时，不要随意构造属性定义，应先向开发者确认

---

## 配置文件规范

### JSON 配置位置

```
etc/config/
├── device_config.json           # 设备识别配置
├── game_support_key_mapping.json # 支持输入转触控的游戏列表
├── default_key_mapping.json      # 默认按键映射配置
└── custom_key_mapping.json       # 自定义按键映射配置
```

### JSON 格式

```json
{
  "GamePad": [
    {
      "Product": 1234,
      "Vendor": 5678,
      "Type": 1,
      "NamePrefix": "Xbox"
    }
  ]
}
```

---

## 新增代码检查清单

### 新增类时

- [ ] 头文件使用 `#ifndef/#define/#endif` 守卫
- [ ] 类声明在 `OHOS::GameController` 命名空间
- [ ] 添加 Apache 2.0 版权头
- [ ] 单例类使用 `DECLARE_DELAYED_SINGLETON` 宏

### 新增函数时

- [ ] 函数名使用大驼峰命名
- [ ] 添加 Doxygen 风格注释
- [ ] 参数有效性检查
- [ ] 错误码使用项目定义的常量

### 新增源文件时

- [ ] 新增 `.cpp` 文件，需要在对应的 `BUILD.gn` 中增加配置
- [ ] 新增 `.h` 文件，如果目录不存在，需要在对应的 `BUILD.gn` 中增加目录配置

### 新增配置时

- [ ] 配置文件放在 `etc/config/` 目录
- [ ] 使用 JSON 格式
- [ ] 在 `KeyMappingConfigManager` 或 `DeviceManager` 中添加加载逻辑

### 新增Handler时

- [ ] 继承 `BaseKeyToTouchHandler`
- [ ] 实现 `HandleKeyDown()` 和 `HandleKeyUp()`
- [ ] 在 `KeyToTouchManager` 构造函数中注册
- [ ] 添加对应的 `MappingTypeEnum` 值
- [ ] 编写单元测试

---

## 参考资料

- 知识图谱：`knowledge_graph/` 目录（00-项目全景、01-架构级、02-接口级、03-实现级知识图谱）
- 需求分析输出模板：`knowledge_graph/AI_需求分析模板.md`（输出需求分析/设计文档时必须遵循该模板结构）
- README：`README_zh.md`
- OpenHarmony 编码规范