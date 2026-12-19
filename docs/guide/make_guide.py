"""The guide shipped in the console zip: one HTML file, English and Brazilian Portuguese, pictures inside.
Usage: python docs/guide/make_guide.py <output.html> [version]
img/: real Studio screens (preview bench, modes g, g3, g6) and the project's console drawings.
In the texts, the character ¦ stands for a backslash."""
import base64, os, re, sys
H = os.path.dirname(os.path.abspath(__file__))
OUT, VER = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else '1.4.3')
L = 'en'
def t(en, pt): return en if L == 'en' else pt
def src(n): return 'data:image/webp;base64,' + base64.b64encode(open(os.path.join(H, 'img', n + '.webp'), 'rb').read()).decode()
def img(n, alt, cls=''): return f'<img class="{cls}" src="{src(n)}" alt="{alt}">'
def shot(n, alt): return img(n + '_' + L, alt, 'shot')
def k(s): return '<kbd>' + s + '</kbd>'
def keys(*a): return '<span class="combo">' + '<i>+</i>'.join(k(x) for x in a) + '</span>'

# Key art: Kenney input prompts (CC0), redrawn
MOUSE = '<svg viewBox="12 8 40 48" class="ic"><path d="M34 10h10q5 .5 5 5v10H38v-6q0-4.5-4-5.65zM32 16q3 0 3 3v8q0 3-3 3t-3-3v-8q0-3 3-3M15 28h11.1q.9 5 5.9 5t5.95-5H49v9.5Q48 53 32 54 16 53 15 37.5zM20 10h10v3.35Q26 14.5 26 19v6H15V15q0-4.5 5-5"/></svg>'
KEYB = '<svg viewBox="4 24 56 36" class="ic"><path fill-rule="evenodd" d="M16 28h32q8 0 8 8v12q0 8-8 8H16q-8 0-8-8V36q0-8 8-8zM15 35h6v6h-6zM24 35h6v6h-6zM33 35h6v6h-6zM42 35h6v6h-6zM15 44h6v6h-6zM24 44h15v6H24zM42 44h6v6h-6z"/></svg>'
def ico(p): return f'<svg viewBox="0 0 24 24" class="li">{p}</svg>'
I_PC = ico('<path d="M3 4h18v12H3zM9 20h6M12 16v4"/>')
I_FIND = ico('<circle cx="10" cy="10" r="6"/><path d="M15 15l6 6"/>')
I_DOWN = ico('<path d="M12 3v12M7 10l5 5 5-5M4 20h16"/>')
I_POWER = ico('<path d="M12 3v9M6.5 6.5a8 8 0 1 0 11 0"/>')
I_BOX = ico('<path d="M3 9l2-5h14l2 5v11H3zM3 9h18"/>')

def pins(ps): return ''.join(f'<b class="pin" style="left:{x}%;top:{y}%">{i + 1}</b>' for i, (x, y) in enumerate(ps))
def legend(items): return '<ol class="legend">' + ''.join(f'<li><b>{a}</b><span>{b}</span></li>' for a, b in items) + '</ol>'

# Socket centres and picture heights, 560 px wide pictures (same numbers as _design_refs/console_art/sockets.py)
SOCK = {'slim_front': (181, [(492, 144), (437, 144)]), 'slim_back': (178, [(442, 88), (442, 112), (442, 137)]),
        'e_front': (149, [(513, 113), (464, 113)]), 'e_back': (147, [(428, 82), (428, 108)]),
        'fat_front': (190, [(482, 148), (429, 148)]), 'fat_back': (188, [(507, 141)])}
def art(n, cap):
    h, ps = SOCK[n]
    d = ''.join(f'<b class="usb" style="left:{x / 5.6:.1f}%;top:{100 * y / h:.1f}%"></b>' for x, y in ps)
    return f'<figure class="art"><div class="rel">{img(n, cap)}{d}</div><figcaption>{cap}</figcaption></figure>'
def player(n, inner): return f'<div class="pl"><em>{t("Player", "Jogador")} {n}</em><div>{inner}</div></div>'

