# 交付产物与下载

最新版本便携压缩包已在 GitHub Releases 公开发布，可直接下载使用：

- **GitHub Releases 下载页**：[NIUMA v3.2.7](https://github.com/miluayi/NIUMA/releases/tag/v3.2.7)
- **便携压缩包直链**：[NIUMA-V3.2.7-20261211.zip](https://github.com/miluayi/NIUMA/releases/download/v3.2.7/NIUMA-V3.2.7-20261211.zip)

运行文件名固定为 `Niuma.exe`，当前版本 **3.2.7**（资源版本 `3.2.7.0`）：

- ZIP 体积与条目：`62,484,810` 字节，65 项（含 `Niuma.exe`、61 个运行时 DLL/Qt 插件、`README.txt`、`FONT_NOTICES.txt`、`THIRD_PARTY_NOTICES.txt`）。
- ZIP SHA-256：`9F7351A205128BBFC228FD6C7FF0A980ECBA6F17F90B9719541DAE2F2DAADC4C`。
- 包内 `Niuma.exe`：`45,161,364` 字节，SHA-256：`0406416A49AA87BD3863EBE58C6E397E6247D977F6F975F15482D2D7AA88AE12`。

`05_product/*.zip` 通过 `.gitignore` 保留在本地目录并通过 GitHub Releases 提供下载，不直接向 Git 提交历史仓库中写入二进制压缩包。程序已将 Segoe UI、Microsoft YaHei UI / Microsoft YaHei（微软雅黑）及 Segoe UI Symbol 字体嵌入 `Niuma.exe`，解压后免安装字体即可运行，字体与第三方图标许可见包内说明文件；历史交付记录见 `02_process/task.md`。
