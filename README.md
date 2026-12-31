# JVMTIKiller Native 模块

## 概述

Native 层位于 `tools/jvmti-lab/`，编译产物为 `native/jvmtikiller.dll`。它以 JVMTI agent 的形式通过 `-agentpath` 装载，同时提供 JNI 入口供 Java 侧的 `NativeBridge` 调用。模块负责 JVMTI 环境接管、类加载与字节码处理、玩家状态方法断点、forceKill、原生界面以及诊断日志。

核心代码：

- `jvmtikiller_native.cpp`：agent 入口、JVMTI 封装、事件回调、玩家状态防守、forceKill、热键、原生窗口、图形与栈诊断、自愈线程。
- `classfile_access.h/.cpp`：class 文件解析与字节码改写，包括基线恢复、方法调用点改写和多种模式的字节码中性化。
- `jvmti_wrappers.inc`：由脚本生成的 JVMTI 函数表包装定义。
- `generate_jvmti_wrappers.py`：生成 JVMTI 包装表的脚本。
- `build.bat`：MSVC 构建脚本，输出 `native/jvmtikiller.dll`。

## Agent 装载与 JVMTI 层

`Agent_OnLoad` 初始化日志和 `JavaVM`，随后调用 `install_jvmti`：

- 获取 JVMTI 环境和函数表，安装 `JavaVM::GetEnv` 钩子。
- 包装 JVMTI 接口表，包括事件回调、事件模式、能力查询、重转换、重定义、销毁环境等入口。
- 注册 `ClassFileLoadHook`、`ClassPrepare`、`VMInit`、`Breakpoint`、`NativeMethodBind` 回调。
- 启用断点、强制提前返回、局部变量访问、native method bind 等能力。
- 在 `VM_INIT` 阶段配置类基线并启动各类监控线程。

可选的 `intercept=1` 启动参数会打开 Forge 注册表和 EventBus 相关回调的接管；不带该参数时，这些接管保持关闭。

## 类加载与字节码处理

### ClassFileLoadHook

`cache_class_file_load_hook` 是主类加载回调，内部维护已加载类的字节缓存，并负责：

- 根据校验过的 Minecraft/Forge 基线 jar 恢复匹配类的字节。
- 合并访问标志，并在恢复后应用针对界面标题等类的字节码修正。
- 缓存类字节，供后续查询、重转换仿真和类资源读取使用。
- 对第三方 class file hook 的输出进行接管和丢弃，保留本 agent 的处理结果。

`discard_class_file_hook` 作为其他 JVMTI 环境的 `ClassFileLoadHook` 包装器，记录并阻断其原始类字节修改，同时保留本 agent 的类字节缓存与恢复逻辑。

### 隐藏类与原生类定义入口

- `install_hidden_class_cflh_patch` 在 `jvm.dll` 中定位隐藏类的 ClassFileLoadHook 分支，使其经过常规类加载回调。
- `install_define_class_rewrite_hook` 钩住导出的 `JVM_DefineClassWithSource`。普通 `ClassLoader.defineClass` 在进入 VM 前会经过这里，因此 getHealth 调用点改写不依赖 JVMTI 事件是否被其他模块修改。

### getHealth 调用点改写

`rewrite_java_health_getter_calls` 扫描每个方法的 Code 属性，将匹配的：

`invokevirtual ... getHealth()F`（运行时名 `m_21223_()F`）

改写为：

`invokestatic LivingEntity.jvmtikiller$getHealth(Object)F`

并在 `LivingEntity` 中追加对应的 `public static native` 方法。该改写保持指令长度和栈形状不变，不需要调整分支偏移或栈映射帧。

原生实现 `jvmtikiller_health_helper_native` 根据接收者类型分派：

- `Player` 接收者使用 `CallNonvirtualFloatMethod` 调用 `LivingEntity` 的基类 getHealth。
- 其他 `LivingEntity` 接收者使用普通 `CallFloatMethod`，保留虚分派。
- 其他接收者退回按其实际类型查找 getHealth。

方法在 `LivingEntity` 的 `ClassPrepare` 回调中通过 `RegisterNatives` 注册。

### 字节码中性化

`classfile_access.cpp` 还提供以下按模式匹配的改写器，供类加载回调和重转换仿真调用：

- 渲染调用和 GUI 渲染方法中性化。
- 玩家控制方法引用中性化。
- 玩家健康 override 方法清理。
- 伤害、死亡事件处理器中性化。
- 屏幕旁白空指针 guard。

## 玩家状态、断点与 forceKill

### 状态方法断点

