# Builds section 1 (catalog table) of research/community-firmwares.md from the saved Hub catalog.
# Usage: /usr/bin/python3 -I research/_tools/make_catalog.py <catalog.json> <out-section.md>
import json,datetime,re,sys
from collections import Counter
d=json.load(open(sys.argv[1]));F=d['firmwares']
today=datetime.date(2026,11,13)
GEN=re.compile(r'generativ|plays itself|play themselves|plays by itself|play by themselves|by themselves|self-playing|chance arp|mutat|wander|turing|marbles|plays it while|starts playing|composes|writes a|grids|tb-3po|morph journey|let it play|breed|answers|euclid|generator|evolv',re.I)
PORT=re.compile(r'ported|emulat|port of|lsdj|genesis|mega drive|c64|sid chip|commodore|doom|setbfree|kr-106|dexed|game boy|ym2612|juno-60 factory|elka synthex|cs-80|prophet-600|jp-8000|protracker|fasttracker|speak & spell',re.I)
OVR={'zp12':'drum','fm1sid':'port','j6':'synth','etch':'synth','gator':'synth','chipbox':'port','waveloop':'sequencer',
 'purplemonkey':'other (game/toy)','flyfish':'other (game/toy)','bytemania':'synth','noizdemons':'synth','drumlab':'drum',
 'veffbox':'synth','vector37':'synth','jiant':'sequencer','fmfam':'sequencer','tack':'drum','elixir':'drum','hortator':'drum',
 'choppah':'drum','coralflower':'synth (chords)','blop':'synth (chords)','ghoulbox':'sequencer','vesper':'synth','arctic':'synth',
 'waveloop':'sequencer','satie1':'generative','min1':'generative','x0x':'sequencer','x0xrmx':'sequencer','nauclerus':'sequencer',
 'mutable':'generative','perf1':'generative','dark1':'generative','dub':'generative','jam':'generative','berlinan':'generative',
 'fm1dock':'utility','dinghy':'utility (base)','midimon':'utility','audiorouter':'utility','ctl':'utility','remotefm1':'utility',
 'vibe-link':'utility','keystepone':'utility','dubbox':'utility','morpheus':'sequencer','artihive':'synth','frasil':'generative',
 'deepfield':'generative','caravel':'synth','tonitor':'generative','modelar':'generative','jamtrack':'sequencer','polly':'sequencer',
 'cord':'sequencer','karma':'sequencer','kriechstrom':'sequencer','loomfm1':'sequencer','coqui':'sequencer','fizz':'sequencer',
 'mikufm':'synth','gammawave':'sequencer','assid':'generative','atek303':'generative','clatter':'generative','kittenrack':'synth (modular)',
 'patchwerk':'synth (modular)','matryoshka':'synth (modular)','wanderer':'synth','penumbra':'synth','ombak':'generative','grimm':'generative',
 'hyp1':'generative','mightyarp':'generative','tessera':'generative','manifold':'generative','zen':'generative','paperlagoon':'generative',
 'unholy':'generative','bunker':'generative','drift':'generative','aisling':'generative','nachtfahrt':'generative','amb':'generative',
 'tuna':'generative','sill':'generative','daurade':'generative','sardine':'generative','makohai':'generative','maku':'generative',
 'pocketband':'generative','niagara':'synth','arcturus':'generative','dark1':'generative'}
def kind(f): return f['kind'] if isinstance(f['kind'],str) else '+'.join(f['kind'])
def cat(f):
    if f['id'] in OVR: return OVR[f['id']]
    k=kind(f); w=f['what']
    if GEN.search(w): return 'generative'
    if PORT.search(w): return 'port'
    if k=='drums': return 'drum'
    if k in('groove','tracker','groove+dev'): return 'sequencer'
    if k=='other': return 'other (game/toy)'
    if k=='chords': return 'synth (chords)'
    return 'synth'
def act(f):
    try: dt=datetime.date.fromisoformat(f['date'][:10])
    except Exception: return '?'
    n=(today-dt).days
    return f"yes ({n}d)" if n<=14 else (f"recent ({n}d)" if n<=35 else f"quiet ({n}d)")
