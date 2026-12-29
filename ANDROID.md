# PedalBoard 安卓移植说明

把 Windows 版 PedalBoard（JUCE 8.0.15 / C++17）移植到安卓的记录。原始仓库在
`repo/` 未改动、未 push；移植代码在 `android-port/`，JUCE 8.0.15 在 `JUCE/`。

## 构建路线

JUCE 8 的 CMake 不支持安卓（`JUCE/docs/CMake API.md` 明说），所以按 Projucer
安卓导出器的模板手工搭了 Gradle 工程：

- `android-port/android/` — Gradle 根工程（Gradle 8.13 / AGP 8.13.2，
  compileSdk/targetSdk 35，minSdk 24，NDK 28.1.13356709，CMake 3.22.1）
- `android-port/android/app/CMakeLists.txt` — native 构建：JUCE 模块 unity
  build + Oboe + 应用源码，产物 `libjuce_jni.so`
- `android-port/JuceLibraryCode/` — 手写 AppConfig.h、模块编译单元包装、
  由 `Resources/IRs/*.wav` 生成的 `PedalBoardIRData.h/.cpp`
  （符号与 `juce_add_binary_data` 生成的一致）
- 包名 `com.sen.pedalboard`，版本 1.1.0，横屏锁定，debug 签名

JUCE 许可证：本地构建使用，未替 Sen 注册/购买任何东西。正式发布前请按
JUCE 8 许可证（个人/独立开发者条款或 AGPLv3）确认自己的使用方式。

## 改了什么

音频拓扑（核心改动，`Source/Audio/AudioEngine.cpp`）：

- Windows 是双 manager（输入 ring + 监听）+ VB-CABLE 第三路，外加可选的
  Direct 双工模式。安卓直接采用 Direct 拓扑：单个 `AudioDeviceManager`
  打开一个 Oboe（AAudio，OpenSL 兜底）双工设备，吉他进、效果链、监听出
  在同一个回调里，延迟补偿/电平表/状态栏逻辑与 Windows Direct 模式一致。
- `initialiseAndroid()`：打开系统默认双工设备（插了 USB 声卡时通常就是它）；
  设置文件里记的设备对若在安卓上仍存在则恢复，否则回落默认设备——
  从 Windows 拷过来的设置文件不会让它启动失败。
- `setInputDevice/setOutputDevice` 在安卓上重开双工设备对，失败时恢复旧对。
- `setDirectMode()` 在安卓上是空操作（没有第二种模式可切）。
- 设备枚举改读 directManager（Oboe 的输入/输出设备名是分离的）。
- 设置文件改存应用数据目录（`userApplicationDataDirectory/PedalBoard`），
  不再写 exe 旁边。

砍掉/桩掉的 Windows 专属功能：

- **VB-CABLE 虚拟输出**：安卓没有虚拟声卡。`VBCableRouterAndroid.cpp` 是同
  接口的桩：永不打开设备，状态栏明说，UI 上的 TO CABLE / VIRTUAL OUT
  开关和 CABLE 电平表在安卓上隐藏。
- **VST3 Plugin Host**：安卓加载不了 VST3。效果从工厂和「添加效果」菜单
  中以 `#if ! JUCE_ANDROID` 排除；枚举值保留，旧设置文件里的链路/参数
  仍可解析（该槽位会被跳过）。其余 23 个效果全部保留（含 Custom Chain、
  Looper、Cabinet 箱体模拟、Pitch Shifter）。
- **WASAPI/ASIO/MME 枚举**：不存在，音频后端只编译 Oboe。

UI / 触摸适配：

- 横屏全屏，无标题栏（Manifest `userLandscape` + 全屏主题）。
- 启动先请求 `RECORD_AUDIO` 运行时权限，再建引擎和窗口；拒绝也会进 UI，
  失败原因写在状态栏问题行，之后在系统设置里授权后重开应用生效。
- 效果卡片列支持手指拖动滚动，滚动条加宽到 18px；旋钮本来就是
  mouseDown/mouseDrag 自绘实现，触摸拖动直接可用；卡片拖拽重排不变。