def section():
    fr, bk = t('front', 'frente'), t('back', 'atrás')
    pad = img('pad', t('Controller', 'Controle'), 'padimg')
    frow = [('F1 F2', t('Smoothing', 'Suavização'), ''), ('F3 F4', t('Anti-deadzone, vertical', 'Antizona morta, vertical'), ''),
            ('F5 F6', t('Sensitivity', 'Sensibilidade'), 'hot'), ('F7 F8', t('Anti-deadzone, horizontal', 'Antizona morta, horizontal'), ''),
            ('F9', t('Save game profile (hold)', 'Salvar perfil do jogo (segurar)'), 'g'), ('F10 F11', t('Dead zone', 'Zona morta'), ''),
            ('F12', t('Find camera (hold)', 'Procurar câmera (segurar)'), 'g')]
    fk = ''.join(f'<div class="fk {c}" style="flex:{len(a.split())}"><div>{"".join(k(x) for x in a.split())}</div><span>{b}</span></div>' for a, b, c in frow)
    return f'''
<header class="hero">
 <div class="brand">{img('logo', 'X360Remap', 'logo')}<span>X360Remap {VER}</span></div>
 <h1>{t('Keyboard and mouse on your Xbox 360', 'Teclado e mouse no seu Xbox 360')}</h1>
 <p class="lead">{t('From the zip to your first game, in 4 steps.', 'Do zip ao primeiro jogo, em 4 passos.')}</p>
 <nav class="steps">
  <a href="#{L}1"><b>1</b>{t('Install', 'Instalar')}</a><a href="#{L}2"><b>2</b>{t('Plug in', 'Conectar')}</a><a href="#{L}3"><b>3</b>{t('Set your keys', 'Escolher as teclas')}</a><a href="#{L}4"><b>4</b>{t('Play', 'Jogar')}</a>
 </nav>
 <p class="offline"><b>{t('Offline only.', 'Somente offline.')}</b> {t('Never play online against others with X360Remap. A modified console on Xbox Live can be banned.', 'Nunca jogue online contra outras pessoas com o X360Remap. Um console modificado na Xbox Live pode ser banido.')}</p>
</header>

<h2 id="{L}1"><b>1</b>{t('Install', 'Instalar')}</h2>
<ul class="need">
 <li>{t('RGH or JTAG console', 'Console RGH ou JTAG')}</li><li>Aurora + DashLaunch</li><li><code>xbdm.xex</code> {t('loaded', 'carregado')}</li><li>{t('No hiddriver360 at the same time', 'Sem hiddriver360 ao mesmo tempo')}</li>
</ul>
<h3>{t('Easiest: from your PC', 'Mais fácil: pelo PC')}</h3>
<p>{t('Download <b>X360Remap Studio for Windows</b> from the same page as this zip and open it, with the console on in Aurora and on the same network. The wizard guides you, one button per step.', 'Baixe o <b>X360Remap Studio para Windows</b> na mesma página deste zip e abra-o, com o console ligado no Aurora e na mesma rede. O assistente guia você, um botão por etapa.')}</p>
<ol class="flow">
 <li>{I_FIND}<span>{t('Find the console', 'Encontrar o console')}</span></li><li>{I_DOWN}<span>{t('Install X360Remap', 'Instalar o X360Remap')}</span></li><li>{I_PC}<span>{t('Load it at start', 'Carregar na inicialização')}</span></li><li>{I_BOX}<span>{t('Add the Studio to Aurora', 'Pôr o Studio no Aurora')}</span></li><li>{I_POWER}<span>{t('Restart', 'Reiniciar')}</span></li>
</ol>
<h3>{t('Or by hand, from this zip', 'Ou manualmente, com este zip')}</h3>
<div class="copy">
 <div class="box"><em>{t('This zip', 'Este zip')}</em><code>X360Remap.xex</code><code>X360RemapStudio¦</code></div>
 <div class="arrow"><span>FTP</span></div>
 <div class="box con"><em>{t('Console hard drive', 'Disco rígido do console')}</em><code>HDD:¦X360Remap.xex</code><code>HDD:¦X360RemapStudio¦</code></div>
</div>
<ol class="plain">
 <li>{t('Keep a copy of <code>launch.ini</code>, then add this line under <code>[Plugins]</code>, on a free number:', 'Guarde uma cópia do <code>launch.ini</code> e adicione esta linha em <code>[Plugins]</code>, em um número livre:')}<pre>plugin2 = Hdd:¦X360Remap.xex</pre></li>
 <li>{t('In Aurora, add the folder <code>HDD:¦X360RemapStudio</code> to your applications.', 'No Aurora, adicione a pasta <code>HDD:¦X360RemapStudio</code> aos seus aplicativos.')}</li>
 <li>{t('Turn the console off, then on.', 'Desligue o console e ligue de novo.')}</li>
</ol>
<div class="cover">
 {img('cover', t('Cover of the Studio in Aurora', 'Capa do Studio no Aurora'))}
 <div><h3>{t('Put the cover on the tile', 'Colocar a capa no bloco')}</h3>
 <p>{t('<b>From the PC:</b> File &gt; Studio cover in Aurora, then restart Aurora.', '<b>Pelo PC:</b> Arquivo &gt; Capa do Studio no Aurora, depois reinicie o Aurora.')}</p>
 <details><summary>{t('By hand, over FTP', 'Manualmente, por FTP')}</summary><p>{t('Open <code>/Game/Data/GameData/</code>. The folder of the Studio is <code>00000000_</code> and a number; if there are several, take the one made when you added the Studio. Keep a copy of its <code>GC00000000.asset</code>, then replace it with the one in <code>Aurora_cover</code> and restart Aurora.', 'Abra <code>/Game/Data/GameData/</code>. A pasta do Studio é <code>00000000_</code> e um número; se houver várias, é a que foi criada quando você adicionou o Studio. Guarde uma cópia do <code>GC00000000.asset</code> dela, substitua pelo que está em <code>Aurora_cover</code> e reinicie o Aurora.')}</p></details></div>
</div>

<h2 id="{L}2"><b>2</b>{t('Plug in the keyboard and mouse', 'Conectar o teclado e o mouse')}</h2>
<p>{t('Use the USB ports marked in green. On a Slim, start with the two front ports.', 'Use as portas USB marcadas em verde. No Slim, comece pelas duas portas da frente.')}</p>
<div class="arts">{art('slim_front', 'Slim, ' + fr)}{art('e_front', 'E, ' + fr)}{art('fat_front', 'Phat, ' + fr)}{art('slim_back', 'Slim, ' + bk)}{art('e_back', 'E, ' + bk)}{art('fat_back', 'Phat, ' + bk)}</div>
<div class="two">
 <div class="card"><h3>{t('Plugged in while the console is on', 'Conectado com o console ligado')}</h3><div class="time"><i class="full"></i></div><p>{t('Ready at once.', 'Pronto na hora.')}</p></div>
 <div class="card"><h3>{t('Already plugged in at power-on', 'Já conectado ao ligar')}</h3><div class="time"><i class="wait">40 s</i><i class="full"></i></div><p>{t('Wait about 40 seconds: it comes back by itself. Behind a USB hub, unplug it and plug it back in.', 'Espere cerca de 40 segundos: ele volta sozinho. Se estiver em um hub USB, desconecte e conecte de novo.')}</p></div>
</div>

<h2 id="{L}3"><b>3</b>{t('Set your keys in the Studio', 'Escolher as teclas no Studio')}</h2>
<p>{t('Start <b>X360Remap Studio</b> from Aurora. Everything is on the first page.', 'Abra o <b>X360Remap Studio</b> pelo Aurora. Está tudo na primeira página.')}</p>
<div class="rel">{shot('remap', t('Remap page of the Studio', 'Página Remap do Studio'))}{pins([(40.5, 16), (1.6, 32.3), (73.2, 31), (33, 87.2)])}</div>
{legend([(t('Green dot', 'Ponto verde'), t('The device is seen. Red: unplug it and plug it back in.', 'O dispositivo foi visto. Vermelho: desconecte e conecte de novo.')),
 (t('Wizard', 'Assistente'), t('It asks for the 21 buttons one by one. Or click one cell to change one key.', 'Ele pede os 21 botões, um por um. Ou clique em uma célula para trocar só uma tecla.')),
 ('Mouse', t('Its buttons, then the sensitivity. Start in the middle.', 'Os botões e depois a sensibilidade. Comece pelo meio.')),
 (t('Measure the mouse', 'Medir o mouse'), t('Once per mouse, with an A4 sheet.', 'Uma vez por mouse, com uma folha A4.'))])}
<div class="side">{shot('measure', t('Measuring the mouse on an A4 sheet', 'Medição do mouse em uma folha A4'))}
 <div><h3>{t('Why measure?', 'Por que medir?')}</h3><p>{t('Slide the mouse 21 cm along the sheet. The same sensitivity then feels the same with any mouse.', 'Deslize o mouse por 21 cm na folha. Assim, a mesma sensibilidade dá a mesma sensação em qualquer mouse.')}</p></div></div>

<h2 id="{L}4"><b>4</b>{t('Play', 'Jogar')}</h2>
<p>{t('Leave the Studio and start a game: your settings are already on. To give one game its own settings, open <b>Games</b>.', 'Saia do Studio e abra um jogo: seus ajustes já estão ativos. Para dar ajustes próprios a um jogo, abra <b>Jogos</b>.')}</p>
<div class="two">
 <figure>{shot('games', t('Your games as covers', 'Seus jogos em capas'))}<figcaption>{t('Left / right or the wheel to browse, ', 'Esquerda / direita ou a roda para navegar, ')}{k('A')}{t(' to open, ', ' para abrir, ')}{k('B')}{t(' to go back.', ' para voltar.')}</figcaption></figure>
 <figure>{shot('game', t('The page of one game', 'A página de um jogo'))}<figcaption>{t('Keys, mouse and direct aim of this game only. They turn on when it starts.', 'Teclas, mouse e mira direta só deste jogo. São ativados quando ele começa.')}</figcaption></figure>
</div>

<h2>{t('Keys while you play', 'Teclas durante o jogo')}</h2>
<div class="frow">{fk}</div>
<p class="note">{t('In a pair, the first key lowers the value and the second raises it.', 'Em cada par, a primeira tecla diminui o valor e a segunda aumenta.')}</p>
<div class="side"><figure>{img('overlay', t('Keys drawn over the game', 'Teclas desenhadas sobre o jogo'), 'shot')}<figcaption>{t('The input help, over the game', 'A ajuda de comandos, sobre o jogo')}</figcaption></figure>
<ul class="klist">
 <li>{keys('Win')}<span>{t('Input help', 'Ajuda de comandos')}</span></li><li>{keys('Win', 'I')}<span>{t('FPS and temperatures', 'FPS e temperaturas')}</span></li>
 <li>{keys('Win', 'Shift', 'D')}<span>{t('Direct aim off / on', 'Mira direta desligada / ligada')}</span></li><li>{keys('Win', 'Shift', 'R')}<span>{t('Reload the settings', 'Recarregar os ajustes')}</span></li>
 <li>{keys('Win', 'Shift', 'X')}<span>{t('Pause X360Remap', 'Pausar o X360Remap')}</span></li></ul></div>

<h2>{t('Who is player 1?', 'Quem é o jogador 1?')}</h2>
<div class="three">
 <div class="card"><h3>{t('Separate', 'Separados')} <small>{t('default', 'padrão')}</small></h3>{player(1, KEYB + MOUSE)}{player(2, pad)}<p>{t('Split screen, two people.', 'Tela dividida, duas pessoas.')}</p></div>
 <div class="card"><h3>{t('Merged', 'Juntos')}</h3>{player(1, KEYB + MOUSE + pad)}<p>{t('One person with everything.', 'Uma pessoa com tudo.')}</p><p>{keys('Scroll Lock')}</p></div>
 <div class="card"><h3>{t('Swapped', 'Trocados')}</h3>{player(1, pad)}{player(2, KEYB + MOUSE)}<p>{t('The controller goes first.', 'O controle vem primeiro.')}</p><p>{keys('Win', 'Shift', 'S')}</p></div>
</div>
<p class="note">{t('Press the same keys again to go back. The choice is kept.', 'Pressione as mesmas teclas de novo para voltar. A escolha fica salva.')}</p>

<h2>{t('Direct aim: the mouse like on PC', 'Mira direta: o mouse como no PC')}</h2>
<div class="two">
 <div class="card"><h3>{t('Without direct aim', 'Sem mira direta')}</h3><div class="chain">{MOUSE}<i></i><svg viewBox="0 0 60 60" class="stick"><circle cx="30" cy="30" r="26"/><circle cx="47" cy="30" r="9" class="dot"/></svg><i></i><span>{t('Camera', 'Câmera')}</span></div><p>{t('The mouse plays the right stick, so the game limits the turning speed.', 'O mouse faz o papel do analógico direito, então o jogo limita a velocidade de giro.')}</p></div>
 <div class="card on"><h3>{t('With direct aim', 'Com mira direta')}</h3><div class="chain">{MOUSE}<i class="long"></i><span>{t('Camera', 'Câmera')}</span></div><p>{t('The mouse turns the camera itself: no stick limit.', 'O mouse gira a própria câmera: sem o limite do analógico.')}</p></div>
</div>
<h3>{t('Your game is not supported yet? Search its camera', 'Seu jogo ainda não é compatível? Procure a câmera dele')}</h3>
<ol class="flow keysflow"><li>{keys('F12')}<span>{t('Hold it, in normal gameplay', 'Segure, durante o jogo normal')}</span></li><li>{keys('Backspace')}<span>{t('Wrong? Try the next one', 'Errado? Teste a próxima')}</span></li><li>{keys('F12')}<span>{t('Right? Tap to keep it', 'Certo? Toque para guardar')}</span></li></ol>
<details><summary>{t('Games with direct aim built in', 'Jogos que já têm mira direta')}</summary><p>{t('Call of Duty 3, 4, World at War, MW2, MW3 and Advanced Warfare, and 29 more entries: Metro 2033 and Last Light, Crackdown 2, Far Cry Instincts Predator, Dead Rising 2, Just Cause, Minecraft, The Orange Box, Saints Row 2 and others. Each entry is for one version of the game.', 'Call of Duty 3, 4, World at War, MW2, MW3 e Advanced Warfare, e mais 29 entradas: Metro 2033 e Last Light, Crackdown 2, Far Cry Instincts Predator, Dead Rising 2, Just Cause, Minecraft, The Orange Box, Saints Row 2 e outros. Cada entrada vale para uma versão do jogo.')}</p><p>{t('The Studio on the PC can also search in the Xenia emulator. If you agree, it shares the lines you find; a line is confirmed once 5 players have it.', 'O Studio do PC também pode procurar no emulador Xenia. Se você aceitar, ele compartilha as linhas que você encontrar; uma linha é confirmada quando 5 jogadores a têm.')}</p></details>

<h2>{t('Something wrong?', 'Algo deu errado?')}</h2>
<div class="three">
 <div class="card"><h3><i class="led"></i>{t('Red dot', 'Ponto vermelho')}</h3><p>{t('The device is not seen. Unplug it and plug it back in, without a hub.', 'O dispositivo não foi visto. Desconecte e conecte de novo, sem hub.')}</p></div>
 <div class="card"><h3><i class="led"></i>{t('Plugin silent', 'Plugin silencioso')}</h3><p>{t('Check the line in <code>launch.ini</code>, or on the PC: File &gt; Install &amp; repair.', 'Confira a linha no <code>launch.ini</code> ou, no PC: Arquivo &gt; Instalação e reparo.')}</p></div>
 <div class="card"><h3>{I_POWER}{t('Frozen', 'Travou')}</h3><p>{t('Turn the console off and on, then in the Studio: How it works &gt; Troubleshooting &gt; Send a report.', 'Desligue e ligue o console e, no Studio: Como funciona &gt; Solução de problemas &gt; Enviar um relatório.')}</p></div>
</div>
<details><summary>{t('Known issues', 'Problemas conhecidos')}</summary><ul>
 <li>{t('The drawing over the game can shake in some games.', 'O desenho sobre o jogo pode tremer em alguns jogos.')}</li>
 <li>{t('Leaving some games with Aurora Home can freeze the picture. Turn the console off and on.', 'Sair de alguns jogos pelo Aurora Home pode travar a imagem. Desligue e ligue o console.')}</li>
 <li>{t('A controller moved to player 2 does not vibrate, and its light still shows player 1.', 'Um controle passado para o jogador 2 não vibra, e a luz continua no jogador 1.')}</li>
 <li>{t('Still open: ', 'Ainda em aberto: ')}<a href="https://github.com/HB-Agadir/X360Remap/issues/5">{t('Wi-Fi not found on some consoles', 'Wi-Fi não encontrado em alguns consoles')}</a>, <a href="https://github.com/HB-Agadir/X360Remap/issues/6">{t('some mice that do not move', 'alguns mouses que não se movem')}</a>.</li></ul></details>
<details><summary>{t('Good to know', 'Bom saber')}</summary><ul>
 <li>{t('A USB controller can be remapped too, with macros of up to 64 steps: Remap page, controller icon.', 'Um controle USB também pode ser remapeado, com macros de até 64 passos: página Remap, ícone do controle.')}</li>
 <li>{t('Coming from 1.3: your settings are kept. Replace the plugin and the Studio together.', 'Vindo da 1.3: seus ajustes são mantidos. Substitua o plugin e o Studio juntos.')}</li>
 <li>{t('Some antivirus programs may flag the Windows Studio, because it is new and unsigned. The source code is public.', 'Alguns antivírus podem acusar o Studio para Windows, porque ele é novo e não é assinado. O código-fonte é público.')}</li></ul></details>
<details><summary>{t('Files for advanced users', 'Arquivos para usuários avançados')}</summary><ul>
 <li>{t('All in <code>HDD:¦X360RemapStudio¦</code>. Your settings: <code>X360Remap.json</code>.', 'Todos em <code>HDD:¦X360RemapStudio¦</code>. Seus ajustes: <code>X360Remap.json</code>.')}</li>
 <li>{t('Logs to attach to a message: <code>X360Remap_plugin.log</code>, <code>X360Remap_plugin_previous.log</code> (before the last restart, kept once) and <code>X360Remap_studio.log</code>.', 'Registros para anexar a uma mensagem: <code>X360Remap_plugin.log</code>, <code>X360Remap_plugin_previous.log</code> (antes do último reinício, guardado uma vez) e <code>X360Remap_studio.log</code>.')}</li>
 <li>{t('An empty <code>usb_port_reset.txt</code> turns off the USB restart at power-on. USB drives and the Wi-Fi card are never restarted.', 'Um arquivo vazio <code>usb_port_reset.txt</code> desliga o reinício USB ao ligar. Unidades USB e a placa Wi-Fi nunca são reiniciadas.')}</li>
 <li>{t(f'The plugin and the Studio must both show {VER}: see the Support page.', f'O plugin e o Studio devem mostrar {VER}: veja a página Apoiar.')}</li></ul></details>

<footer><p>{t('Free, built in spare time, tested on a real console. Tell us your console, your game and what worked.', 'Gratuito, feito no tempo livre, testado em um console real. Conte qual é o seu console, o jogo e o que funcionou.')}</p>
<a class="btn" href="https://github.com/HB-Agadir/X360Remap/releases">{t('Releases and discussion', 'Versões e discussão')}</a><a class="btn alt" href="https://ko-fi.com/x360remap">{t('Support on Ko-fi', 'Apoiar no Ko-fi')}</a>
<p class="note">{t('A fork of hiddriver360 by EinTim23, GPL v3.', 'Um fork do hiddriver360 de EinTim23, GPL v3.')}</p></footer>'''

