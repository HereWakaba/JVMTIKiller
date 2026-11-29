# JVMTIKiller Native 源码说明

本文只说明 `tools/jvmti-lab` 下的 Native 部分，包括 DLL 构建、JVMTI 环境与事件包装、Class 文件解析和字节码改写，以及 Windows 运行时模块。

文中路径约定：

- `tools/jvmti-lab/`：当前仓库的 Native 源码目录。
- `JDK17/`：本地 JDK 17 参考源码根目录，对应 `E:\Minecraft\JVMTIKiller\libs\jdk17-master`。该目录用于对照 JNI、JVMTI 和 HotSpot 实现，不是 Native 工程的构建依赖。

## 目录

- Native 模块的组成与构建
- JVMTI 环境、事件与函数表包装
- Class 文件解析与字节码改写流水线
- Windows 运行时模块

## Native 模块的组成与构建

Native 部分是一个独立的 Windows x64 DLL 工程，位于 `tools/jvmti-lab`。它通过一份批处理脚本直接调用 MSVC，不依赖 Gradle 或 CMake。源码可以分成以下核心文件：

- `tools/jvmti-lab/jvmtikiller_native.cpp`：主体实现，包含全局状态、日志、JVMTI 接口封装、类字节码缓存与处理流程、Windows 图形和窗口相关逻辑，以及三个对外入口。
- `tools/jvmti-lab/classfile_access.h`：类文件处理接口声明，定义 `RenderCallChange` 和七个字节数组变换函数，包括访问标志合并，以及渲染调用、界面绘制、角色控制、事件处理、生命值覆盖和屏幕文本六类方法改写入口（`tools/jvmti-lab/classfile_access.h:7`）。
- `tools/jvmti-lab/classfile_access.cpp`：上述接口的实现，内部带有常量池、类头、字段、方法和 Code 属性的解析器，负责定位字节码并进行定点修改。
- `tools/jvmti-lab/jvmti_wrappers.inc`：由生成脚本产生的包含文件，集中声明 JVMTI 函数的转发包装，并在末尾用 `jvmti_wrap_infos` 表描述函数槽位偏移、名称、包装函数和原函数指针（`tools/jvmti-lab/jvmti_wrappers.inc:1822`）。
- `tools/jvmti-lab/generate_jvmti_wrappers.py`：读取 `jvmti.h` 中的 `jvmtiInterface_1_` 声明，生成普通 JVMTI 转发函数和 `jvmti_wrap_infos` 注册表。少数函数由主体中的专用包装器处理（`tools/jvmti-lab/generate_jvmti_wrappers.py:5`、`tools/jvmti-lab/generate_jvmti_wrappers.py:99`）。
- `tools/jvmti-lab/build.bat`：构建入口；`native/jvmtikiller.dll` 是最终输出，`native` 目录由脚本自动创建。

主体文件开头包含 `jni.h`、`jvmti.h` 和 Windows 头文件（`tools/jvmti-lab/jvmtikiller_native.cpp:1`），随后保存 `JavaVM`、`jvmtiEnv`、函数表以及各类容器和同步对象（`tools/jvmti-lab/jvmtikiller_native.cpp:30`）。`jvmti_wrappers.inc` 在主体的中部被包含（`tools/jvmti-lab/jvmtikiller_native.cpp:295`），因此它依赖主体提前定义的日志开关和函数指针。

### Windows x64 DLL 的构建流程

`build.bat` 要求调用者预先设置 `JAVA_HOME` 和 `VCVARS`：前者指向一套 JDK，后者指向能够初始化 x64 MSVC 环境的批处理文件（`tools/jvmti-lab/build.bat:3`）。脚本先切换到自身目录，创建 `native` 子目录，再执行 `call "%VCVARS%" x64`，让后续 `cl` 使用 x64 编译器和链接器（`tools/jvmti-lab/build.bat:11`）。

实际编译参数位于 `tools/jvmti-lab/build.bat:15`：

- `/std:c++17` 指定 C++17；`/EHsc` 启用标准 C++ 异常处理；`/MT` 使用静态多线程运行库。
- `/O2` 采用速度优先优化，`/W3` 启用第三级警告，`/nologo` 隐藏编译器横幅。
- `/I"%JAVA_HOME%\include"` 和 `/I"%JAVA_HOME%\include\win32"` 提供 JNI/JVMTI 及平台头文件。
- `/LD` 生成动态链接库，输入为 `jvmtikiller_native.cpp` 和 `classfile_access.cpp`。
- `/Fe:native\jvmtikiller.dll` 指定 DLL 名称与相对输出目录。
- 链接阶段使用 `/MACHINE:X64`，并链接 `gdi32.lib`、`msimg32.lib`、`user32.lib`，分别对应图形绘制和 Windows 用户界面功能（`tools/jvmti-lab/build.bat:18`）。

脚本最后原样返回编译器和链接器的错误码（`tools/jvmti-lab/build.bat:19`），便于集成到其他构建流程。

### JNI/JVMTI 头文件的来源

编译实际使用的是 `JAVA_HOME` 下已安装 JDK 的 `include` 目录，而不是把 JDK 源码树作为 include 路径。`jni.h` 定义 `JavaVM` 的函数表，其中 `GetEnv` 接受版本号并输出对应接口（`JDK17/src/java.base/share/native/include/jni.h:1915`），同时声明由本地库提供的 `JNI_OnLoad`（`JDK17/src/java.base/share/native/include/jni.h:1968`）。

JDK17 源码目录保存的是 JVMTI 规范描述 `jvmti.xml`，其中定义了 `Agent_OnLoad` 的原型及其启动阶段语义（`JDK17/src/hotspot/share/prims/jvmti.xml:561`）。发布 JDK 的 `jvmti.h` 则由这套描述生成，额外提供版本常量、`jvmtiEnv` 和 `jvmtiInterface_1_` 函数表布局。工程使用的 `jvmtiInterface_1_` 结构大小和 `offsetof` 必须与目标 JDK 保持一致，因为安装过程会直接修改该表中的函数指针。

