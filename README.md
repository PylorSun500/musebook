# Musebook

面向音乐理论学习者的跨平台桌面笔记应用。在同一份笔记中编排文本、原创乐谱和多媒体材料。

目标平台：macOS、Windows。开发计划见 [INSTRUCTIONS.md](INSTRUCTIONS.md)。

当前进度：阶段 1.5 的乐谱库切片已在 Linux 上跑通。初步选择 Lomse。结论和实测数字在 [INSTRUCTIONS.md](INSTRUCTIONS.md) 的「实测结论」。macOS 上还没有验证这两个库。

## 环境要求

- Qt 6.12.0（Widgets）
- CMake 3.28+
- Ninja
- 支持 C++20 的编译器（macOS: Apple clang；Windows: MSVC 2022）

## 在 macOS 上构建

Qt 安装器自带的 CMake 和 Ninja 不在 PATH 上，需要先加进去：

```sh
export PATH="$HOME/Qt/Tools/CMake/CMake.app/Contents/bin:$HOME/Qt/Tools/Ninja:$PATH"
```

然后：

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
open build/macos-debug/src/musebook.app
```

Release 构建把 `macos-debug` 换成 `macos-release`（配置为 RelWithDebInfo）。

预设中的 Qt 路径写死为 `$HOME/Qt/6.12.0/macos`。升级 Qt 后改 `CMakePresets.json` 里的这一行。

## 在 Windows 上构建

在 x64 Native Tools Command Prompt for VS 2022 中，先让 `QT_ROOT_DIR` 指向 Qt 安装目录：

```cmd
set QT_ROOT_DIR=C:\Qt\6.12.0\msvc2022_64
cmake --preset windows-debug
cmake --build --preset windows-debug
```

## 乐谱库切片

阶段 1.5 的验证程序是 `musebook-score-probe`，和笔记窗口分开，默认不编译，因此 Windows CI 仍只检查主程序。

Linux 上：

```sh
cmake --preset linux-score-probe
cmake --build --preset linux-score-probe --target musebook-score-probe
./build/linux-score-probe/score-probe/musebook-score-probe
```

这会下载并编译 Lomse master `2067a01` 和 Verovio `version-6.4.1`（`fbe8f46`）。本机还需要 FreeType、libpng、zlib、fontconfig，以及用来显示 Verovio SVG 的 `rsvg-convert`（Debian/Ubuntu 包 `librsvg2-bin`）。Qt 需要 Widgets 和 Svg。

如果 `c++` 不是可用的 GCC（本机的 `/usr/bin/c++` 指向缺 libstdc++ 的 Clang），配置时加上 `CXX=/usr/bin/g++`。

`--report-only` 把耗时打到标准输出后退出。`--dump 目录` 写出预览图、SVG 和报告。

主程序不加这个选项时的构建方式不变。`linux-release` 只编笔记程序。

## IDE

构建配置以 CMake 为准，不依赖特定 IDE。Qt Creator 和 CLion 都能直接识别 `CMakePresets.json`。

在 Qt Creator 中打开本目录下的 `CMakeLists.txt` 即可。

## 运行

```sh
./build/macos-release/src/musebook.app/Contents/MacOS/musebook --cells 40 --wrap
```

- `--cells N` 启动时填充 N 个占位单元格
- `--wrap` Text 单元格使用自动换行与内容决定的高度
- `--benchmark` 运行性能测量，打印结果后退出

性能测量的结论记录在 [INSTRUCTIONS.md](INSTRUCTIONS.md) 的阶段 1 一节。`NotebookView` 因此不使用 `QLayout`：单元格高度在不创建 widget 的情况下算出，真实 widget 只为可见区间创建并复用。改动它之前请先读那一节，特别是「结构变化与虚拟化的关系」——插删与排序有几条不写出来就会踩的约束。

快捷键见 [INSTRUCTIONS.md](INSTRUCTIONS.md) 的快捷键一览。未保存的新文档标题是「未命名」。单元格有普通、选中、编辑三种外观。

## 代码格式

格式规范在 `.clang-format`。macOS 上的 clang-format 来自 Xcode 工具链，不在 PATH 上：

```sh
/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang-format -i src/*.cpp src/*.h
```

Qt Creator 会自动读取 `.clang-format`。

## 已知待办

- **CI 上 Windows 侧的 Qt 版本低于本地。** 本地与 CI 的 macOS 都用 Qt 6.12.0，但 CI 的 Windows job 只能用 6.10.3。Qt 从 6.11.0 起改变了 Windows 仓库的目录布局，`Updates.xml` 从 `qt6_6120/qt6_6120/` 移到了 `qt6_6120/qt6_6120_msvc2022_64/`，而 `aqtinstall` 3.3.0（当前最新版）仍按旧布局查找，安装会失败。6.10.3 是旧布局下的最后一个版本。等 aqtinstall 支持新布局后应改回与本地一致。

  实际影响：Windows 侧的编译检查基于 Qt 6.10 的 API，用到 6.11 或 6.12 新增接口时 CI 不会报错，但 Windows 本地构建会。阶段 7 做真正的 Windows 发布时需要在本机用 6.12 验证。

  Windows job 已验证通过（Qt 6.10.3 + MSVC 2022 + Ninja）。

- **Qt 的中文翻译文件尚未随应用打包。** macOS 程序菜单里的「关于 / 服务 / 隐藏 / 退出」由 Qt 生成，文字取自 `qtbase_zh_CN.qm`。`main.cpp` 从 `QLibraryInfo::TranslationsPath` 装载它，开发机上指向 Qt 安装目录，因此现在能正常工作。阶段 7 做分发时需要把该文件复制进 bundle，否则那几项会退回英文。

- **CI 不是 macOS 的验收手段。** macOS runner 排队时间过长，macOS 侧以本机构建为准。因此 CI 中只有 Windows job 随 push 自动运行，macOS job 需手动触发：

  ```sh
  gh workflow run build.yml
  ```

  它只覆盖一件本地做不到的事：从干净 checkout 构建，能发现漏提交的源文件。

## 许可证

[MIT](LICENSE)。

依赖的第三方组件：Qt 6（LGPLv3 / GPLv2）。乐谱库切片还用 Lomse（MIT）和 Verovio（LGPLv3），初步选择是 Lomse，还没写进主程序。
