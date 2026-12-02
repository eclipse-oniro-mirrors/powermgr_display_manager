# display_manager API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 docs/knowledge/（docs/knowledge/ 存在（含 architecture/business-context/coding-standards/glossary/Entity/Technology））——两者互补：knowledge解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。

> 源码基线：`dd31957bee9dfd11e04c01a9e07fef38de0fc867` | 生成日期：2026-12-01 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。
>
> 本仓结构说明：无顶层 interfaces 目录，API面分散在 `state_manager/`（显示电源状态服务+IDL+inner_api+napi/taihe+sa_profile+etc）与 `brightness_manager/`（亮度算法静态库）。module-registry 登记的 API面为 A2/A7/A8，实际源码还含 A1（`state_manager/interfaces/inner_api`）与 A5（`state_manager/frameworks/napi`、`state_manager/frameworks/ets/taihe`），以源码为准。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](display_manager-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](display_manager-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 文档概览

| 文档 | 内容 |
|---|---|
| [api-inventory.md](api-inventory.md) | 5类10组API面总清单：A1 inner API、A2 SA IPC（主服务+4类回调，含 multi_screen_display_state_callback）、A5 NAPI/TAIHE、A7 SA dump、A8 配置声明；消费者视图与稳定性边界 |
| [display_manager-Api.md](display_manager-Api.md) | 10个API组的五维表（接口定义/语义与场景/规格与约束/知识关联/代码与符号） |
| [display_manager-Api-Usage.md](display_manager-Api-Usage.md) | 5个需求场景用法：系统服务设亮度、订阅状态变化、注册数据监听、应用侧 @ohos.brightness、hidumper 调试 |
| [api-conventions.md](api-conventions.md) | 命名/错误码/权限/兼容性/syscap/DFX/变更检查清单 |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/（存在） | 术语表、架构、业务实体与技术机制；本目录涉及其术语时直接链接，不重复定义。docs/knowledge/ 存在（含 architecture/business-context/coding-standards/glossary/Entity/Technology），相关字段直接引用对应文档 |
| AGENTS.md（存在） | 代码修改的路由入口；AGENTS.md 存在（含知识路由），见"知识路由"段 |
| bundle.json / displaymgr.gni | API面的事实来源之一；清单以 `state_manager/interfaces/inner_api`、`state_manager/frameworks/napi`、`brightness_manager` 实际目录为准，声明与目录不一致时注明差异（本仓 `inner_kits` 声明 `displaymgr` 与 `copy_display_manager`） |
| 跨仓 interface/sdk_c | `@ohos.brightness` 的 d.ts 声明本体；本目录只登记 kit 归属与 napi 实现位置，不展开 d.ts 内容 |
| 跨仓 power_manager | `power_state_machine_info.h`（`StateChangeReason`）、`powermgr_client`、`power_permission`；`DisplayState`/`PowerOffStrategy` 被其引用，为跨仓同步点 |

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、d.ts、IPC接口码、配置格式）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期；单条目维护不动基线，但在条目内注明核实日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
- **AGENTS.md集成建议**（须用户明确同意后才改）：生成完成后可在模块根新增 `AGENTS.md` 的"知识路由"中追加 api-knowledge 一行，属代码仓文档变更需走正常评审。