body = {}
for L in ('en', 'pt'): body[L] = section().replace('¦', '\\')
for tag in ('<h2', '<h3', '<li', '<kbd', '<img', '<code', 'href=', '<details'): assert body['en'].count(tag) == body['pt'].count(tag), tag
# pictures without text are stored once; the script copies them into the other places
for f in sorted(os.listdir(os.path.join(H, 'img'))):
    n = f[:-5]
    if n.endswith(('_en', '_pt')): continue
    a = f'src="{src(n)}"'
    body['en'] = body['en'].replace(a, f'data-id="{n}" {a}', 1)
    head, tail = body['en'].split(a, 1)
    body['en'] = head + a + tail.replace(a, f'data-same="{n}"')
    body['pt'] = body['pt'].replace(a, f'data-same="{n}"')
CSS = open(os.path.join(H, 'guide.css'), encoding='utf8').read()
page = f'''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>X360Remap {VER}</title><style>{CSS}</style></head>
<body><div class="lang"><button id="b-en" class="on" onclick="show('en')">English</button><button id="b-pt" onclick="show('pt')">Português (BR)</button></div>
<main><section id="en" class="on" lang="en">{body['en']}</section><section id="pt" lang="pt-BR">{body['pt']}</section></main>
<script>
document.querySelectorAll('[data-same]').forEach(function(i){{i.src=document.querySelector('[data-id="'+i.dataset.same+'"]').src}});
function show(l){{['en','pt'].forEach(function(x){{document.getElementById(x).classList.toggle('on',x===l);document.getElementById('b-'+x).classList.toggle('on',x===l)}});document.documentElement.lang=l==='pt'?'pt-BR':'en';try{{localStorage.setItem('x360remap_lang',l)}}catch(e){{}}}}
var s=null;try{{s=localStorage.getItem('x360remap_lang')}}catch(e){{}}
if(s==='pt'||(s!=='en'&&/^pt/i.test(navigator.language)))show('pt');
</script></body></html>
'''
open(OUT, 'w', encoding='utf8', newline='\n').write(page)
print(OUT, len(page) // 1024, 'KB')