- 中文字体探测加上 Noto Sans CJK SC / Noto Sans SC / Roboto。
- 新增安卓文案已补进中文翻译表。

未改：全部 DSP 效果实现、效果链/重排/旁路、双语界面、设置文件格式、
MIDI 表情踏板（安卓 USB/BLE MIDI 由 JUCE 处理，未真机验证）。

## 安卓上怎么接吉他

1. **USB 声卡（推荐）**：吉他 → USB 音频接口（需支持 USB Audio Class，
   如 iRig HD/Pro 系列、Focusrite Scarlett、Zoom、Behringer UMC 等的
   class-compliant 模式）→ OTG 转接头/线 → 手机。插好再打开应用，
   默认设备一般会自动选到接口；没选对就点 Devices 手动选输入/输出。
   监听从接口的耳机口出，延迟最低，也避免手机扬声器啸叫。
2. **iRig 类 3.5mm 接口**：吉他 → iRig（耳机孔版）→ 手机耳机孔/转接头。
   能用，但底噪和延迟都比 USB 差，且很多新手机已无耳机孔。
3. **手机自带麦克风**：不接任何东西也能跑（对着原声弹/说话测试效果链），
   只是谈不上吉他音色，扬声器监听容易啸叫，先把 MONITOR 关小。

注意：输入增益在接口上调好（别削波），应用里 Input Trim 再微调；
第一次打开会弹麦克风权限，必须允许，否则没有输入。

## 延迟预期

安卓音频延迟强依赖机型：支持 AAudio 低延迟路径的机器（Pixel、三星旗舰等）
往返大约 10–25ms，普通机器 25–60ms，老机器/低端机可能更高。Oboe 会自动
选 AAudio 或 OpenSL。应用状态栏的 Direct 行显示驱动报告的往返延迟和
xruns，可以实测自己机器。缓冲（LATENCY 框）越小延迟越低，但太小会爆音；
USB 声卡通常比内置麦克风/扬声器路径更稳、更低。Windows 版实测的 12ms
在安卓上不要默认能达到。

## 在自己电脑上用 Android Studio 打开

1. 准备目录结构（CMakeLists 和 build.gradle 用相对路径找 JUCE）：
   ```
   pedalboard-android/
     JUCE/            <- git clone --branch 8.0.15 https://github.com/juce-framework/JUCE.git
     android-port/    <- 本移植
   ```
   JUCE 放别处也可以：构建时传 `-DJUCE_DIR=<JUCE路径>`（改
   `android/app/CMakeLists.txt` 的默认值或在 gradle 里加 arguments），
   但 `app/build.gradle` 里 JUCE 的 Java 源目录是相对路径，也要同步改。
2. Android Studio 打开 `android-port/android/`，等 Gradle 同步
   （会下载 AGP、NDK 28.1、CMake 3.22.1，JDK 用 Studio 自带的 17+）。
3. 手机开 USB 调试连上，Run `app`（debug）。或命令行：
   ```
   cd android-port/android
   ./gradlew assembleDebug
   ```
   APK 在 `app/build/outputs/apk/debug/app-debug.apk`。
4. 正式发布需要自己的签名 keystore 和 release 构建，并确认 JUCE 许可证。

## 已知问题 / 未验证

- 未做真机测试：音频设备选择、USB 声卡热插拔、延迟数字、触摸手感
  都需要在真机上验证。插拔 USB 接口后建议重开应用或用 Devices 重选。
- 顶栏是桌面版固定宽度布局（约 1080 逻辑像素），小屏手机横屏可能挤；
  隐藏了虚拟输出相关控件回收了一部分宽度，但没有做完整的响应式重排。
- Cabinet 自定义 IR 文件选择走 JUCE FileChooser（安卓 SAF），
  选到的文件路径在重启后能否恢复未验证；内置 3 个 IR 不受影响。
- MIDI 表情踏板、蓝牙 MIDI 未验证（未申请蓝牙权限）。
- 只打了 arm64-v8a + x86_64；32 位老设备需要往 abiFilters 加 armeabi-v7a。
- 后台/锁屏时音频行为未处理，演奏时请保持应用在前台。

