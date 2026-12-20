# OIDE — 面向信息学奥赛（OI）的现代轻量原生 C++ IDE

OIDE 是一款专为信息学奥赛（CSP-J/S、NOIP、NOI、ICPC）选手打造的 **Windows 纯原生轻量级 C++ 编辑器**。  
它保留了 Dev-C++ 的零配置单文件体验与 `F9 / F10 / F11` 肌肉记忆，同时采用 **纯 C++17 + Win32 / GDI+ / DWM / RichEdit** 重新打造现代化 Win11 Fluent 极简界面——**无浏览器内核、无 Electron、无冗余工程配置**。

---

## 核心亮点

- **极致轻量原生**：主程序单文件仅约 **1.3 MB**，启动内存仅 **~21 MB**，毫秒级冷启动，老旧机房电脑也能流畅运行。
- **现代 Win11 Fluent 审美**：支持深色 / 浅色双主题一键切换、原生深浅标题栏与圆角、禅模式（Zen Mode）、`Cascadia Mono` 舒适等宽字体与 1.35 倍舒展行距。
- **开箱即用安装程序**：在 **Releases** 页面下载单文件 `OIDE_Setup.exe`，已内置精简版 **MinGW-w64 (GCC 16.1.0)**，电脑没有 C++ 环境也能一键安装并直接编译运行。
- **OI 专属效率套件**：
  - **可视化原生 GDB 调试器（`F5` / `F8` / `F7` / `F2`）**：点击行号槽设红点断点，按 `F5` 自动以 `-g -O0 -DLOCAL` 编译并自动喂入当前样例输入；支持单步跳过/步入/跳出、局部变量自动刷新、自定义表达式与数组切片监视（如 `a[1]@5`）、调用栈与段错误（SIGSEGV）精准定位。
  - **右侧多组样例评测面板（`样例 #1 / #2 / #3`）**：不占纵向代码高度，支持 3 组独立样例切换与自动保存，按 `F11` 一键编译运行并判定 **AC / WA / TLE / RE / CE** 与精准耗时；编译报错自动高亮出错行并跳转光标。
  - **内置自动对拍器**：告别手写 `.bat` 脚本，填好正解、暴力、生成器一键对拍 100 组，拍出 Hack 自动载入样例框。
  - **查找替换与智能排版**：支持 `Ctrl+F / Ctrl+H` 查找与全部替换、`Ctrl+Shift+F` 一键 C++ 智能缩进排版（均支持 `Ctrl+Z` 单步撤销）。
  - **考场 / 限时刷题计时器**：按 `Ctrl+Shift+T` 在底部状态栏一键切换「正计时 / 30 分钟限时 / CSP-S 4 小时模拟考倒计时」。
  - **常用算法模板（`Ctrl+T`）**：新建文件保持纯空，需要时一键插入竞赛框架、`freopen`、快读、并查集、Dijkstra、线段树、随机数据生成器。
  - **原生 AI 教练助手**：支持自由接入 **DeepSeek** 或任意 OpenAI 兼容接口（API Key 仅保存于本地），一键分析代码查错或粘贴题目获取启发式解题思路。
  - **考场防爆零细节**：未注释 `freopen` 时底部状态栏自动高亮提醒；支持左侧工作区右键重命名、复制、定位与删除。

---

## 常用快捷键（无缝延续 Dev-C++ 习惯）

| 快捷键 | 功能说明 |
| :--- | :--- |
| `F2` / 点击行号槽 | 在当前行添加 / 取消红色断点 |
| `F5` / `Shift + F5` | 启动或继续 GDB 调试（自动喂入当前样例） / 停止调试 |
| `F8` / `F7` / `Shift + F8` | 调试单步跳过 / 单步步入 / 跳出当前函数 |
| `F9` | 仅编译当前文件（报错自动跳行） |
| `F10` | 编译并在独立 Windows 控制台窗口运行（带暂停） |
| `F11` | 编译并评测右侧样例 |
| `Ctrl + S` | 保存当前代码与样例 |
| `Ctrl + N` | 新建纯空白 `.cpp` 文件 |
| `Ctrl + O` | 打开本地 `.cpp` 文件 |
| `Ctrl + B` | 折叠 / 展开左侧题目工作区 |
| `Ctrl + T` | 打开 OI 常用算法模板菜单 |
| `Ctrl + F` / `Ctrl + H` / `F3` | 查找 / 替换 / 查找下一个 |
| `Ctrl + Shift + F` | C++ 一键智能缩进排版 |
| `Ctrl + Shift + T` | 切换做题 / 模拟考计时器（正计时 / 30分钟 / CSP-S 4小时） |
| `Ctrl + /` | 单行或多行一键注释 / 取消注释 |
| `Ctrl + Z` / `Ctrl + Y` | Dev-C++ 风格逐操作单步撤销 / 重做 |
| `Ctrl + =` / `Ctrl + -` / `Ctrl + 0` | 放大 / 缩小 / 还原代码字号 |

---

## 安装与使用

### 方式一：直接下载安装包（推荐，无需电脑有 C++ 环境）
1. 前往本仓库右侧的 **Releases** 页面，下载最新版的 **`OIDE_Setup.exe`**。
2. 双击运行安装向导，选择安装目录并点击「立即安装」（自动部署 OIDE 与内置 MinGW-w64 编译环境，支持创建桌面快捷方式与自动配置 `PATH`）。
3. 打开桌面的 **OIDE** 图标，直接按 `F11` 即可编译运行！

### 方式二：从源码自行编译
环境要求：Windows 10/11 + MinGW-w64（支持 C++17）

1. 编译主程序 `OIDE.exe`：
   直接双击项目根目录的 `build.bat`，或在终端执行：
   ```powershell
   g++ -O2 -std=c++17 -mwindows -municode -static -static-libgcc -static-libstdc++ -s src\main.cpp -o OIDE.exe -lgdiplus -ldwmapi -lcomctl32 -lcomdlg32 -lshell32 -lole32 -lwinhttp
   ```
2. 打包单文件安装程序 `OIDE_Setup.exe`：
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File installer\build_bundle.ps1
   powershell -NoProfile -ExecutionPolicy Bypass -File installer\build_setup_exe.ps1
   ```

---

## AI 助手配置说明

1. 点击软件右侧栏的 **`AI助手`** 标签页，再点击 **`⚙ API`**。
2. 默认已预填 **DeepSeek** 官方接口 `https://api.deepseek.com/chat/completions` 与模型 `deepseek-chat`（也可改为 `deepseek-reasoner` 或其他 OpenAI 兼容服务地址）。
3. 填入你自己的 API Key 并点击「保存配置」（密钥仅保存在软件同目录的 `.oide-ai.cfg` 本地文件中，不会上传至任何第三方服务器）。

---

## 开源协议

本项目基于 **MIT License** 开源，欢迎各位 OIer 提交 Issue、建议与 PR！
