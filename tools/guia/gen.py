#!/usr/bin/env python3
# TikTron by DarthPoti - imagenes de la guia (HTML -> PNG con render.js)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys, html
OUT = os.path.dirname(os.path.abspath(__file__))
BG, PANEL, PANEL2, LIGHT, GREY, GREEN = '#11161d', '#1a212b', '#232c38', '#e6ebf0', '#7d8896', '#3fae5b'
RED, BLUE = '#e5484d', '#3e8fd6'          # rojo y azul electricos apagados
PURPLE = BLUE                               # nombre que usa tools/marca

T = {
 'es': dict(
  tag='Tus clips, en vertical y con subtítulos, sin tocar nada',
  b1='Gratis', b2='Sin internet', b3='TikTok · Shorts · Reels', b4='Win · Mac · Linux',
  news='NOVEDADES', n1='Clips verticales 9:16 automáticos', n2='Subtítulos de 1 a 5 palabras', n3='3 disposiciones + Aitum Vertical',
  save='Guardar repetición', saved='Clip guardado', anyway='Clipatron · tecla · Stream Deck', low='prioridad baja: tu directo va primero',
  aj='Ajustes', l1='Cámara arriba', l2='Centro', l3='Fondo desenfocado', disp='Disposición',
  canvas='Lienzo vertical de Aitum', backtrack='Backtrack encendido', only='+ solo subtítulos',
  cap1='A JUGAR UN', cap2='PARTIDO', cap3='MUY', lang='Idioma de la voz', es='Español', words='Palabras por pantalla', color='Color de la palabra que suena',
  clips='Clips verticales', st1='Listo', st2='Convirtiendo', st3='En cola', open='Abrir carpeta', see='Ver vídeo', conv='Convertir un vídeo…', done='¡LISTO!',
 ),
 'en': dict(
  tag='Your clips, vertical and captioned, hands-free',
  b1='Free', b2='Offline', b3='TikTok · Shorts · Reels', b4='Win · Mac · Linux',
  news="WHAT'S NEW", n1='Automatic 9:16 vertical clips', n2='Captions of 1 to 5 words', n3='3 layouts + Aitum Vertical',
  save='Save Replay', saved='Clip saved', anyway='Clipatron · hotkey · Stream Deck', low='low priority: your stream comes first',
  aj='Settings', l1='Camera on top', l2='Center', l3='Blurred background', disp='Layout',
  canvas='Aitum vertical canvas', backtrack='Backtrack on', only='+ captions only',
  cap1="LET'S PLAY A", cap2='GREAT', cap3='MATCH', lang='Speech language', es='English', words='Words on screen', color='Spoken word color',
  clips='Vertical clips', st1='Done', st2='Converting', st3='Queued', open='Open folder', see='Watch video', conv='Convert a video…', done='ALL SET!',
 ),
}

ICON = f'''<svg viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">
<defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{RED}"/><stop offset="1" stop-color="{BLUE}"/></linearGradient></defs>
<rect x="6" y="6" width="88" height="88" rx="20" fill="url(#g)"/>
<rect x="33" y="17" width="34" height="66" rx="7" fill="none" stroke="#fff" stroke-width="5"/>
<path d="M45 33 L58 41 L45 49 Z" fill="#fff"/>
<rect x="39" y="58" width="9" height="5" rx="2" fill="#fff"/><rect x="50" y="58" width="11" height="5" rx="2" fill="#11161d"/>
<rect x="39" y="66" width="22" height="5" rx="2" fill="#fff" opacity=".75"/></svg>'''

