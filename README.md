# HMA++

HMA++ 将 fgetpriority v0.0.4 的原版 arm64 内核驱动和 HMA 隐藏应用计数打包成一个模块。模块管理器中显示名称 **HMA++**。

## 安装

- 支持 Android 13+、arm64，以及安装包内对应的 GKI 内核分支。
- 模块 ID 保持 `hma_plus_plus`，可覆盖安装旧版 HMA++。
- 安装前卸载独立版 fgetpriority 并重启。检测到独立版时，HMA++ 拒绝安装。如果之后装入独立版，HMA++ 在启动时跳过内核加载，并显示冲突。
- 安装后重启。模块描述会显示「HMA 已隐藏 N 个应用」。

## 内核过滤和计数

- 内核过滤直接由上游 v0.0.4 的原版 `.ko` 执行，覆盖四个优先级相关系统调用的按 UID 路径。
- 计数每 30 秒刷新一次。按当前 Android 用户的 HMA 规则统计已安装的隐藏包，同一个包被多条规则命中时只计一次。
- 支持 HMA 3.4（配置版本 90）与 HMA-OSS（配置版本 95）的隐藏规则。HMA-OSS 的预设统计读取其本机预设缓存。读取失败时显示计数暂不可用。内核驱动加载失败会同时显示状态。
- 计数对应 HMA 配置。fgetpriority 的内核过滤使用上游规则。

## 构建

需要 Python 3.10+ 和 Android NDK `27.3.13750724`。通过 `ANDROID_NDK_HOME` 指定 NDK 根目录，或通过 `ANDROID_SDK_ROOT` 指定 SDK。

```sh
python tools/uid-seccomp-module/build.py --module-only
sh tools/uid-seccomp-module/tests/run_tests.sh
```

构建脚本下载并验证上游发布包，也可通过 `--fgetpriority-zip` 使用已经下载的同一 ZIP。产物位于 `build/0.3/`。

## 源码和许可

- 上游 fgetpriority v0.0.4 的源码放在 `third_party/fgetpriority/`，并随安装包附带源码归档及 GPL-2.0 许可。
- HMA++ 计数及打包代码沿用 Apache-2.0。picojson 使用随源码和安装包附带的 BSD 许可。