### 三个入口的关系与初始化顺序

三个入口服务于不同的加载时机，但最终汇入同一个 `install_jvmti` 函数。

`JNI_OnLoad(JavaVM*, void*)` 在 DLL 作为普通 JNI 本地库被加载时由虚拟机调用。本项目只初始化日志、保存 `g_vm`，并通过 `GetModuleHandleExW` 和 `GetModuleFileNameW` 记录 DLL 路径，最后返回 `JNI_VERSION_1_8`（`tools/jvmti-lab/jvmtikiller_native.cpp:7487`）。它不会立即安装 JVMTI 包装。

这样可以把“库已加载”和“功能已安装”分开：提前保存的 `JavaVM*` 是后续获取 JVMTI 环境的前提，`install_jvmti` 发现它为空时会直接返回 0（`tools/jvmti-lab/jvmtikiller_native.cpp:7324`）。

`Agent_OnLoad` 在 DLL 作为 JVMTI 代理库加载时由虚拟机调用。该入口同样先初始化日志并保存 `g_vm`，随后以 `false`、`false` 和 `5000` 为参数调用 `install_jvmti`，即关闭两类调用日志，并将自恢复延迟设为 5 秒；返回值决定最终返回 `JNI_OK` 还是 `JNI_ERR`（`tools/jvmti-lab/jvmtikiller_native.cpp:7474`）。

JDK 规范说明，`Agent_OnLoad` 发生在虚拟机完成初始化之前，此时尚无字节码执行，也是设置事件回调的合适时机（`JDK17/src/hotspot/share/prims/jvmti.xml:572`）。本工程在安装函数中检查 JVMTI 阶段：若尚未进入 `LIVE`，就把类恢复配置延后到 `VM_INIT` 回调（`tools/jvmti-lab/jvmtikiller_native.cpp:7351`）；对应回调会补充配置、安装 JNI 注册包装并启动依赖运行中虚拟机的工作线程（`tools/jvmti-lab/jvmtikiller_native.cpp:2506`）。

第三个入口是 JNI 方法 `Java_wakaba_hiiro_jvmtikiller_jni_NativeBridge_install0`。它接收两个日志开关和一个自恢复延迟参数，转换为 C++ 布尔值后调用 `install_jvmti`，并把返回的环境指针作为 `jlong` 交给调用方（`tools/jvmti-lab/jvmtikiller_native.cpp:7502`）。该入口适用于 DLL 先由 JNI 加载、之后再启用 Native 功能的顺序。

`install_jvmti` 使用互斥锁保证重复调用只安装一次；已经安装时直接返回现有 `jvmtiEnv*`（`tools/jvmti-lab/jvmtikiller_native.cpp:7308`）。核心步骤为：通过 `JavaVM::GetEnv` 请求 `JVMTI_VERSION_1_2`，校验环境和函数表；查询阶段与能力；保存原函数指针，修改 JVMTI 表槽位，并为若干关键函数添加入口补丁；最后保存环境、准备字节码缓存、启动后台服务并置上 `g_installed`（`tools/jvmti-lab/jvmtikiller_native.cpp:7329`、`tools/jvmti-lab/jvmtikiller_native.cpp:7377`、`tools/jvmti-lab/jvmtikiller_native.cpp:7421`）。

`JavaVM::GetEnv` 是 JNI 与 JVMTI 共用的入口。HotSpot 的 `jni_GetEnv` 根据请求版本选择接口（`JDK17/src/hotspot/share/prims/jni.cpp:3973`），JVMTI 请求再由 `JvmtiExport::get_jvmti_interface` 校验版本；在 `ONLOAD` 或 `LIVE` 阶段创建并返回 JVMTI 环境（`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:356`）。本工程在安装完成后还包装了 `GetEnv` 表项，用于记录后续接口获取行为（`tools/jvmti-lab/jvmtikiller_native.cpp:3827`）。

### Native 整体模块划分

理解后续章节时，可以沿四条主线阅读主体文件：

- **基础设施**：全局状态、日志输出、字符串转换和模块路径识别，为各子系统提供统一上下文。
- **JVMTI 接口层**：由 `jvmti_wrappers.inc` 的通用转发包装和主体中的专用回调共同组成，覆盖函数表替换、入口补丁、事件回调、类重定义与重转换，以及环境生命周期管理。
- **类文件处理层**：类字节缓存提供输入，`classfile_access.cpp` 负责解析和改写，主体中的回调和恢复流程负责组织这些变换的调用时机与基线管理。
- **Windows 运行层**：围绕本机模块导出与导入、图形函数、窗口和后台线程展开，并包含用于维持接口状态的定时维护逻辑。

这四层通过 `g_vm`、`g_env` 和 `g_table` 连接：入口获得虚拟机句柄，安装函数取得接口环境，其余模块再基于同一份接口状态工作。

## JVMTI 环境、事件与函数表包装

### env、functions、capabilities 与 phase

JVMTI 环境可以理解为一个独立的能力与状态容器。C 接口中的 `jvmtiEnv` 主要暴露 `functions` 指针；HotSpot 内部则由 `JvmtiEnvBase` 保存版本、环境局部存储、事件回调、当前能力、禁止能力和可重转换标记等字段。每次 `GetEnv` 都创建一个新内部对象，并返回其外部 `jvmtiEnv` 视图，因此多个调用方可以拥有不同回调与能力组合（`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:406`、`JDK17/src/hotspot/share/prims/jvmtiEnvBase.hpp:93`）。

`functions` 是按函数顺序排列的 C 函数指针表，调用方通过固定 slot 取得函数地址。`jvmtiCapabilities` 决定某个环境能启用哪些事件或执行哪些操作：`GetCapabilities` 返回当前能力，`GetPotentialCapabilities` 给出本环境可申请的范围，`AddCapabilities` 将允许的能力并入当前集合。HotSpot 在启用事件时也会核对对应能力（`JDK17/src/hotspot/share/prims/jvmtiEnv.cpp:534`、`JDK17/src/hotspot/share/prims/jvmtiEnv.cpp:599`）。

