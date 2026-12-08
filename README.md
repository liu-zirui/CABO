# CABO

Version 1.0

## 项目简介 / About

CABO 是我最喜欢的桌面游戏之一。我将这款桌游移植到了 Windows 平台，旨在实践本科计算机科学专业学习的操作系统、计算机网络等知识，同时学习使用 Win32 API 和 GDI 开发完整的 Windows 桌面应用程序。

CABO is one of my favorite tabletop games. This project brings the game to Windows, with the goal of applying concepts learned during my undergraduate Computer Science studies, particularly operating systems and computer networking, while learning to develop a complete Windows desktop application using the Win32 API and GDI.

## 游戏截图 / Screenshot

![CABO Multiplayer Gameplay](CABO_screenshot.png)

*多人联机对战，支持中英文界面及 180° 画面翻转。*

*Multiplayer gameplay with bilingual support and 180° interface rotation.*

## 功能特点 / Features

- **多人联机 / Multiplayer:** 支持通过 TCP 网络进行多人联机，包括不同设备之间以及同一台电脑上的多个游戏实例。  
  Supports TCP multiplayer across different devices and multiple game instances running on the same computer.

- **AI 对手 / AI Opponents:** 支持真人与 AI 混合对战，玩家掉线后由 AI 自动接管，继续参与游戏。  
  Supports games with both human and AI players. When a player disconnects, AI automatically takes over and continues playing.

- **独立服务器 / Dedicated Server:** 支持独立启动服务器，允许玩家加入并进行游戏。通过命令行运行 `CABO.exe server [Room Code]` 即可启动。  
  Supports standalone server operation, allowing players to connect and play. Launch the dedicated server using `CABO.exe server [Room Code]`.

- **双语界面 / Bilingual Interface:** 支持中文和英文，可独立切换。  
  Supports Chinese and English, with the ability to switch between languages independently.

- **180° 画面翻转 / 180° Screen Rotation:** 方便玩家面对面使用同一台电脑进行游戏。  
  Allows players sitting opposite each other to share the same computer for gameplay.

- **动态界面 / Responsive UI:** 界面支持窗口缩放。  
  The interface automatically adapts to window resizing.

## 技术栈 / Technologies

- C++20
- Win32 API
- GDI
- Winsock

## 项目结构 / Project Structure

### DebugConsole.h — 调试控制台 / Debug Console

一个轻量级、可复用的 Windows C++ 调试与日志工具，不依赖 CABO 的游戏逻辑，也可以集成到其他 Windows C++ 项目中。

A lightweight and reusable debugging and logging utility for Windows C++ development. It is independent of CABO's game logic and can be integrated into other Windows C++ projects.

**主要特点 / Features:**

- **简单接口 / Simple Interface:** 通过创建 `DebugConsole` 对象并调用 `Log()` 即可使用，无需手动管理线程或日志队列。  
  Simply create a `DebugConsole` object and call `Log()` to use it, without manually managing threads or message queues.

- **异步输出 / Asynchronous Logging:** 使用独立工作线程处理日志输出，避免主程序直接执行控制台和文件 IO。  
  Uses a dedicated worker thread to handle log output, keeping console and file I/O away from the main application thread.

- **线程安全 / Thread Safety:** 使用互斥锁和条件变量管理消息队列。  
  Uses mutexes and condition variables to manage the message queue safely across threads.

- **双重输出 / Dual Output:** 支持同时输出到 Windows 控制台和日志文件。  
  Supports simultaneous output to the Windows console and a log file.

- **自适应显示 / Adaptive Display:** 根据控制台窗口尺寸调整日志显示内容。  
  Adjusts log display according to the console window size.

- **快捷退出 / Quick Exit:** 按下 ESC 即可关闭调试控制台。  
  Press ESC to close the debug console.

- **调试与发布配置 / Debug & Release:** 根据编译配置自动启用或禁用调试功能。  
  Automatically enables or disables debugging functionality based on the build configuration.

**使用示例 / Usage:**

```cpp
DebugConsole console("debug.log");

console.Log("Round: ", round, " | Turn: ", turn);
console.Log("Player: ", username, " | Score: ", score);
```

只需一个头文件，即可在其他 Windows C++ 项目中复用。

A single header file with a simple interface, ready to be reused in other Windows C++ projects.

### Game.h — 游戏逻辑 / Game Logic

负责核心游戏逻辑，包括卡牌、玩家、游戏状态、回合管理、计分规则以及 AI 决策。

Contains the core game logic, including cards, players, game states, turn management, scoring rules, and AI decision-making.

### Server.h — 网络服务器 / Network Server

负责 TCP 网络通信、房间管理、玩家连接、游戏状态同步以及独立服务器运行。

Handles TCP communication, room management, player connections, game state synchronization, and dedicated server operation.

### Image.h — 图像管理 / Image Management

基于传统 Win32 GDI 实现图片加载、绘制和双缓冲，支持图片缩放及 180° 画面翻转。

Implements image loading, rendering, and double buffering using traditional Win32 GDI, with support for image scaling and 180° screen rotation.

### CABO.cpp — 主程序 / Main Application

负责 Windows 窗口创建、消息处理、用户交互、界面布局、游戏画面绘制以及客户端网络事件处理。

Handles Windows window creation, message processing, user interaction, UI layout, game rendering, and client-side network events.

### CABO.rc — 资源文件 / Resource Script

定义程序使用的菜单、双语文本、图标及图片资源。

Defines application menus, bilingual text resources, icons, and bitmap resources.

### resource.h — 资源标识符 / Resource Identifiers

集中定义资源 ID，供 C++ 源码和资源文件引用。

Defines resource identifiers used by the C++ source files and resource script.

### CABO_assets/ — 游戏资源 / Game Assets

存放卡牌图片、封面及其他图形资源。

Contains card images, cover artwork, and other graphical assets.

## 下载与运行 / Download & Run

**Windows x64**

下载预编译版本，无需安装 Visual Studio。

Download the precompiled executable. No Visual Studio installation is required.

**链接 / Link:**

https://github.com/liu-zirui/CABO/releases/download/v1.0/CABO.exe