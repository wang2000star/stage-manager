"""Build the public, dependency-free PanePlume site from a verified portable ZIP."""
from pathlib import Path
from html import escape
import re
import shutil
import hashlib

root = Path(__file__).resolve().parents[1]
out = root/'build/site/paneplume'
version = re.search(r'VALUE "ProductVersion", "([0-9.]+)', (root/'src/app.rc').read_text(encoding='utf8'))[1]
binary = root/f'发布/PanePlume-{version}-win-x64.zip'
checksum = binary.with_suffix('.zip.sha256')
digest = hashlib.sha256(binary.read_bytes()).hexdigest()
if checksum.read_text().split() != [digest, binary.name]:
    raise ValueError('ZIP checksum mismatch')
for sub in ['assets','zh-CN','download']:
    (out/sub).mkdir(parents=True,exist_ok=True)
for file in [binary,checksum]:
    shutil.copyfile(file, out/'download'/file.name)
for file in [root/'docs/settings.png', root/'docs/icon.png', root/'download-site/style.css',root/'download-site/preview.js']:
    shutil.copyfile(file,out/'assets'/file.name)
repo='https://github.com/wang2000star/stage-manager'
for zh in (False,True):
    def t(en,cn):
        return cn if zh else en
    lang=t('en','zh-CN')
    folder=out/'zh-CN' if zh else out
    title=t('PanePlume','窗翎 PanePlume')
    base='/paneplume/'
    home=base+t('','zh-CN/')
    other=base+t('zh-CN/','')
    privacy=t('Privacy','隐私说明')
    license_title=t('License','使用许可')
    def render(name, heading, body):
        page=f"""<!doctype html>
<html lang="{lang}"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{heading} · {title}</title>
<link rel="icon" href="{base}assets/icon.png"><link rel="stylesheet" href="{base}assets/style.css">
<link rel="alternate" hreflang="{t('zh-CN','en')}" href="https://wfz521.com{other}{name}">
</head><body><header><a class="brand" href="{home}"><img src="{base}assets/icon.png" alt="">{title}</a>
<nav><a href="{t('/','/zh-CN/')}">WFZ</a><a href="{repo}">GitHub</a><a href="{other}{name}">{t('简体中文','English')}</a></nav></header>
<main>{body}</main>
<footer><a href="{home}">{title}</a><a href="{home}privacy.html">{privacy}</a><a href="{home}license.html">{license_title}</a><a href="{repo}/issues">{t('Support','反馈与支持')}</a></footer>
</body></html>"""
        (folder/(name or 'index.html')).write_text(page,encoding='utf8')
    for page, label, source in [('privacy',privacy,t('PRIVACY.en.md','PRIVACY.md')),('license',license_title,'LICENSE')]:
        raw=(root/source).read_text(encoding='utf8')
        if page=='privacy':
            raw=raw.split('\n',1)[1]
        render(page+'.html',label,f'<article><h1>{label}</h1><div class="policy">{escape(raw.strip())}</div></article>')
    entries=[t('Field notes','观察笔记'),t('Design review','设计评审'),t('Weekly plan','本周计划')]
    buttons=''.join(f'<button data-i="{i}" aria-pressed="{"true" if i==0 else "false"}" aria-label="{v}"><span></span>{v}</button>' for i,v in enumerate(entries))
    render('',t('Window groups for Windows 11','Windows 11 窗口分组与切换'),f"""
<section class="hero"><div>
<small>WINDOWS 11 &nbsp; / &nbsp; x64 &nbsp; · &nbsp; v{version}</small>
<h1>{t('Switch tasks.<br>Keep your place.','切换任务，<br>保留这一组窗口。')}</h1>
<p>{t('Pair your notes with a reference window. Move on to a different task, then bring both windows back from the edge of your screen.','让笔记和参考资料一起显示。临时切去处理别的事，回来时轻点屏幕边缘的预览，两个窗口一起展开。')}</p>
<a class="download" href="{base}download/{binary.name}" download>{t('Download ZIP','下载便携版')} <span>↓</span></a>
<a class="secondary" href="{repo}/releases/tag/v{version}">GitHub ↗</a>
<div class="meta">{round(binary.stat().st_size/1024)} KiB · {t('Simplified Chinese UI · Unsigned portable app','简体中文界面 · 免安装 · 未签名')}</div>
<a class="meta" href="license.html">{t('Free for noncommercial use. Commercial use requires a license.','非商业使用免费，商业使用需单独授权。')}</a>
</div>
<figure><div class="demo" data-scene="0"><div class="rail">{buttons}</div>
<div class="stage"><div class="sheet"><b aria-live="polite">{entries[0]}</b><i></i><i></i><i></i><i></i><i></i></div><div class="photo"><em></em></div></div></div>
<figcaption>{t('Interactive illustration · Select a preview to switch groups.','交互示意图 · 点击左侧预览，试试切换窗口组。')}</figcaption></figure></section>
<section class="guide"><div><small>{t('QUICK START','快速上手')}</small><h2>{t('From one window to a group','从一个窗口开始')}</h2>
<h3>01 &nbsp; {t('Unzip and open PanePlume.exe','解压后打开 PanePlume.exe')}</h3>
<p>{t('Open two windows on your primary display. Move to the left edge to reveal the strip.','在主屏打开两个普通窗口，把指针移到左边缘唤出侧栏。')}</p>
<h3>02 &nbsp; {t('Shift-click a preview','按住 Shift 单击预览')}</h3>
<p>{t('Or drag a preview inward to add it to the current group. Use 窗口选项 to group by app.','也可以把预览向屏幕内拖动，加入当前组。在「窗口选项」里还能按应用自动分组。')}</p>
<h3>03 &nbsp; Ctrl + Alt + {t('Space','空格')}</h3>
<p>{t('Return to the previous group. Focus mode (专注模式) minimizes other ordinary windows. Exit normally to restore them.','返回上一组。打开「专注模式」会最小化其他普通窗口。暂停或正常退出即可还原。')}</p>
<details><summary>{t('Verify your download','核对下载文件')} · SHA-256</summary><code>{digest}</code><a href="{base}download/{checksum.name}">.sha256 ↓</a></details>
</div><a href="{base}assets/settings.png"><img loading="lazy" alt="{t('Portable settings screenshot','便携版设置实拍')}" src="{base}assets/settings.png"></a></section>
<script src="{base}assets/preview.js"></script>""")
print(out, digest)