## 本机构建结果（2026-12-24）

debug APK 已在这台机器上打出：
`PedalBoard-android-debug.apk`，约 26MB，包名 `com.sen.pedalboard`，
minSdk 24 / targetSdk 35，arm64-v8a + x86_64，debug 签名
（apksigner v2/v3 验证通过，aapt2 badging 正常，dex 含
JuceActivity/JuceApp，两个 ABI 的 libjuce_jni.so 均导出 JNI_OnLoad）。

构建方式说明：这台沙箱里 Java 程序不能直连 TCP，Gradle 连 daemon IPC
都起不来、更下载不了 AGP，所以 APK 是用 `android-port/build-apk.sh`
手动走 Gradle 等价步骤打的（CMake/Ninja + javac + aapt2 + d8 +
zipalign + apksigner，工具链为官方源的 Temurin JDK 17、Android SDK
35、NDK 28.1）。Gradle 工程本身完整（wrapper 已备好），在 Sen 自己
电脑或 Android Studio 里应可直接 `assembleDebug`，但这条路径未在本机
验证。无真机、无 KVM 模拟器，运行效果未验证。

## 2026-12-24 闪退修复（鸿蒙 4.2 实测反馈）

第一版 APK 在鸿蒙 4.2（安卓兼容层约 Android 12）上打开直接闪退、
没有弹麦克风权限。审计结论：APK 结构、dex（JUCE 的 Java 类多为
native 内嵌字节码，5KB dex 正常）、.so 的 DT_NEEDED（全是系统库，
libc++ 静态链接）、16KB 对齐均无问题。最可疑的两点已修复：

1. **Debug native 构建**：`CMAKE_BUILD_TYPE=Debug` 定义了 `DEBUG=1`，
   JUCE 的 `jassert` 在安卓上是 `__builtin_trap()`，启动路径上任何
   一条断言（权限 Fragment、音频设备、窗口）都是无 UI 直接崩。
   改为 Release（NDEBUG）构建，debug 签名不变。
2. **启动被权限回调卡死**：原代码等 `RuntimePermissions::request`
   回调才建引擎和窗口；鸿蒙上权限对话框没弹、回调不来，就会黑屏
   退出，看起来像闪退。现在已授权直接启动，未授权时回调与 2 秒
   兜底定时器谁先到谁建 UI，之后授权到达会 `restartAndroidAudio()`
   重开音频设备。

其他调整：targetSdk 35 → 31（贴合鸿蒙 4.2 的 Android 12 基础，
不需要 13/14/15 的行为变更）；清单加 `extractNativeLibs=true`、
`debuggable=true`、GLES 3.0 feature 声明；`JUCE_CONTENT_SHARING=0`；
versionCode 1 → 2。启动路径加了 logcat 面包屑（tag `PedalBoard`）：
`adb logcat -s PedalBoard` 可看启动走到哪一步。注意不要把
`juce_audio_devices/native/javaopt`（VirtualMidiServices）编进 dex，
它用了 Java 21 的 `List.getFirst()`，API 31 设备上不存在。

仍未真机验证：修复版需在鸿蒙手机上实测；若仍闪退，请抓 logcat
（电脑 `adb logcat -s PedalBoard AndroidRuntime DEBUG`，或手机上
用日志查看 App 过滤 PedalBoard）发回定位。

## 2026-12-24 诊断版（第二版仍闪退后）

第二版（versionCode 2）在鸿蒙 4.2 上仍打开直接闪退、系统弹
「PedalBoard屡次停止运行」、无权限框。不再盲猜修，改走诊断定位：

### 1. 最小 JUCE 诊断 APK

`PedalBoard-diag.apk`（包名 `com.sen.pedalboard.diag`，约 18MB，
minSdk 24 / targetSdk 31，arm64-v8a + x86_64，debug 签名）：同
JUCE 8.0.15、同手动构建流水线（`android-port/build-diag.sh`）、同
清单主题/横屏/硬件加速、同 Java Application 类，但只有 GUI 模块、
一个写着 "JUCE OK" 的窗口，不碰音频、不申请任何权限、不含
PedalBoard 代码。源码在 `android-port/diag/`。

