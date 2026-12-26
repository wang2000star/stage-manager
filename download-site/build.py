"""Build the public, dependency-free PanePlume site from a verified portable ZIP."""
from pathlib import Path
from html import escape
import re
import shutil
import hashlib

root = Path(__file__).resolve().parents[1]
version = re.search(r'VALUE "ProductVersion", "([0-9.]+)', (root/'src/app.rc').read_text(encoding='utf8'))[1]
binary = root/f'发布/PanePlume-{version}-win-x64.zip'
checksum = binary.with_suffix('.zip.sha256')
digest = hashlib.sha256(binary.read_bytes()).hexdigest()
if checksum.read_text().split() != [digest, binary.name]:
    raise ValueError('ZIP checksum mismatch')
# Stage a single release without removing a previous build or any user files.
out = root/'build/site'/version/'paneplume'
for sub in ['assets','zh-CN','download']:
    (out/sub).mkdir(parents=True,exist_ok=True)
for file in [binary,checksum]:
    shutil.copyfile(file, out/'download'/file.name)
for file in [root/'docs/settings.png',root/'docs/settings.en.png', root/'docs/icon.png', root/'download-site/style.css',root/'download-site/preview.js']:
    shutil.copyfile(file,out/'assets'/file.name)
def asset(name):
    # Older cached preview scripts cannot drive the current multi-window demo.
    key = hashlib.sha256((out/'assets'/name).read_bytes()).hexdigest()[:12]
    return f'/paneplume/assets/{name}?v={key}'