在 `LivingEntity`、`Player`、`ServerPlayer`、`LocalPlayer` 准备完成时，为相关方法安装入口断点，并在断点回调中使用 `ForceEarlyReturn`：

- `getHealth` / `m_21223_`：正常状态返回满血值，原生死亡界面激活时返回 0。
- `isDeadOrDying`、`isAlive`、`shouldShowDeathScreen`、`die` 等玩家状态方法维护一致状态。
- `hurt`、无敌时间绕过、`setHealth`、移除实体等伤害链方法另有断点，用于记录伤害链并对无敌绕过方法执行提前返回。
- 健康方法列表使用固定数组保存，断点回调中不依赖可能被阻塞的互斥量。
- 自愈线程会周期性重新设置玩家防守断点。

### 玩家对象类

`PLAYER_CLASS_NORMALIZE` 逻辑使用 Unsafe 获取已加载类并检查玩家对象的实际类型。当玩家对象被替换为子类实现时，代码会尝试将其类型恢复为原版 `LocalPlayer` / `ServerPlayer`，并记录转换日志。

### 原生 forceKill

原生侧通过 JNI 注册 forceKill 入口，流程包括：

- 定位服务器玩家列表中的目标玩家。
- 通过客户端 bridge 或命令入口触发击杀。
- 设置原生死亡界面状态和持续时间。
- 产生原生死亡界面窗口、按钮及重绘逻辑。
- 接管或拦截错误方向的断开连接包。

### 热键

`WH_KEYBOARD_LL` 低级键盘钩子监听右 Ctrl。按键不吞掉，只向内部线程投递消息，再由该线程触发 Java 侧的 forceKill 流程。

## 重转换、重定义与原生模块防护

- `hook_get_env_table` 包装 `JavaVM::GetEnv`，`hook_jni_register_hook` 包装 `RegisterNatives`。
- JVMTI 重转换和重定义入口被包装，其他模块的请求被记录并返回成功但不执行实际类变更；本 agent 的内部路径通过保存的原始函数指针调用。
- `VM_RedefineClasses::doit` 和 `doit_prologue` 通过 `jvm.dll` 的 MSVC RTTI / vtable 定位并挂钩，用于在 VM 层识别和取消非可信调用方的重定义操作。
- 扫描已加载模块的导出表，对第三方模块的原生导出槽执行重定向；相关 worker 线程独立运行。
- `SELF_HEAL` 线程周期性检查并恢复 JVMTI 函数表槽位、`GetEnv` 指针、入口 trampoline 和隐藏类补丁。
- `CFLH_GUARD` 线程周期性为自身 JVMTI 环境重新设置回调集合和 ClassFileLoadHook 事件模式。

## 原生界面与诊断

- **原生死亡界面**：独立窗口和绘制线程，负责死亡界面背景、按钮及点击处理。
- **D3D11 叠加层**：独立的 D3D11/DXGI 渲染路径，内置玩家模型顶点与纹理处理，不经过 Minecraft 的 OpenGL 渲染管线。
- **窗口标题监控**：周期性读取客户端和服务端玩家的血量与类信息，并更新窗口标题。
- **栈诊断**：对 GL/GLFW 相关调用安装入口钩子，采样原生调用链和 Java 栈；`StackProfile` 监控线程周期性输出当前帧信息。
- **API 诊断钩子**：包装 `GetProcAddress`、`LoadLibrary`、`CreateThread`、`SwapBuffers`、`wglSwapLayerBuffers` 等入口，记录调用和模块来源。

## 日志

`logf` 使用固定大小的无锁槽位数组，生产者只占用空闲槽位，由专用写线程批量写入 `tools/jvmti-lab/native/jvmtikiller.log`。槽位占满时日志被丢弃，不在调用线程上等待磁盘 I/O 或其他线程。

## 主要线程

| 线程 | 职责 |
| --- | --- |
| 日志写线程 | 将日志槽位写入文件 |
| `SELF_HEAL` 线程 | 恢复被修改的函数表、入口钩子和 JVMTI 回调状态 |
| `CFLH_GUARD` 线程 | 维持本环境 ClassFileLoadHook 的回调与事件模式 |
| 热键线程 | 接收低级键盘钩子消息并触发 forceKill |
| 原生重定向线程 | 扫描并处理第三方模块导出 |
| 栈采样线程 | 周期性采样帧和调用栈 |
| 窗口标题线程 | 更新窗口标题中的玩家状态 |
| 叠加层线程 | 原生死亡界面或 D3D11 叠加层渲染 |
