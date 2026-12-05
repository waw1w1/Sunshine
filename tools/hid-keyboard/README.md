# Windows 虚拟键盘独立验证

探针独立于 Sunshine。客户端固定到 [Nonary/libvirtualgamepad beta.10](https://github.com/Nonary/libvirtualgamepad/releases/tag/v0.1.0-beta.10)，对应 [Vibeshine 2.18.9](https://github.com/Nonary/vibeshine/releases/tag/2.18.9) x64 内置的 0.1.0.92 驱动。上游源码采用 MIT 许可。构建只链接客户端，不安装驱动。

在仓库根目录的 MSYS2 UCRT64 环境运行以下命令。首次配置会通过 Git 下载固定提交，已有源码可在配置时传入 `-DFETCHCONTENT_SOURCE_DIR_LVG=<源码绝对路径>`。

```sh
cmake -S tools/hid-keyboard -B cmake-build-hid/build -G Ninja
cmake --build cmake-build-hid/build
ctest --test-dir cmake-build-hid/build --output-on-failure
```

默认测试覆盖上游键盘报告核心和探针的事件筛选。若要复现传输测试，另行配置上游源码的 `driver/tests`，构建 `test_keyboard_mouse_transport` 并运行该程序。传入 `--power-only` 可单测电源生命周期。传输测试模拟了 Windows 驱动边界，不能证明设备已枚举。

## 实机验证

仅在授权的交互式 Windows 测试桌面操作。驱动对每次键鼠请求校验管理员或 SYSTEM 权限。安装前检查签名目录对 INF 和 DLL 的覆盖，以及设备安装工具的签名。不要混用不同版本的文件。

- 无参数运行 `hid_keyboard_probe.exe` 只查询能力。连接错误 1168 表示未找到接口，错误 5 表示拒绝访问。
- 提权运行 `hid_keyboard_probe.exe --verify` 会创建临时键鼠复合设备，等待新的 Raw Input 键盘，向系统发送一次 F24 按下和松开，随后关闭设备。测试时不要插拔键盘，先关闭会响应 F24 的快捷键。
- 只有从同一个新增键盘按顺序收到两条事件且正常关闭设备，验证才返回 0。输出 2/2 但关闭报错仍算失败。无法确认提交结果时不会通过其他输入接口重放。
