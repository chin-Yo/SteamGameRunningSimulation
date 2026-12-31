# Steam 运行模拟器

Windows x64 桌面程序，使用 C++20、[gpui-kit-cpp](https://github.com/kjk/gpui-kit-cpp) 和仓库中的 Steamworks SDK。可以为多款已安装的游戏分别启动和停止模拟进程，无需加载游戏本体。

## 用 Visual Studio 打开

需要 Visual Studio 2022 的 C++ 桌面开发工具、Windows SDK 和 CMake 3.21 或更新版本。默认使用与本项目同级的 `gpui-kit-cpp` 源码目录。如果还没有这个目录，在项目根目录执行以下命令获取已验证的版本。

```powershell
git clone https://github.com/kjk/gpui-kit-cpp.git ../gpui-kit-cpp
git -C ../gpui-kit-cpp checkout 2240b9cee37a31378d02c0e95eddd34c4d6fdea0
```

在项目根目录打开 PowerShell，执行生成命令。

```powershell
.\build.cmd sln
```

打开 **`build\vs2022\SteamGameRunningSimulation.sln`**，选中 `Debug | x64` 或 `Release | x64`，按 F5 运行。主程序是默认启动项目，会自动构建子进程并复制 Steam DLL。

解决方案和项目文件由 CMake 生成。需要调整编译选项时修改 [CMakeLists.txt](CMakeLists.txt) 或 [cmake/gpui.cmake](cmake/gpui.cmake)。GPUI 直接编译为静态库，无需安装 Bun 或修改 GPUI 仓库。

## 命令行构建

`build.cmd` 会从 PATH 或 Visual Studio 安装目录寻找 CMake。直接双击脚本等同于运行 Release 构建。

| 命令 | 结果 |
| --- | --- |
| `.\build.cmd sln` | 生成或更新 VS 2022 x64 解决方案 |
| `.\build.cmd debug` | 编译 Debug 并运行核心测试及 GPUI 窗口测试 |
| `.\build.cmd release` | 编译 Release，运行核心测试，将可运行文件放入 `build\portable\` |

在可直接使用 CMake 的终端中，也可以使用预设。

```powershell
cmake --preset vs2022
cmake --build --preset release --parallel
ctest --preset release
cmake --install build/vs2022 --config Release --prefix build/portable
```

如果 GPUI 位于其他位置，在配置步骤传入源码根目录。

```powershell
cmake --preset vs2022 -DGPUI_KIT_DIR="D:/src/gpui-kit-cpp"
```

## 使用

1. 启动并登录 Steam，打开 `build\portable\SteamGameRunningSimulation.exe`。移动程序时，请一并保留同目录的 `SimulatedEntity.exe` 和 `steam_api64.dll`。
2. 在左侧按名称或 App ID 搜索。程序读取 Steam 各库的安装清单以及个人和公共桌面的 Steam 快捷方式，按 App ID 合并。图标和封面来自本机 Steam 缓存。
3. 选中游戏并点击“开始模拟”。只有子进程完成 Steam 初始化、核对 App ID 并确认游戏已安装后，界面才会显示“运行中”。遇到问题可查看下方运行日志。
4. 切换到“运行中”查看活动进程。可以单独停止或全部停止。

### 最小化到托盘

单击最小化按钮，主窗口会收进 Windows 系统托盘，模拟继续运行。若任务栏右下角没有显示图标，可展开隐藏的托盘图标。

- 鼠标悬停在托盘图标上，可查看正在模拟的游戏名称、图标、App ID、进程 ID 和本次时长。超过 5 款时，将鼠标移到卡片上滚动查看。
- 悬浮卡片显示所有已经启动成功的游戏，不受搜索条件影响。时长随运行进度更新。
- 单击托盘图标可还原主窗口。右键选择“退出模拟器”或直接关闭主窗口，会结束本窗口启动的所有模拟进程。

快捷键有 `Ctrl+F` 聚焦搜索框、`Esc` 清空搜索、`F5` 刷新游戏库。界面的“本次时长”是本地计时，Steam 是否记录游戏时长以客户端实际结果为准。

## 实现与测试

- `SteamGameRunningSimulation/main.cpp` 和 `view.cpp` 管理 GPUI 状态和窗口布局。
- `tray.cpp` 管理 Windows 托盘图标、右键菜单和 GPUI 悬浮窗口。
- `library.cpp` 读取本机 Steam 库、缓存和快捷方式。只有数字 App ID 会被传递给子进程。
- `sessions.cpp` 使用 Windows 事件跟踪启动和停止，并通过 Job Object 在主进程异常退出时回收子进程。
- `SimulatedEntity/SimulatedEntity.cpp` 在子进程内设置 `SteamAppId` 和 `SteamGameId`，无需共享或写入 `steam_appid.txt`。
- CTest 使用临时游戏库和独立的测试进程验证扫描、并发、错误处理与退出清理。Debug 另外使用 GPUI 自带驱动测试中文输入、筛选、日志及窗口退出。自动化测试不会用真实 Steam 账号启动模拟。

原作者 [chinYo](https://github.com/chinYo-zZ)。原项目 README 声明使用 [MIT 许可](https://opensource.org/licenses/MIT)。