`phase` 描述 VM 所处的 JVMTI 生命周期阶段。它由 HotSpot 全局保存和推进，但环境版本及早期能力会影响个别环境看到的阶段。安装时读取 phase，是为了决定立即执行初始化，还是把工作留给 VMInit（`JDK17/src/hotspot/share/prims/jvmtiEnvBase.cpp:128`）。

### install_jvmti 的获取与准备流程

`install_jvmti` 在互斥锁内完成一次性安装，主要步骤如下：

1. 使用 `JNI_OnLoad` 已保存的 `JavaVM`，请求 `JVMTI_VERSION_1_2`，得到 `g_env` 和 `g_table`。
2. 直接调用原始表项读取 phase、当前能力与潜在能力；若已处于 LIVE，就立即准备本地初始化，否则延迟到 VMInit。
3. 遍历 `jvmti_wrap_infos`，先保存每个 slot 的原始地址，再整体调整函数表页的保护属性。
4. 通过原子指针交换把 slot 替换为包装函数，恢复页保护后，再安装函数入口跳转。
5. 注册 `JavaVM::GetEnv`、类字节缓存回调及维护线程。

对应实现位于 `tools/jvmti-lab/jvmtikiller_native.cpp:7307`，保存和替换函数表分别位于 `tools/jvmti-lab/jvmtikiller_native.cpp:7361` 与 `tools/jvmti-lab/jvmtikiller_native.cpp:7384`。

### 两类调用包装方式

#### 函数表 slot 包装

`JvmtiWrapInfo` 记录四项数据：slot 偏移、函数名、包装函数地址、原始函数指针的保存位置（`tools/jvmti-lab/jvmtikiller_native.cpp:288`）。`jvmti_wrappers.inc` 由生成器根据 `jvmti.h` 产生，普通包装函数先记录调用信息，再转发到保存的原始函数，最后记录返回值；少数函数直接映射到专用包装器，例如 `RedefineClasses`、`GetCapabilities` 和 `RetransformClasses`（`tools/jvmti-lab/jvmti_wrappers.inc:1822`）。

安装阶段先完成整个表的原始地址快照，再逐个交换 slot，避免后续包装读取到已经替换过的地址。这种方式覆盖共享 `jvmti_Interface` 上的调用，不修改函数机器码。`exchange_slot` 使用 `InterlockedExchangePointer` 完成单指针替换（`tools/jvmti-lab/jvmtikiller_native.cpp:6090`）。

#### 函数入口跳转

另一条路径直接修改原始函数入口。`patch_entry_with_trampoline` 识别入口处长度约为 5 至 16 字节的指令，将原始指令复制到附近可执行内存，修正其中的 RIP 相对位移，再追加一条跳回原函数后续地址的指令，这段副本就是 trampoline（`tools/jvmti-lab/jvmtikiller_native.cpp:3216`）。

原入口随后写入五字节 `E9` 相对跳转，目标为包装函数；若距离超出 rel32 范围，则先分配包含绝对地址跳转的中继代码。原函数地址变量被更新为 trampoline，因此包装器仍可调用原始逻辑。入口预期字节保存在 `EntryHookState` 中，供维护线程核对和恢复（`tools/jvmti-lab/jvmtikiller_native.cpp:81`、`tools/jvmti-lab/jvmtikiller_native.cpp:3353`）。

两种方式形成互补：slot 包装处理共享函数表调用，入口跳转还能覆盖直接持有原始函数地址的调用。安装顺序是先替换 slot，再包装原始入口；入口安装失败时，表包装仍然有效（`tools/jvmti-lab/jvmtikiller_native.cpp:7396`）。

### 事件注册与回调组织

#### 注册过程

`setup_class_byte_cache` 构造一个整体清零的 `jvmtiEventCallbacks`，一次注册 `ClassFileLoadHook`、`ClassPrepare`、`Breakpoint`、`VMInit` 和 `NativeMethodBind`，随后分别启用这些事件。需要能力的断点、本地变量、提前返回和本地方法绑定能力，通过原始 `AddCapabilities` 添加；VMInit 只在当前不是 LIVE 时启用（`tools/jvmti-lab/jvmtikiller_native.cpp:3020`）。

在 HotSpot 中，回调设置和事件启用是两个独立步骤：`SetEventCallbacks` 按传入大小复制回调结构，并清除未覆盖的旧槽；`SetEventNotificationMode` 更新环境或线程的事件开关，再重算全局事件位（`JDK17/src/hotspot/share/prims/jvmtiEnvBase.cpp:480`、`JDK17/src/hotspot/share/prims/jvmtiEventController.cpp:712`）。

#### 回调包装与分发

`hooked_set_callbacks` 先判断结构大小是否覆盖 `ClassFileLoadHook`，复制调用方回调，并在 `g_class_hooks` 中按 `jvmtiEnv*` 保存原始类加载回调。根据配置，它可以把该槽换成丢弃回调、日志转发回调，或保持原样；原始 `SetEventCallbacks` 返回错误时，会回滚保存的回调记录（`tools/jvmti-lab/jvmtikiller_native.cpp:3622`）。`hooked_set_event_mode` 只放行 ClassFileLoadHook 与 VMInit 的启用请求，其余启用请求直接返回成功（`tools/jvmti-lab/jvmtikiller_native.cpp:3758`）。

HotSpot 的事件分发仍按环境遍历：VMInit 检查环境开关并调用对应回调；Breakpoint 则遍历当前线程的环境状态，把 `jmethodID` 和位置传给回调（`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:707`、`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:1182`）。Native 侧的 `eventbus_register_breakpoint` 按方法集合和特定 `jmethodID` 分派到不同处理函数（`tools/jvmti-lab/jvmtikiller_native.cpp:1103`）。

### 类字节缓存与类重定义调用链

#### ClassFileLoadHook 与缓存

