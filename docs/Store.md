# 发布与本地化

产品使用同一个 Microsoft Store 标识。简体中文商品页使用「窗翎」，英文商品页使用 PanePlume。开始菜单和启动项从 MSIX 的语言资源取名。应用内的语言选项只影响应用界面、菜单和通知区域提示。

## 构建和验证

在 Windows 11 x64 上使用 PowerShell 7、Visual Studio 2022、Windows SDK 和 clang-cl。所有命令从仓库根目录运行。

```powershell
./build.ps1 -CheckLanguages -CheckMotion -BuildLifetimeTest
./build/lifetime.exe (Get-Item ./build/PanePlume.exe).FullName 20 30
```

语言检查使用设置页自身的绘制代码测试 96 种布局，并把两种语言的截图保存在 build 目录。动画检查覆盖像素轨迹反向、停止、同一帧请求合并与空闲停止回调，并报告 600 个回调间隔。这里只计合成器时钟和消息队列的间隔，实际屏幕呈现仍需另测。

第二条命令在独立的非交互桌面上创建 20 轮测试窗口，每轮 8 个，随后空闲 30 秒。用 500 和 900 可以延长到 4,000 个临时窗口和 15 分钟空闲。标准输出是逐次采样的 CSV，包含进程累计 CPU 时间（100 ns）、专用提交、工作集、USER/GDI 对象数、句柄数和卡片数。标准错误输出记录窗口数与失败数。测试结束时检查卡片清除和子进程退出码。每次只运行一个同版本的沙盒。

`./build.ps1 -Test` 还会在当前交互桌面创建窗口，核对 DWM 预览、分组、切换和打断。运行期间不要干预测试窗口。

## 商店包

从合作伙伴中心复制产品标识中的 Name、Publisher 和 PublisherDisplayName 到本地 `build/store-identity.json`，文件不提交。先运行 `./tools/store.ps1`，再运行 `./tools/store-media.ps1`。

- MakePri 把 `src/Strings` 中的 en-US 和 zh-CN 资源合入同一份 resources.pri。MakeAppx 生成 x64 MSIX 并解包。脚本核对每种语言的名称和描述、启动任务、包标识和可执行文件。
- 程序使用普通用户权限。商店版仅声明 runFullTrust，默认关闭登录启动。便携版使用用户级启动项。
- 将两张带语言后缀的 PNG 分别放入对应的商品页，确认商品名、说明、截图、链接和授权范围一致。重新打开各条目，确认中文商品名为「窗翎」、英文商品名为 PanePlume。基本发行计划选「尽快」，提交选项选「认证通过后立即发布」。在概览中确认微软已接收提交，待中英文公开页可用后再更新商店链接。

## 便携版与网站

核对截图后，把 build 中的 settings.png、settings.en.png、store-settings.png、store-settings.en.png 更新到 docs。运行 `./tools/package.ps1`，再用 `python download-site/build.py` 生成 `build/site/<版本>/paneplume`。发布 GitHub Release 和网站时使用同一个 ZIP 与 .sha256，核验两边的下载摘要。官网默认英语，`/zh-CN/` 为简体中文。

用 Python 3.9 或更高版本运行 `python download-site/check.py`。它会核对语言与页面链接、图片、ZIP 中的程序和文档、SHA-256，以及目录中是否混入其他版本。部署后在原构建目录运行 `python download-site/check.py --online`，逐项比较公网文件与本地生成文件。
