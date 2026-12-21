# 第三方依赖

所有依赖以固定版本 vendored 在本目录，桌面 CMake 与 `android/app/src/main/cpp/CMakeLists.txt`
都从同一份源码构建。每个子目录包含 `VERSION` 与 `LICENSE`。

| 目录 | 版本 | 许可证 | 来源 |
| --- | --- | --- | --- |
| `sqlite/` | 3.54.1 | Public Domain | https://www.sqlite.org/download.html （`sqlite-amalgamation-3540100.zip`，SHA3-256 `92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30`） |
| `gumbo/` | 0.10.1 | Apache-2.0 | https://github.com/google/gumbo-parser/releases/tag/v0.10.1 |
| `json/` | 3.11.3 | MIT | https://github.com/nlohmann/json/releases/tag/v3.11.3 |
| `googletest/` | 1.14.0 | BSD-3-Clause | https://github.com/google/googletest/releases/tag/v1.14.0 （仅测试使用，不进入运行时与 APK） |

更新依赖时必须同时更新本表、`VERSION`/`LICENSE`、桌面 CMake 与 Android NDK CMake，并重新核对
`docs/design.md` 第 10 节的 GPLv3 兼容性结论。