`cache_class_file_load_hook` 首先把输出长度和指针清零，以类名或内部类名建立键。没有发生字节替换时，它把输入字节复制到 `g_class_bytes`；需要输出替换字节时，使用 JVMTI 的原始 `Allocate` 分配内存，并把最终字节同时写入缓存（`tools/jvmti-lab/jvmtikiller_native.cpp:2525`）。缓存由独立互斥锁保护，`lookup_class_bytes` 返回字节副本（`tools/jvmti-lab/jvmtikiller_native.cpp:2778`）。

HotSpot 会依次把当前字节交给各环境回调：前一个回调返回的替换数据成为后一个回调的输入；对于可重转换环境，若首次发生修改，还会保存修改前的类文件，供后续重转换使用（`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:940`、`JDK17/src/hotspot/share/prims/jvmtiExport.cpp:983`）。

#### Native 侧调用链

`hooked_retransform` 对每个目标类先查本地缓存，未命中时通过类资源读取字节，然后调用 `emulate_class_file_hook` 手动触发已保存的回调；`hooked_redefine` 则使用调用方提供的类定义字节执行同样的回调模拟。两者都不调用原始 VM 操作，而是直接返回 `JVMTI_ERROR_NONE`（`tools/jvmti-lab/jvmtikiller_native.cpp:3384`、`tools/jvmti-lab/jvmtikiller_native.cpp:3416`）。模拟函数会补齐当前线程的 JNIEnv、类加载器和类名，并在结束后释放回调产生的替换数据（`tools/jvmti-lab/jvmtikiller_native.cpp:2857`）。

原始 HotSpot 调用链则不同：`RetransformClasses` 为每个类取得缓存字节；没有缓存时，使用 `JvmtiClassFileReconstituter` 从 VM 元数据重建类文件，再构造 `VM_RedefineClasses` 操作。`RedefineClasses` 直接采用调用方字节创建同一类 VM 操作（`JDK17/src/hotspot/share/prims/jvmtiEnv.cpp:392`、`JDK17/src/hotspot/share/prims/jvmtiEnv.cpp:463`）。

VM 操作先解析新类、校验并合并常量池，再在安全点替换类元数据、清理依赖的编译代码并调整引用（`JDK17/src/hotspot/share/prims/jvmtiRedefineClasses.cpp:237`、`JDK17/src/hotspot/share/prims/jvmtiRedefineClasses.cpp:1342`）。重建器按 ClassFile 格式写出常量池、字段、方法和属性，并把 VM 内部字节码及常量池缓存索引还原为类文件表示（`JDK17/src/hotspot/share/prims/jvmtiClassFileReconstituter.cpp:866`、`JDK17/src/hotspot/share/prims/jvmtiClassFileReconstituter.cpp:961`）。

### private env 与维护线程

这里的 private env 是代码对“函数表指针不同于 `g_table`”的环境的称呼。`classify_private_env` 在首次专门包装调用中记录该指针，并把其 `functions` 指回共享包装表，使后续调用统一进入包装层；`DisposeEnvironment` 会清除相关记录（`tools/jvmti-lab/jvmtikiller_native.cpp:3452`、`tools/jvmti-lab/jvmtikiller_native.cpp:3791`）。对 private env，回调设置仅保留 ClassFileLoadHook，事件生成请求返回成功，避免其进入通用事件处理路径。

`hooked_get_env` 根据版本号中的接口类型位区分 JVMTI 与 JNI 请求，记录调用方和返回环境，但始终转发给原始 `GetEnv`，不在获取阶段直接改写环境（`tools/jvmti-lab/jvmtikiller_native.cpp:3827`）。其安装点是 `JavaVM` 函数表中的 `GetEnv` slot（`tools/jvmti-lab/jvmtikiller_native.cpp:6096`）。

`self_heal_worker` 是独立维护线程：经过配置延迟后，每 50 ms 调用一次 `self_heal_once`。后者核对全部 JVMTI 包装 slot、VM 函数表指针及其 GetEnv、环境函数表指针、入口跳转字节和隐藏类分支补丁；发现偏差时按保存的预期值恢复，并使用 SEH 包裹整个检查过程。短时间内频繁恢复会进入暂停窗口，避免持续争用（`tools/jvmti-lab/jvmtikiller_native.cpp:6285`、`tools/jvmti-lab/jvmtikiller_native.cpp:7270`）。整体职责是维持已安装包装、事件回调和相关入口在整个运行期的一致状态。

## Class 文件解析与字节码改写流水线

Native 部分在 `tools/jvmti-lab/classfile_access.cpp` 中实现了一个面向 JVMTI 类加载事件的轻量 Class 文件读写器。它不建立完整的编译器 IR，而是保留常量池、成员、属性边界和指令偏移，再围绕这些位置完成访问标志合并、指令替换或方法体重建。

### Reader 与 ParsedClass：先定位，再改写

`Reader` 持有原始字节 vector 的只读引用和一个游标，提供大端序的 `u1`、`u2`、`u4` 以及带剩余长度检查的 `skip`。所有读取都以 `data_.size()` 为上界，因此越界读取会转化为解析失败，而不是继续向后扫描（`tools/jvmti-lab/classfile_access.cpp:42-101`）。

`ParsedClass` 保存四类信息（`tools/jvmti-lab/classfile_access.cpp:33-40`）：

- `constant_pool`：按常量池索引排列的条目，保留 tag、UTF-8 文本以及成员引用所需的二级索引。
- `class_access` 与 `class_access_offset`：本类访问标志及其在原始字节中的位置。
- `fields`、`methods`：每项保存访问标志、`name:descriptor` 键和 `access_offset`。
- `inner_classes`：内部类的类名、访问标志及其偏移。