- 它能打开 → JUCE 与构建方式在鸿蒙上没问题，崩在 PedalBoard
  自己的启动代码里。
- 它也闪退 → 问题在 JUCE / 构建方式 / 鸿蒙兼容层这一层。

### 2. 端侧崩溃日志（不用 adb）

本体与诊断版都写同一个日志文件（各自包名目录下）：

- 本体：`Android/data/com.sen.pedalboard/files/pedalboard-crash.log`
- 诊断版：`Android/data/com.sen.pedalboard.diag/files/pedalboard-crash.log`

用手机文件管理器就能找到（内部存储 → Android → data → 对应包名
→ files）。内容包括：

- Java 层（`PedalBoardApp`，替代 JUCE 的 JuceApp）：Application
  onCreate、设备/系统版本、调用 `initialiseJUCE`（触发
  `System.loadLibrary("juce_jni")`）前后各一行，未捕获 Java 异常的
  完整堆栈。也就是说 native 库加载失败也会留痕。
- Native 层（`Source/Common/CrashLog.cpp`）：启动每一步面包屑
  （initialise、权限检查、AudioEngine 构造、EffectFactory 构造、
  MainComponent 构造、applyAndStart、窗口建成等）逐行落盘 fsync；
  SIGSEGV/SIGABRT/SIGBUS/SIGILL/SIGFPE/SIGTRAP 信号处理器记录信号、
  fault address 与 backtrace PC 地址，然后照常让系统弹崩溃框。

日志跨启动追加（超过 256KB 轮转成 `.old`），每次启动有
`==== session start` 分隔行；崩溃后重开也不会覆盖上次的记录。
把整个文件发回来即可，最后一行就是崩之前走到的最后一步。

### 3. 本体第三版

`PedalBoard-android-debug.apk` 已重打为 versionCode 3（可覆盖
安装），带上上面的崩溃日志与更多启动面包屑，其余与第二版一致。

### Sen 的测试顺序

1. 先装 `PedalBoard-diag.apk` 打开：能看到 "JUCE OK" 窗口还是
   闪退？
2. 再装本体第三版打开（覆盖安装即可）：能进界面吗？权限框弹了吗？
3. 哪个崩了，就去文件管理器对应目录把 `pedalboard-crash.log`
   发回来（两个都崩就两个都发）。

### 代码复查结论（启动路径）

- 无全局静态对象调用 JUCE API：全局只有 `juce::String family`
  （空串）、`const juce::Colour` 静态成员、翻译表字符串字面量；
  DarkLookAndFeel 是函数内静态、首次调用在 initialise 里；
  EffectFactory 的 metadata/defaultChain 是函数内静态纯数据。
- AudioEngine 构造只分配缓冲 + 构造 23 个效果（Looper/CustomChain/
  PitchShifter 构造期不分配大内存，prepare 才分配）；Cabinet 构造
  不加载 IR（doPrepare 才建卷积并加载内置 IR）。
- 设置文件在应用数据目录，首次启动不存在时 loadFromFile 返回
  false 走默认链；字体探测只在选中文时跑，首次启动默认英文不跑。
- 一个小瑕疵：`listDeviceTypes/listDevicesOfType` 对
  `getAvailableDeviceTypes()` 的元素没做空指针检查（其他循环都
  做了），JUCE 正常不会返回空元素，列为低嫌疑，未改。
- 结论：静态复查没找到确凿的启动期 bug，靠诊断版 + 崩溃日志
  在真机上定位。仍未真机验证。

## 闪退根因确诊与修复（2026-12-24 夜，本体 v4 / 诊断版 v2）

Sen 在 HUAWEI DBR-W00（鸿蒙 4.2，Android 12 / SDK 31）上装本体
第三版与诊断版，两个都打开直接闪退。发回的端侧崩溃日志确诊：

```
java.lang.UnsatisfiedLinkError: No implementation found for
void com.rmsl.juce.JuceActivity.appOnResume()
    at com.rmsl.juce.JuceActivity.onResume(JuceActivity.java:102)
```

