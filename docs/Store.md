# 发布流程

使用 PowerShell 7，在仓库根目录运行 `./build.ps1 -Test`。确认交互测试通过，再运行 `./tools/package.ps1`。上传 ZIP 和同名 .sha256 到 GitHub Release。用 `python download-site/build.py` 在 build/site/paneplume 生成网站，上传前核对摘要。

合作伙伴中心产品为「窗翎 PanePlume」。把产品标识的 Name、Publisher 和 PublisherDisplayName 作为 JSON 字符串写在 build/store-identity.json，不提交该文件。运行 `./tools/store.ps1` 生成并解包核验发布/Store 中的 x64 MSIX。商店版以普通用户运行，仅声明 runFullTrust，使用禁用的可选启动任务，界面为简体中文。便携版使用用户级启动项。认证与上架状态以合作伙伴中心为准。
