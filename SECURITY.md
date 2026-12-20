# Security Policy / 安全策略

## Supported Versions / 支持的版本

只对最新发布的版本提供安全修复。

| Version | Supported |
| --- | --- |
| 1.0.x (latest) | ✅ |
| < 1.0 | ❌ |

## Reporting a Vulnerability / 报告安全问题

**请不要在公开的 Issues、Discussions 或 Pull Request 中披露安全问题。**

请通过 GitHub 的私密漏洞报告功能提交：

1. 打开仓库的 **Security** 标签页；
2. 点击 **Report a vulnerability**（Private vulnerability reporting）；
3. 描述问题、复现步骤、受影响的版本以及可能的影响范围。

也可以使用 GitHub Security Advisory 的草稿功能与我沟通修复方案。

## Scope / 范围

关注以下方面的问题：

- 模拟输入（`SendInput`）或热键处理导致的越权操作；
- 配置解析（`%APPDATA%\ClickFlow\config.ini`）的越界、注入或崩溃问题；
- 界面控件、资源加载或路径处理相关的内存安全问题；
- 构建、发布流程或依赖供应链问题（例如被篡改的发布包）。

以下内容通常不属于安全漏洞：

- 以管理员身份运行的程序、UAC 安全桌面或锁屏界面无法被模拟输入操作（Windows 的安全设计）；
- 用户自行配置的步骤本身会执行的操作（本工具按用户配置模拟鼠标和键盘）；
- 仅影响界面外观、缺少功能建议等普通问题（请使用 Issues）。

## Release Integrity / 发布包校验

每个 Release 附件都附带 `SHA256SUMS.txt`，下载后可用 PowerShell 校验：

```powershell
Get-FileHash .\ClickFlow.exe -Algorithm SHA256
```

校验值应与 Release 说明及 `SHA256SUMS.txt` 中记录的一致。

## Security Measures / 仓库安全设置

本仓库启用了以下保护措施：

- `main` 分支保护：禁止强制推送和删除分支，要求通过 Pull Request 合并并通过 CI 检查；
- 版本标签保护：`v*` 标签禁止删除和移动；
- GitHub Secret Scanning 与推送保护（Push Protection），阻止密钥进入仓库；
- Dependabot 漏洞警报与安全更新；
- 私密漏洞报告（Private vulnerability reporting）；
- GitHub Actions 仅允许 GitHub 官方 Action、全部固定到完整提交 SHA，工作流默认只读权限；
- 所有发布包由仓库维护者从 `main` 分支的对应标签构建。