CSS = f'''
*{{box-sizing:border-box;margin:0;padding:0}}
body{{width:560px;height:260px;overflow:hidden;background:{BG};font-family:'DejaVu Sans',sans-serif;color:{LIGHT}}}
#stage{{position:relative;width:560px;height:260px;overflow:hidden;
 background:radial-gradient(ellipse at 80% 0%,#1d2a3f 0%,transparent 60%),radial-gradient(ellipse at 0% 100%,#2a1a20 0%,transparent 55%),{BG}}}
.grid{{position:absolute;inset:0;background-image:linear-gradient(#ffffff08 1px,transparent 1px),linear-gradient(90deg,#ffffff08 1px,transparent 1px);background-size:20px 20px}}
.logo{{font-weight:bold;letter-spacing:4px}}
.win{{position:absolute;background:{PANEL};border:1px solid #2e3947;border-radius:6px;box-shadow:0 10px 30px #0008}}
.wt{{height:22px;background:{PANEL2};border-radius:6px 6px 0 0;font-size:10px;color:#aab4c0;padding:5px 9px;border-bottom:1px solid #2e3947}}
.hl{{outline:2px solid {RED};outline-offset:2px;border-radius:4px;box-shadow:0 0 14px {RED}99}}
.btn{{display:inline-block;background:#2b3542;border:1px solid #3a4655;border-radius:4px;padding:4px 10px;font-size:10px;color:{LIGHT}}}
.arrow{{position:absolute;color:{RED};font-size:26px;font-weight:bold}}
.row{{display:flex;align-items:center;margin:8px 0;font-size:11px}}
.lab{{width:170px;text-align:right;color:#aab4c0;padding-right:12px}}
.phone{{position:absolute;border:3px solid #cfd6de;border-radius:12px;background:#000;overflow:hidden;box-shadow:0 10px 30px #000a}}
.game{{position:absolute;background:linear-gradient(160deg,#2c5a3a 0%,#4b8a3c 35%,#c9a24a 36%,#7a5a2a 60%,#2a3a5a 100%)}}
.cam{{position:absolute;background:radial-gradient(circle at 50% 40%,#d9b38c 0 18%,transparent 19%),radial-gradient(ellipse at 50% 100%,#3e8fd6 0 45%,transparent 46%),#24303d}}
.cap{{position:absolute;left:0;right:0;text-align:center;font:bold 11px 'DejaVu Sans Condensed','DejaVu Sans';color:#fff;text-shadow:0 0 3px #000,0 0 3px #000;letter-spacing:.5px}}
.cap b{{color:{RED}}}
'''

def page(body):
    return f'<!DOCTYPE html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body><div id="stage"><div class="grid"></div>{body}</div></body></html>'

def e(s): return html.escape(s)
def combo(v, w=150): return f'<span class="btn" style="min-width:{w}px;display:inline-flex;justify-content:space-between">{e(v)}<span>▾</span></span>'
def row(label, ctl, hl=''): return f'<div class="row"><div class="lab">{e(label)}</div><div class="{hl}">{ctl}</div></div>'

def cap(t, top, size=11):
    return f'<div class="cap" style="top:{top}px;font-size:{size}px">{e(t["cap1"])} <b>{e(t["cap2"])}</b> {e(t["cap3"])}</div>'

