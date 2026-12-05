# HMA++


HMA++ 是一个 Zygisk 模块，通过过滤指定应用进程的 `getpriority(PRIO_USER)` 调用，规避“内核已分配 UID 但查询结果不存在”这一检测点。

过滤仅作用于配置选中的普通应用进程，默认包名为 `com.chunqiunativecheck` 和 `com.chunqiu.appvisibilitydemo`。模块面向 arm64、Android 13+（API 33）、Zygisk API 5，内置中英文 WebUI。

## 功能

- 对选中的普通应用进程过滤 `getpriority(PRIO_USER)`，规避 UID 分配相关检测。
- 在支持的平台 seccomp 策略上保持原有指令预算进行合并；结构不匹配或无法保持预算时放弃合并，绝不放大或削弱系统策略。
- 中英文 WebUI：开关过滤、添加 / 移除生效包名、保存并应用配置。
- 保存并应用只停止配置发生变化的目标应用，重新打开后生效；不清除应用数据。
- 兼容 KernelSU 的 WebUI 打开方式（`me.weishu.kernelsu`）。


## 致谢

- `broker.cpp`、`notification.h`、`fork_events.h` 及 0.2.8 的伴随进程 / 用户态通知修复移植自 [longze777/UID-](https://github.com/longze777/UID-)（作者 longze777，Apache-2.0），已按 HMA++ 的模块 ID、品牌与安全约束适配。各文件顶部保留来源与作者声明。

项目沿用 [Apache-2.0 许可证](LICENSE)；第三方代码保留其原始许可声明，本地析构实现的许可和署名同时收录在安装包的 `legal/` 目录。