常量池解析从 `cp_count` 开始逐项读取。UTF-8 条目按长度复制；`Integer`、`Float`、`Dynamic`、`InvokeDynamic` 跳过四字节；`Long`、`Double` 占两个常量池槽，因此循环额外递增索引；`Class`、`String`、`MethodType`、`Module`、`Package` 读取一个名称索引；`Fieldref`、`Methodref`、`InterfaceMethodref` 读取类索引和 NameAndType 索引（`tools/jvmti-lab/classfile_access.cpp:119-190`）。这些 tag 与 JDK 定义一致，可对照 `JDK17/src/java.base/share/native/include/classfile_constants.h.template:96-107`。

类级解析按 Class 文件顺序校验 `0xCAFEBABE`、版本号、常量池、访问标志、`this_class`、`super_class`、接口表、字段表和方法表。字段与方法共用 `parse_members`：读取访问标志、名称、描述符和属性数量，以 `name + ":" + descriptor` 生成匹配键，再逐项跳过属性头和属性体（`tools/jvmti-lab/classfile_access.cpp:193-223`、`tools/jvmti-lab/classfile_access.cpp:266-296`）。类属性阶段只深入解析 `InnerClasses`，记录每项访问标志的位置，其他属性整体跳过（`tools/jvmti-lab/classfile_access.cpp:225-264`）。这种设计的重点是“原字节可回写”，而不是完整展开所有属性结构。

### Code、描述符与指令边界

`parse_method_codes` 对同一个类做第二遍扫描。它跳过字段，遍历方法属性，只把名为 `Code` 的属性展开为 `MethodCode{name, descriptor, offset, length}`。其中 `offset` 指向 `max_stack`、`max_locals`、`code_length` 之后的首个字节，即 `Code` 信息起始位置加 8；`length` 是真正的字节码长度（`tools/jvmti-lab/classfile_access.cpp:307-390`）。

描述符决定调用点需要清理的操作数。`argument_slots` 和 `parse_argument_widths` 都从 `(` 扫描到 `)`：引用类型和数组占一个槽，`long`、`double` 占两个槽，其余基本类型占一个槽。`method_return_type` 将对象和数组返回统一视为引用类型。`append_pop_sequence` 按“参数逆序、接收者最后”的顺序构造栈操作，并尽量把相邻两个单槽值合并成 `pop2`（`tools/jvmti-lab/classfile_access.cpp:415-457`、`tools/jvmti-lab/classfile_access.cpp:974-1050`）。

指令长度由 `instruction_length` 独立计算：普通固定长度指令按操作数分组；`wide` 根据后续操作数返回 4 或 6 字节；`tableswitch`、`lookupswitch` 先相对于当前 `Code` 起点补齐到四字节边界，再读取分支表长度（`tools/jvmti-lab/classfile_access.cpp:480-573`）。这对应 HotSpot 的变长指令处理思路，参见 `JDK17/src/hotspot/share/interpreter/bytecodes.cpp:90-121`。

常量池引用沿两层结构解析：`Methodref`/`InterfaceMethodref` 或 `Fieldref` 先取 `NameAndType`，再分别取 owner、name、descriptor（`tools/jvmti-lab/classfile_access.cpp:392-413`、`tools/jvmti-lab/classfile_access.cpp:858-878`）。因此扫描 `invoke*` 或字段指令时，可以直接比较目标类、方法名和签名，而不依赖字符串在 Class 文件中的出现顺序。

### 两类字节码改写策略

#### 访问标志合并

`merge_class_access_flags` 同时解析 baseline 和 incoming，以 incoming 的 `name:descriptor` 建立字段、方法和内部类标志表，再以 baseline 的字节为输出副本（`tools/jvmti-lab/classfile_access.cpp:583-625`）。随后：

- 本类访问标志直接采用 incoming；
- baseline 中同名字段、同签名方法的访问标志替换为 incoming 的值；
- 同名内部类的 `InnerClasses` 条目同样更新。

它不是按位 OR，也不会重排成员或替换 baseline 的方法体；incoming 中新增的成员不会被并入 baseline。解析任一输入失败时，调用方退回直接使用 baseline。

#### 定长指令替换

`neutralize_java_render_calls` 扫描三字节 `invokestatic`，解析目标后，用 `pop`/`pop2` 序列替换调用本身，剩余位置填 `0x00`（`tools/jvmti-lab/classfile_access.cpp:628-690`）。`neutralize_java_player_control_methods` 采用相同框架处理字段访问和方法调用：先清除参数及接收者，再按返回类型压入默认值；没有返回值时只清理栈（`tools/jvmti-lab/classfile_access.cpp:1092-1193`、`tools/jvmti-lab/classfile_access.cpp:1026-1072`）。

这类改写保持指令起始偏移和后续控制流位置不变。替换序列若超过原指令长度，就跳过该调用点。栈映射中的位置无需移动，但替换必须维持原调用点的操作数栈净效果。

#### 重建 Code 属性

GUI 方法和 Forge 伤害事件处理方法复用 `neutralize_void_methods`（`tools/jvmti-lab/classfile_access.cpp:695-856`）。它按 Class 结构重新拼接输出，只替换匹配方法的 `Code`：保留 `max_stack`、`max_locals`，将 `code_length` 设为 1，指令改为 `return`（`0xb1`），异常表长度和 Code 嵌套属性数量都设为 0。原 `Code` 中的 `StackMapTable`、行号表等随旧属性体一起被丢弃，因此不存在旧分支帧继续引用新方法体的问题。

`neutralize_java_player_health_overrides` 是另一种结构修改：它识别指定玩家类的若干健康相关覆写方法，直接从方法表删除这些方法，并把 `methods_count` 改为保留数量（`tools/jvmti-lab/classfile_access.cpp:1231-1366`）。

`neutralize_java_screen_narration_guard` 则完整重建 `Screen.m_169419_()Z` 的 Code。新方法读取 `minecraft` 字段，为空时返回 `false`，否则查询叙述器状态；同时生成一条 `StackMapTable`，在字节码偏移 9 放置 `same_frame_extended` 帧（`tools/jvmti-lab/classfile_access.cpp:1368-1549`）。帧类型 251 的布局可见 `JDK17/src/hotspot/share/classfile/stackMapTableFormat.hpp:273-289`。JDK 的 `Code` 属性布局及栈映射属性写回方式可参见 `JDK17/src/hotspot/share/prims/jvmtiClassFileReconstituter.cpp:127-181`。