诊断版日志显示 `initialise()` 已完成、窗口已 visible，随后
onResume 崩；本体崩在请求 RECORD_AUDIO 权限后同一处。也就是说
native 库加载、JUCE 初始化、窗口创建都正常，崩在 Activity 恢复
生命周期的第一步，与鸿蒙无关，任何安卓设备都会崩。

根因：`JuceActivity.java` 无条件调用 native
`appOnResume()`/`appNewIntent()`，但 JUCE 只在定义了
`JUCE_PUSH_NOTIFICATIONS_ACTIVITY` 时才注册这两个 JNI 回调
（`juce_Windowing_android.cpp` 的
`JuceActivityNewIntentListener`）。Projucer 安卓导出总是定义
`JUCE_PUSH_NOTIFICATIONS=1` +
`JUCE_PUSH_NOTIFICATIONS_ACTIVITY="com/rmsl/juce/JuceActivity"`
（见 JUCE/extras 各示例 Builds/Android/app/CMakeLists.txt）；
我们手写的 CMake 漏了后者、还把前者设成了 0。

修复（本体与诊断版两个 CMakeLists 一致）：

- `JUCE_PUSH_NOTIFICATIONS=0` → `1`，新增
  `JUCE_PUSH_NOTIFICATIONS_ACTIVITY="com/rmsl/juce/JuceActivity"`。
  本应用不发推送，但宏必须开，原因见上。
- 对照 Projucer 示例逐个核对其他安卓 defines：
  `JUCE_ANDROID=1`、`JUCE_ANDROID_API_VERSION=24`、
  `JUCE_ANDROID_GL_ES_VERSION_3_0=1` 原本就有；
  `JUCE_APP_VERSION`/`JUCE_APP_VERSION_HEX`/
  `JUCE_PROJUCER_VERSION=0x8000f` 已补（模块代码不引用，纯对齐）；
  `JUCER_ANDROIDSTUDIO_<hash>` 是 Projucer 导出器实例 ID、无代码
  引用，不加。
- 定义宏后 `juce_Windowing_android.cpp` 会调用
  `juce::juce_handleNotificationIntent()`，其定义在
  juce_gui_extra 的推送实现里、声明也被
  `JUCE_MODULE_AVAILABLE_juce_gui_extra` 门控。我们不链接
  juce_gui_extra（不引入 Firebase/推送），所以新增
  `Source/Common/JuceAndroidStubs.h`（CMake `-include`
  force-include 补声明）+ `JuceAndroidStubs.cpp`（no-op 定义，
  返回 false，与无 PushNotifications 实例时 JUCE 行为一致）。
- 顺带审计 javaopt 其余无条件 native：`JuceSharingContentProvider`
  的三个 native 只在内容分享时调用且清单未声明该 provider；
  `Receiver.onBroadcastResultNative` 只在分享广播回调时调用；
  均不在启动路径，`JUCE_CONTENT_SHARING=0` 保持不变。

重打结果（覆盖原路径，debug 签名，arm64-v8a + x86_64，
minSdk 24 / targetSdk 31）：

- 本体 `PedalBoard-android-debug.apk`：versionCode **4**，
  versionName 1.1.0，约 26MB，
  SHA-256 `3b34c7282cb8d5672307da3adafe114121a4553625fbae46a309a8cf77322f40`
- 诊断版 `PedalBoard-diag.apk`：versionCode **2**，
  versionName 1.0，约 18MB，
  SHA-256 `e73651748c0c8728688af39dd331d9dc9feac0a4e8b907cdb57632baf54e8295`

验证：两个 APK 的两个 ABI 的 `libjuce_jni.so` 里 strings 均确认
含 `appOnResume`、`appNewIntent`、`com/rmsl/juce/JuceActivity`
注册字符串；apksigner v2/v3 验证通过；aapt2 badging 正常
（包名/versionCode/权限）。**仍未真机验证**（本机无 KVM/设备），
需 Sen 在鸿蒙手机上实测：先装诊断版看 "JUCE OK" 窗口，再覆盖
装本体 v4 看界面与权限框；若仍崩，把新的
`pedalboard-crash.log` 发回（日志跨启动追加，看最后一次
session）。