def esc(s): return str(s).replace('|','/').replace('\n',' ')
rows=sorted(F,key=lambda f:(cat(f).split()[0]!='generative',cat(f),f['name'].lower()))
cc=Counter(cat(f) for f in F)
L=[]
L.append("## 1. Catalog of all Hub firmwares\n")
L.append(f"Source: The Firmware Hub's live catalog, `https://thefirmwarehub.com/catalog.json` (Hub timestamp {d['updated']}), saved read-only at `vendor/community/_hub-catalog/catalog-2026-11-13.json` (rebuild this table with `research/_tools/make_catalog.py`). The list itself is CC-BY-4.0 (\"Firmware list: The Firmware Hub - https://thefirmwarehub.com\"); card texts belong to each maker. The Hub asks that its catalog be read at most once a day.\n")
L.append(f"**{len(F)} firmwares on the Hub** (plus 3 more only in the emulator's own list: April OS, FM-1 Doom, SLOOP ALG; see the end of this section). The emulator's `web/firmwares.json` runs 158 of them.\n")
L.append("How to read the columns:\n- **Category** is ours (generative / sequencer / drum / synth / utility / port / other), from the Hub's description, its `ambient` flag and a hand check. \"Generative\" = it plays itself, or generates/mutates parts as its main idea. Grooveboxes with a dice button or Grids drums are listed as sequencer/drum but still covered in the deep dives.\n- **Active?** comes from the date of the latest release the Hub has: yes = released in the last 14 days, recent = 15-35 days, quiet = older. The whole scene is only about two months old (the SDK went public in early autumn 2026), so almost everything is active.\n- **Base** = what the Hub says it is built on (a fork, or a base such as Dinghy).\n- Stars and installs are the Hub's figures for today.\n")
L.append("Counts by our category: "+", ".join(f"{k} {v}" for k,v in sorted(cc.items(),key=lambda x:-x[1]))+".\n")
L.append("| # | Name | Author | Repo | License | Category (Hub kind) | Base | Stars | Installs | Ver / date | Active? | What it is |")
L.append("|---|---|---|---|---|---|---|---|---|---|---|---|")
for i,f in enumerate(rows,1):
    b=','.join(x if isinstance(x,str) else json.dumps(x) for x in f['base']) if f['base'] else ''
    L.append(f"| {i} | {esc(f['name'])} | {esc(f['author'])} | [{f['repo']}](https://github.com/{f['repo']}) | {esc(f['lic'])} | {cat(f)} ({kind(f)}{', ambient' if f['ambient'] else ''}) | {b} | {f['stars']} | {f.get('installs') if f.get('installs') is not None else ''} | {esc(f['version'])} / {f['date'][:10] if f['date'] else ''} | {act(f)} | {esc(f['what'])} |")
L.append("\nNot on the Hub but in the emulator's own list (`vendor/fm1-emu/web/firmwares-own.json`):\n")
L.append("| Name | Author | Repo | License | Category | What it is |\n|---|---|---|---|---|---|")
L.append("| April OS | beashoko | [beashoko/april-os](https://github.com/beashoko/april-os) | MIT (installer only; firmware source not published) | synth (sampler) | Casio SK-1 style sampler. |")
L.append("| FM-1 Doom | zvenson | [zvenson/fm1doom](https://github.com/zvenson/fm1doom) | GPL-3.0 | port (game) | Doom on the FM-1, one FreeDM arena. |")
L.append("| SLOOP ALG | shaw-core | [shaw-core/Sloop_ALG02](https://github.com/shaw-core/Sloop_ALG02) | none stated (SLOOP fork, so GPL-3.0 inherited) | sequencer | SLOOP test build with extra FM algorithms. |")
L.append("\nLicense picture: "+", ".join(f"{k or 'none stated'} {v}" for k,v in Counter(f['lic'] for f in F).most_common())+". Almost everything is GPL-3.0, so Murmuration will almost certainly be GPL-3.0 too if it borrows code from any of these. MPL-2.0 (mostly Charles Vestal's and Quixotic7's) is file-level copyleft: borrowed files stay MPL, our own files can be anything.\n")
open(sys.argv[2],'w').write('\n'.join(L)+'\n')
print(cc); print([f['id'] for f in rows if cat(f)=='generative'])