### 原始字节缓存与 baseline 还原

Native 维护两张相互独立的缓存：`g_baseline_bytes` 保存 jar 中的基准类字节，`g_class_bytes` 保存最近一次交给虚拟机的输出字节；两者分别由 `g_restore_mutex` 和 `g_class_bytes_mutex` 保护（`tools/jvmti-lab/jvmtikiller_native.cpp:46-60`）。

`configure_class_restore` 在 VMInit 阶段读取系统属性，确定全量或列表模式，并组合显式 jar 路径、classpath 和 `libraryDirectory` 查找结果来定位 SRG、Forge jar（`tools/jvmti-lab/jvmtikiller_native.cpp:2281-2416`）。校验时读取 `Minecraft.class` 哨兵，检查 Class 主版本、路径中的 Minecraft 版本与启动参数是否一致（`tools/jvmti-lab/jvmtikiller_native.cpp:2218-2259`）。jar 读取通过 JNI 调用标准库 `JarFile`，单项读取和全量枚举分别位于 `tools/jvmti-lab/jvmtikiller_native.cpp:1774-2000`。

全量模式先读 SRG，再读 Forge；Forge 条目覆盖同名 SRG 条目。列表模式只预加载指定类。最终基准字节写入 `g_baseline_bytes`，非空时启用还原流程（`tools/jvmti-lab/jvmtikiller_native.cpp:2443-2500`）。

### 从 ClassFileLoadHook 到输出字节

`setup_class_byte_cache` 注册 Native 自己的 `ClassFileLoadHook` 并开启事件（`tools/jvmti-lab/jvmtikiller_native.cpp:3020-3046`）。`cache_class_file_load_hook` 首先清空输出参数，然后以类内部名作为缓存键（`tools/jvmti-lab/jvmtikiller_native.cpp:2525-2543`）。其数据流分为两支：

1. **命中基准字节**：取出 baseline，复制 incoming，调用 `merge_class_access_flags`；合并失败则直接使用 baseline。若目标是 `Screen`，再应用叙述器空值保护。最后通过 JVMTI `Allocate` 分配输出缓冲区，设置 `new_length`、`new_data`，把同一份最终字节写入 `g_class_bytes` 并立即返回，不再执行后续普通改写（`tools/jvmti-lab/jvmtikiller_native.cpp:2544-2588`）。
2. **普通加载或列表未命中**：依次尝试健康覆写删除、渲染调用替换、GUI 方法体重建、玩家控制调用替换、伤害事件方法体重建。前一项可能更新 `incoming`；渲染、GUI、控制、事件改写任一项成功后立即输出，因此这四项在单次回调中是择优返回关系。健康或 Screen 改写单独生效时，也会在分支末尾输出。没有任何改写时，缓存 incoming 原字节（`tools/jvmti-lab/jvmtikiller_native.cpp:2591-2775`）。

`lookup_class_bytes` 只是加锁复制缓存（`tools/jvmti-lab/jvmtikiller_native.cpp:2778-2786`）。`emulate_class_file_hook` 先取得该类原先注册的回调，再以缓存或类资源字节主动调用该回调，最后释放回调产生的 `new_data`；它复用同一套缓存和改写逻辑，但不直接定义类（`tools/jvmti-lab/jvmtikiller_native.cpp:2857-2891`）。

当其他 JVMTI env 注册回调时，`hooked_set_callbacks` 会保存原回调并包装当前回调。抑制模式下包装为 `discard_class_file_hook`（`tools/jvmti-lab/jvmtikiller_native.cpp:3622-3693`）。后者先执行与缓存回调一致的 baseline 合并和 Screen 处理，再把得到的字节传给原回调，随后释放原回调的输出；私有 env 的原回调不参与此次转发（`tools/jvmti-lab/jvmtikiller_native.cpp:3532-3620`）。

完整链路可概括为：

`ClassFileLoadHook 输入字节` → `选择 baseline 或普通分支` → `解析常量池、成员和 Code` → `合并标志或改写方法体` → `缓存最终字节` → `JVMTI Allocate` → `new_length/new_data` → `虚拟机继续类加载`。

## Windows 运行时模块

Windows 运行时部分以 Win32/Win64 为平台，把指令补丁、PE 映像扫描、图形接口包装和后台线程组合成一套常驻运行时。全局状态集中保存入口记录、模块路径、图形函数原地址、窗口句柄与 JNI 桥接信息，日志统一写入模块所在目录，并记录进程、线程和时间（`tools/jvmti-lab/jvmtikiller_native.cpp:30-176`、`tools/jvmti-lab/jvmtikiller_native.cpp:178-245`）。

### 入口跳转与蹦床机制

#### `patch_entry` 的直接跳转

`patch_entry` 采用 x64 五字节近跳转 `E9`：位移量从目标地址之后五字节算起，因此目标函数与包装函数必须处于同一 32 位相对地址范围内。函数先保存目标处八字节原始内容和预期内容，再用 `VirtualProtect` 临时开放写权限；地址按八字节对齐时使用 `InterlockedExchange64` 写入，否则复制跳转指令，随后刷新指令缓存并恢复页保护。成功后把名称、目标和预期字节登记到 `EntryHookState`，供后续核对与恢复使用。这种方式只改写入跳转，不保存被覆盖指令，不能独立承担需要继续调用原函数的包装；当前文件中的实际入口包装使用下面的蹦床方案（`tools/jvmti-lab/jvmtikiller_native.cpp:81-88`、`tools/jvmti-lab/jvmtikiller_native.cpp:3082-3137`）。

#### `patch_entry_with_trampoline` 的完整调用链