repo='https://github.com/wang2000star/stage-manager'
for zh in (False,True):
    def t(en,cn):
        return cn if zh else en
    lang=t('en','zh-CN')
    folder=out/'zh-CN' if zh else out
    title=t('PanePlume','窗翎')
    screenshot=t('settings.en.png','settings.png')
    base='/paneplume/'
    home=base+t('','zh-CN/')
    other=base+t('zh-CN/','')
    privacy=t('Privacy','隐私说明')
    license_title=t('License','使用许可')
    def render(name, heading, body):
        url = f'https://wfz521.com{home}{name}'
        summary = t(
            'Group Windows 11 apps by task, preview them at the screen edge and switch with a click.',
            '在 Windows 11 屏幕边缘预览窗口，按任务分组，轻点预览就能切回整组。')
        page=f"""<!doctype html>
<html lang="{lang}"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{heading} · {title}</title>
<meta name="description" content="{summary if not name else title + ' · ' + heading}">
<link rel="canonical" href="{url}">
<link rel="alternate" hreflang="x-default" href="https://wfz521.com{base}{name}">
<link rel="alternate" hreflang="{lang}" href="{url}">
<link rel="icon" href="{base}assets/icon.png"><link rel="stylesheet" href="{asset('style.css')}">
<link rel="alternate" hreflang="{t('zh-CN','en')}" href="https://wfz521.com{other}{name}">
</head><body><header><a class="brand" href="{home}"><img src="{base}assets/icon.png" alt="">{title}</a>
<nav><a href="{t('/','/zh-CN/')}">WFZ</a><a href="{repo}">GitHub</a><a lang="{t('zh-CN','en')}" hreflang="{t('zh-CN','en')}" href="{other}{name}">{t('简体中文','English')}</a></nav></header>
<main>{body}</main>
<footer><a href="{home}">{title}</a><a href="{home}privacy.html">{privacy}</a><a href="{home}license.html">{license_title}</a><a href="{repo}/issues">{t('Support','反馈与支持')}</a></footer>
</body></html>"""
        (folder/(name or 'index.html')).write_text(page,encoding='utf8')
    for page, label, source in [('privacy',privacy,t('PRIVACY.en.md','PRIVACY.md')),('license',license_title,'LICENSE')]:
        raw=(root/source).read_text(encoding='utf8')
        if page=='privacy':
            raw=raw.split('\n',1)[1]
        else:
            # Keep each language as published in LICENSE, with a link to the full bilingual text.
            header, english = raw.split('\nEnglish\n', 1)
            english, chinese = english.split('\n简体中文\n', 1)
            raw = header.rstrip() + '\n\n' + t(english, chinese).strip()
        full = (f'<p><a href="{repo}/blob/v{version}/LICENSE">' +
                t('Full bilingual license on GitHub', '在 GitHub 上查看双语许可原文') +
                '</a></p>') if page == 'license' else ''
        render(page+'.html',label,f'<article><h1>{label}</h1><div class="policy">{escape(raw.strip())}</div>{full}</article>')
    entries=[t('Field notes','观察笔记'),t('Design review','设计评审'),t('Weekly plan','本周计划')]
    buttons=''.join(f'<button data-i="{i}" aria-pressed="{"true" if i==0 else "false"}" aria-label="{v}"><span></span>{v}</button>' for i,v in enumerate(entries))
    groups=''.join(
        f'<div class="stage" data-group="{i}" aria-hidden="true"' + (' hidden' if i else '') +
        f'><div class="sheet"><b>{v}</b><i></i><i></i><i></i><i></i><i></i></div>'
        '<div class="photo"></div></div>' for i,v in enumerate(entries))
    render('',t('Window groups for Windows 11','Windows 11 窗口分组与切换'),f"""
<section class="hero"><div>
<small>WINDOWS 11 &nbsp; / &nbsp; x64 &nbsp; · &nbsp; v{version}</small>
<h1>{t('Switch tasks.<br>Keep your place.','切换任务，<br>保留这一组窗口。')}</h1>
<p>{t('Pair your notes with a reference window. Move on to a different task, then bring both windows back from the edge of your screen.','让笔记和参考资料一起显示。临时切去处理别的事，回来时轻点屏幕边缘的预览，两个窗口一起展开。')}</p>
<a class="download" href="{base}download/{binary.name}" download>{t('Download ZIP','下载便携版')} <span>↓</span></a>
<a class="secondary" href="{repo}/releases/tag/v{version}">GitHub ↗</a>
<div class="meta">{round(binary.stat().st_size/1024)} KiB · {t('English and Simplified Chinese · Unsigned portable app','简体中文与英文 · 免安装 · 未签名')}</div>
<a class="meta" href="license.html">{t('Free for noncommercial use. Commercial use requires permission or a license.','非商业使用免费，商业使用需单独授权。')}</a>
</div>
<figure><div class="demo" data-scene="0"><div class="rail" role="group" aria-label="{t('Try switching window groups','试试切换窗口组')}">{buttons}</div>
{groups}</div>
<figcaption>{t('Interactive illustration · Select a preview to switch groups.','交互示意图 · 点击左侧预览，试试切换窗口组。')}</figcaption></figure></section>
<section class="guide"><div><small>{t('QUICK START','快速上手')}</small><h2>{t('From one window to a group','从一个窗口开始')}</h2>
<h3>01 &nbsp; {t('Unzip and open PanePlume.exe','解压后打开 PanePlume.exe')}</h3>
<p>{t('Open two windows on your main display. Move to the left edge for previews. Use the globe in Settings to change languages.','在主屏打开两个普通窗口，移到左边缘唤出侧栏。点击设置里的地球图标可以切换语言。')}</p>
<h3>02 &nbsp; {t('Shift-click a preview','按住 Shift 单击预览')}</h3>
<p>{t('Or drag a preview inward to add it to the current group. Use Window options to group by app.','也可以把预览向屏幕内拖动，加入当前组。在「窗口选项」里还能按应用自动分组。')}</p>
<h3>03 &nbsp; Ctrl + Alt + {t('Space','空格')}</h3>
<p>{t('Return to the previous group. Focus mode minimizes other ordinary windows. Pause or quit normally to let the app restore them.','返回上一组。打开「专注模式」会最小化其他普通窗口。暂停或正常退出时会尝试还原。')}</p>
<details><summary>{t('Verify your download','核对下载文件')} · SHA-256</summary><code>{digest}</code><a href="{base}download/{checksum.name}">.sha256 ↓</a></details>
</div><a href="{asset(screenshot)}"><img loading="lazy" width="726" height="1046" alt="{t('PanePlume settings with English selected','窗翎设置，已选择简体中文')}" src="{asset(screenshot)}"></a></section>
<script src="{asset('preview.js')}"></script>""")
print(out, digest)