def phone(x, y, w, layout, t, size=11):
    h = int(w * 16 / 9)
    if layout == 'camara':
        ch = int(h * 0.35)
        inner = f'<div class="cam" style="left:0;top:0;width:100%;height:{ch}px"></div><div style="position:absolute;top:{ch}px;left:0;right:0;height:2px;background:{RED}"></div><div class="game" style="left:-40%;top:{ch+2}px;width:180%;height:{h-ch}px"></div>'
        c = cap(t, ch + 8, size)
    elif layout == 'centro':
        inner = f'<div class="game" style="left:-120%;top:0;width:340%;height:100%"></div>'
        c = cap(t, int(h * 0.68), size)
    elif layout == 'desenfoque':
        gh = int(w * 9 / 16)
        inner = (f'<div class="game" style="left:-120%;top:0;width:340%;height:100%;filter:blur(8px);opacity:.8"></div>'
                 f'<div class="game" style="left:0;top:{(h-gh)//2}px;width:100%;height:{gh}px"></div>'
                 f'<div class="cam" style="left:4px;top:{(h-gh)//2+gh-gh//3-4}px;width:{w//3}px;height:{gh//3}px;border:1px solid #fff"></div>')
        c = cap(t, (h + gh) // 2 + 8, size)
    else:  # aitum
        inner = (f'<div class="game" style="left:-120%;top:{int(h*0.30)}px;width:340%;height:{int(h*0.70)}px"></div>'
                 f'<div class="cam" style="left:{w//6}px;top:8px;width:{w*2//3}px;height:{int(h*0.25)}px;border-radius:8px;border:2px solid {BLUE}"></div>')
        c = ''
    return f'<div class="phone" style="left:{x}px;top:{y}px;width:{w}px;height:{h}px">{inner}{c}</div>', h

def logo(x, y, h):
    return f'''<div style="position:absolute;left:{x}px;top:{y}px;display:flex;align-items:center;gap:14px">
<div style="width:{h}px;height:{h}px">{ICON}</div>
<div><div class="logo" style="font-size:{int(h*0.46)}px;line-height:1">TIKTRON</div>
<div style="font-size:{int(h*0.16)}px;color:#aab4c0;letter-spacing:3px;margin-top:4px">BY DARTHPOTI</div></div></div>'''

def p1(t):
    badges = ''.join(f'<span style="border:1px solid #3a4655;background:#1a212bcc;border-radius:12px;padding:4px 10px;font-size:11px;margin:0 4px;">{e(b)}</span>' for b in (t['b1'], t['b2'], t['b3'], t['b4']))
    return page(f'''{logo(118, 46, 96)}
<div style="position:absolute;top:166px;width:100%;text-align:center;font-size:15px">{e(t['tag'])}</div>
<div style="position:absolute;top:202px;width:100%;text-align:center">{badges}</div>''')

def news(t, ver):
    items = ''.join(f'<div style="margin:9px 0;font-size:15px"><span style="color:{RED};font-weight:bold">✚</span>&nbsp; {e(x)}</div>' for x in (t['n1'], t['n2'], t['n3']))
    return page(f'''<div style="position:absolute;left:44px;top:58px;width:140px;height:140px">{ICON}</div>
<div style="position:absolute;left:214px;top:40px">
 <div style="color:{RED};font-size:14px;letter-spacing:3px;font-weight:bold">{e(t['news'])}</div>
 <div class="logo" style="font-size:{34 if len(ver) > 6 else 48}px;line-height:58px;white-space:nowrap">v{ver}</div>
 {items}
</div>''')

def p2(t):
    ph, _ = phone(436, 32, 112 * 9 // 16 + 46, 'camara', t, 8)
    return page(f'''
<div class="win" style="left:18px;top:52px;width:170px;height:150px">
 <div class="wt">OBS</div>
 <div class="game" style="left:10px;top:32px;width:150px;height:84px;border-radius:3px"></div>
 <div class="cam" style="left:16px;top:84px;width:44px;height:26px;border:1px solid #fff"></div>
 <div style="position:absolute;left:10px;bottom:8px"><span class="btn hl">⟲ {e(t['save'])}</span></div>
</div>
<div style="position:absolute;left:18px;top:214px;width:170px;text-align:center;font-size:10px;color:#aab4c0">{e(t['anyway'])}</div>
<div class="arrow" style="left:200px;top:110px">➜</div>
<div style="position:absolute;left:240px;top:86px;width:170px;text-align:center">
 <div style="width:60px;height:60px;margin:0 auto">{ICON}</div>
 <div style="font-size:11px;margin-top:8px">{e(t['saved'])} → 9:16</div>
 <div style="font-size:9.5px;color:{GREEN};margin-top:4px">{e(t['low'])}</div>
</div>
<div class="arrow" style="left:414px;top:110px">➜</div>
{ph}''')

def p3(t):
    out = ''
    for i, (lay, lab) in enumerate((('camara', t['l1']), ('centro', t['l2']), ('desenfoque', t['l3']))):
        x = 60 + i * 170
        ph, h = phone(x + 10, 18, 110, lay, t, 8)
        sel = 'hl' if i == 0 else ''
        out += ph + f'<div style="position:absolute;left:{x-20}px;top:{18+h+10}px;width:170px;text-align:center;font-size:11px"><span class="{sel}" style="padding:1px 6px">{e(lab)}</span></div>'
    return page(out)

def p4(t):
    a, h = phone(40, 22, 112, 'aitum', t)
    b, _ = phone(330, 22, 112, 'aitum', t, 8)
    b = b[:-6] + cap(t, int(h * 0.66), 8) + '</div>'
    return page(f'''{a}
<div style="position:absolute;left:40px;top:{22+h+8}px;width:112px;text-align:center;font-size:10px;color:#aab4c0">{e(t['canvas'])}</div>
<div style="position:absolute;left:176px;top:84px;width:130px;text-align:center">
 <div class="arrow" style="position:static">➜</div>
 <div style="font-size:11px;color:{GREEN};margin-top:2px">✓ {e(t['backtrack'])}</div>
 <div style="font-size:11px;margin-top:6px">{e(t['only'])}</div>
</div>
{b}
<div style="position:absolute;left:330px;top:{22+h+8}px;width:112px;text-align:center;font-size:10px;color:#aab4c0">TikTron</div>''')

def p5(t):
    ph, h = phone(32, 18, 124, 'camara', t, 10)
    sw = ''.join(f'<span style="display:inline-block;width:16px;height:16px;border-radius:3px;background:{c};margin-right:6px;{"outline:2px solid #fff" if i == 0 else ""}"></span>' for i, c in enumerate((RED, BLUE, '#d8b33a', GREEN)))
    return page(f'''{ph}
<div class="win" style="left:190px;top:40px;width:350px;height:170px">
 <div class="wt">TikTron › {e(t['aj'])}</div>
 <div style="padding:14px 6px">
  {row(t['words'], combo('5', 60), 'hl')}
  {row(t['lang'], combo(t['es'], 110))}
  {row(t['color'], sw)}
 </div>
</div>''')

def p6(t):
    rows = ''
    for nm, st, col, pr in (('Replay 21-14-03', t['st1'], GREEN, 100), ('Replay 21-42-51', t['st2'], BLUE, 42), ('Replay 21-50-10', t['st3'], GREY, 0)):
        rows += f'''<div style="display:flex;align-items:center;font-size:10.5px;padding:6px 10px;border-bottom:1px solid #2e3947">
<span style="width:150px">🎞 {e(nm)}</span><span style="width:96px;color:{col}">{e(st)}</span>
<span style="flex:1;height:8px;background:#2b3542;border-radius:4px;overflow:hidden"><span style="display:block;width:{pr}%;height:8px;background:{col}"></span></span></div>'''
    return page(f'''
<div style="position:absolute;top:10px;width:100%;text-align:center;font-weight:bold;font-size:22px;letter-spacing:4px;color:{GREEN}">{e(t['done'])}</div>
<div class="win" style="left:40px;top:46px;width:480px;height:196px">
 <div class="wt">TikTron › {e(t['clips'])}</div>
 {rows}
 <div style="position:absolute;left:10px;bottom:10px;display:flex;gap:8px"><span class="btn hl">{e(t['conv'])}</span><span class="btn">{e(t['open'])}</span><span class="btn">{e(t['see'])}</span></div>
</div>''')

if __name__ == '__main__':
    ver = sys.argv[1] if len(sys.argv) > 1 else '1.0.0-beta.1'
    for lang, t in T.items():
        pages = {'paso-1': p1(t), 'paso-2': p2(t), 'paso-3': p3(t), 'paso-4': p4(t),
                 'paso-5': p5(t), 'paso-6': p6(t), 'novedades': news(t, ver)}
        for name, h in pages.items():
            with open(os.path.join(OUT, f'{lang}-{name}.html'), 'w', encoding='utf-8') as f:
                f.write(h)