蹦床方案先识别函数开头至少五字节的受支持指令，覆盖寄存器保存、栈调整、条件跳转和若干 RIP 相对访问形式。接着在目标附近分配 32 字节可执行内存，复制这段函数序言，并按新旧地址差修正其中的 RIP 相对位移。复制区末尾放置一条间接绝对跳转，回到 `目标地址 + 函数序言长度`，从而保留原函数的执行语义（`tools/jvmti-lab/jvmtikiller_native.cpp:3140-3214`、`tools/jvmti-lab/jvmtikiller_native.cpp:3278-3351`）。

目标入口随后被改为五字节 `E9`，调用先进入包装函数；包装函数需要原行为时调用返回的蹦床地址。若包装函数距离过远，代码会在目标附近放置 `mov rax, imm64; jmp rax` 中继，再由近跳转进入中继。写页、对齐交换、指令缓存刷新和 `EntryHookState` 登记与直接跳转一致，返回的蹦床地址则被保存为对应的 `original_*` 函数指针（`tools/jvmti-lab/jvmtikiller_native.cpp:3216-3276`、`tools/jvmti-lab/jvmtikiller_native.cpp:3353-3381`）。

### 模块枚举与 API 地址包装

#### 模块发现和 PE 表扫描

模块枚举通过 `CreateToolhelp32Snapshot` 获取当前进程的模块快照，再用 `Module32FirstW/Module32NextW` 遍历。扫描会排除运行时自身、Windows 系统目录、JDK 模块，以及 GLFW、LWJGL 等平台文件名和带有 JNI 导出命名空间的模块；候选模块依据导入表中的图形、线程等接口数量决定是否登记（`tools/jvmti-lab/jvmtikiller_native.cpp:4442-4515`、`tools/jvmti-lab/jvmtikiller_native.cpp:4594-4680`）。

登记后的模块有两类 PE 处理。导出表扫描读取 `IMAGE_EXPORT_DIRECTORY` 的函数地址数组，保留 `JNI_OnLoad`、`Agent_OnLoad` 等生命周期入口，跳过转发项和非可执行节，再把其余实际代码导出项改为指向共享零值桩的模块中继。导入表扫描用 `OriginalFirstThunk` 读取符号名，用 `FirstThunk` 定位运行时地址槽，在临时开放写权限后替换槽值，并记录原期望值以便重复扫描时恢复包装（`tools/jvmti-lab/jvmtikiller_native.cpp:3964-4007`、`tools/jvmti-lab/jvmtikiller_native.cpp:4016-4157`、`tools/jvmti-lab/jvmtikiller_native.cpp:4205-4307`）。

#### 地址解析与动态加载

API 包装分为三层：

- `GetProcAddress` 先调用保存的原解析函数；若调用方属于已登记模块，则按符号名返回对应包装函数或零值、成功值、失败值桩。返回的 OpenGL 函数还会触发绘制入口包装（`tools/jvmti-lab/jvmtikiller_native.cpp:4767-4863`）。
- `LoadLibraryA/W` 保持原加载流程，成功后记录父模块与子模块关系，并把子模块加入后续扫描集合（`tools/jvmti-lab/jvmtikiller_native.cpp:4865-4891`）。
- `wglGetProcAddress` 保存并调用自己的原函数，复用相同的符号包装逻辑，使通过 WGL 动态取得的地址也进入统一处理流程（`tools/jvmti-lab/jvmtikiller_native.cpp:4893-4929`）。

`CreateThread` 包装则检查调用方和线程起始地址的模块归属，两者均属于登记模块时改为立即返回的辅助线程；其他调用原样转交（`tools/jvmti-lab/jvmtikiller_native.cpp:4931-4951`）。

### OpenGL、WGL 与 GLFW 图形呈现

呈现入口包装覆盖 `SwapBuffers`、`wglSwapLayerBuffers` 和 `glfwSwapBuffers`。三个入口都先记录调用来源；普通路径继续执行原呈现函数，登记模块的调用则分别返回成功或直接结束。GLFW 路径还会保存窗口指针，并通过 `glfwGetWin32Window` 取得 HWND，在交换缓冲区后触发死亡界面更新（`tools/jvmti-lab/jvmtikiller_native.cpp:5519-5575`）。

绘制入口覆盖 `glClear`、`glClearColor`、`glBindFramebuffer`、`glViewport`、`glScissor`，以及普通和实例化的 `glDrawArrays/glDrawElements`。它们使用同一套“判断调用模块、限频记录、再调用蹦床”的结构：登记模块的绘制调用被跳过，其余调用保留原参数转发。`wglGetProcAddress/GetProcAddress` 返回匹配地址时也会安装这些包装（`tools/jvmti-lab/jvmtikiller_native.cpp:5577-5663`、`tools/jvmti-lab/jvmtikiller_native.cpp:5665-5745`）。

图形采样采用共享预算控制：总计最多处理 48 次事件，同一模块与 API 组合最多记录四次。采样时结合 `CaptureStackBackTrace` 的原生模块偏移和 JVMTI 当前线程栈，因此既能定位系统库，也能关联当时的 Java 调用帧，而不会在每帧重复写入完整日志（`tools/jvmti-lab/jvmtikiller_native.cpp:1611-1672`、`tools/jvmti-lab/jvmtikiller_native.cpp:4387-4440`）。

### Native 死亡界面的窗口、绘制与输入

死亡界面是独立的 Layered 顶层窗口，样式包含 `WS_EX_TOPMOST`、`WS_EX_TOOLWINDOW` 和 `WS_EX_NOACTIVATE`。创建或更新时，它以游戏客户区为基准转换屏幕坐标、设置尺寸并保持置顶；透明度在 320 毫秒内以三次缓动升到约 242，稳定后约每 33 毫秒重绘一次（`tools/jvmti-lab/jvmtikiller_native.cpp:5440-5495`）。

绘制使用 32 位 DIB 作为内存画布。代码逐像素生成暗色渐变、径向光晕和边缘暗角，再通过 GDI 添加漂浮微粒、卡片阴影、分隔线、字体和按钮，最后用 `BitBlt` 一次性提交到窗口，减少闪烁。按钮具有主次、悬停、按下和禁用状态，出现后的第一秒不可操作（`tools/jvmti-lab/jvmtikiller_native.cpp:5106-5187`、`tools/jvmti-lab/jvmtikiller_native.cpp:5189-5360`）。

窗口过程拦截 `WM_ERASEBKGND` 和 `WM_PAINT`，自行完成背景与内容绘制。鼠标移动用于计算悬停区域并切换光标；按下时记录按钮并捕获鼠标，只有松开位置与按下按钮一致且已过一秒才执行动作。两个动作分别关闭界面并通过 JNI 调用对应的静态方法；`WM_MOUSELEAVE` 清除状态，`WM_CLOSE` 被忽略。界面更新时还会解除光标裁剪与鼠标捕获，并通过 GLFW 输入模式恢复光标（`tools/jvmti-lab/jvmtikiller_native.cpp:5059-5074`、`tools/jvmti-lab/jvmtikiller_native.cpp:5363-5438`）。

### 辅助线程的启动与协作

#### 标题监控

`window_title_worker` 先以 daemon 方式附加到 JVM，每 50 毫秒执行一次更新。初始化阶段通过 JVMTI 查找已加载类并缓存所需的类、方法和字段引用，避免每轮重复解析；窗口就绪后取得原生句柄，安装窗口子类。子类在收到 `WM_SETTEXT` 时用缓存标题替换参数，再调用原窗口过程，使后续标题设置保持统一。没有 HWND 时改为设置控制台标题（`tools/jvmti-lab/jvmtikiller_native.cpp:6559-6712`、`tools/jvmti-lab/jvmtikiller_native.cpp:7013-7055`、`tools/jvmti-lab/jvmtikiller_native.cpp:7103-7255`）。

#### 栈采样监控

`stack_profile_worker` 同样先附加 JVM，每五秒采样一次，最多十二次或持续两分钟。每轮确认 JVMTI 处于 LIVE 阶段，按名称查找 `Render thread`，最多读取 32 个 Java 帧并记录类、方法、签名和行号。该线程只负责周期采样，图形包装则负责实时采样，两者通过共享计数和日志限频控制总量（`tools/jvmti-lab/jvmtikiller_native.cpp:1675-1702`、`tools/jvmti-lab/jvmtikiller_native.cpp:6431-6473`、`tools/jvmti-lab/jvmtikiller_native.cpp:7257-7268`）。

#### 模块维护与自恢复

`native_neutral_worker` 由发现候选模块时启动，循环重试图形包装、导出表和导入表处理；全局模块快照每五秒刷新一次，单模块登记后需等待 50 毫秒才进入处理（`tools/jvmti-lab/jvmtikiller_native.cpp:4319-4372`、`tools/jvmti-lab/jvmtikiller_native.cpp:4483-4515`）。

`self_heal_worker` 在安装完成后启动，按可配置延迟进入工作状态，生效时每 50 毫秒核对 JVMTI 函数表、`JavaVM.functions`、`GetEnv`、`jvmtiEnv.functions`、入口补丁字节和特定分支补丁；发现差异后以原子交换恢复，并刷新指令缓存。五秒窗口内出现至少二十次恢复时暂停三十秒，漂移日志也按一秒间隔限频。扫描和恢复使用结构化异常处理隔离单个线程内的访问异常（`tools/jvmti-lab/jvmtikiller_native.cpp:6285-6418`、`tools/jvmti-lab/jvmtikiller_native.cpp:7270-7305`）。

这些线程以 `g_installed` 作为共同运行条件，标题文本、图形安装状态和桥接表分别使用互斥锁保护；入口记录和计数使用原子操作维护。启动函数设置各自的已启动标志并关闭线程句柄，避免重复创建（`tools/jvmti-lab/jvmtikiller_native.cpp:7244-7268`、`tools/jvmti-lab/jvmtikiller_native.cpp:7297-7305`、`tools/jvmti-lab/jvmtikiller_native.cpp:7461-7470`）。

### JNI RegisterNatives 与 native bridge 包装

`install_jni_register_hook` 对 JNI 函数表中的 `RegisterNatives` 入口安装蹦床，并把原地址指向蹦床。包装函数按调用模块和类名分流：JDK 来源直接转发；JDK 平台类返回 `JNI_OK` 而不修改绑定；平台依赖类继续转发；其余类复制方法数组，逐项选择替代地址（`tools/jvmti-lab/jvmtikiller_native.cpp:5969-5989`、`tools/jvmti-lab/jvmtikiller_native.cpp:6057-6086`）。

通用 native bridge 通过类名是否为 `NativeBridge` 或以 `$NativeBridge` 结尾，以及方法名是否为 `ready` 或 `invoke` 来识别。`ready` 保留原绑定；`invoke` 则保存类的全局引用和原函数指针，再把方法地址换成 `hooked_native_bridge_invoke`。桥接包装遇到 `BindRender` 命令时返回布尔真值，其他命令在互斥锁下按类查找原函数，并以相同的 JNI 参数转发（`tools/jvmti-lab/jvmtikiller_native.cpp:2893-2908`、`tools/jvmti-lab/jvmtikiller_native.cpp:2924-2952`、`tools/jvmti-lab/jvmtikiller_native.cpp:5992-6034`）。

普通 native 方法根据签名中的返回类型选择空操作、零值或空引用桩；名称包含 `install`、`initialize`、`bind`、`register`、`load` 时，数值和布尔返回使用非零成功值。无法识别的签名保留原地址。最后统一调用原 `RegisterNatives` 提交修改后的数组。与之配合的 `NativeMethodBind` 回调覆盖动态绑定路径，也保留平台类和桥接方法，并对其他方法应用相同的签名桩选择（`tools/jvmti-lab/jvmtikiller_native.cpp:5903-5966`、`tools/jvmti-lab/jvmtikiller_native.cpp:6036-6054`、`tools/jvmti-lab/jvmtikiller_native.cpp:2955-3007`）。
