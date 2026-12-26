# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
# Builds the target list from OpenNGC (CC-BY-SA 4.0): every Messier and Caldwell object plus well-known extras.
import os; os.chdir(os.path.dirname(os.path.abspath(__file__)))  # so the paths below work from anywhere
import re,math,json,sys
from pyongc.ongc import Dso
CAL="188,40,4236,7023,IC342,6543,2403,559,C9,663,7635,6946,457,869,6826,7243,147,185,IC5146,7000,4449,7662,891,1275,2419,4244,6888,752,5005,7331,IC405,4631,6992,6960,4889,4559,6885,4565,2392,3626,C41,7006,7814,7479,5248,2261,6934,2775,2237,2244,IC1613,4697,3115,2506,7009,246,6822,2360,3242,4038,4039,247,7293,2362,253,5694,1097,6729,6302,300,2477,55,1851,3132,6124,6231,5128,6541,3201,5139,6352,6193,4945,5286,IC2391,6397,1261,5823,6087,2867,3532,3372,6752,4755,6025,2516,3766,4609,C99,IC2944,6744,IC2602,2070,362,4833,104,6101,4372,3195".split(',')
assert len(CAL)==109
FIX={'C9':('Sh2-155',22.95,62.62,'N',None),'C41':('Hyades',4.448,15.87,'C',.5),'C99':('Coalsack',12.52,-63.0,'N',None)}
EX="IC434,NGC2024,IC443,NGC1499,IC1805,IC1848,NGC281,NGC2264,IC1396,NGC7380,IC5070,NGC292,ESO056-115,NGC6334,NGC6357,NGC1365,IC4604,NGC6188,NGC2903,NGC2359,NGC7789,NGC1333,NGC2174,NGC7822,IC410,IC2118,NGC6823,IC1318,NGC1977,IC2177,NGC3324,NGC3576,NGC6559,IC4628,NGC2467,NGC5907,NGC4490,NGC3628,NGC2841,NGC3344,NGC1316,NGC1232,NGC1313,NGC1566,NGC3521,NGC2683,NGC1514,NGC1501,NGC6781,NGC1435,NGC1788,NGC1931,NGC2170,NGC4216,NGC4725,NGC5033,NGC1055,NGC6726,NGC6820,NGC884,NGC4236,NGC2683,NGC6543,NGC3184,NGC2146,NGC1023,NGC925,NGC6503,NGC1783,NGC2214,NGC2243,NGC2451,NGC2671,NGC2972,NGC6005,NGC6216,NGC6253,NGC6318,NGC6528,NGC6603,NGC7410".split(',')
old=[tuple(x) for x in json.load(open('dsonames.json'))]
nm={re.sub(' ','',i):(n,p) for i,n,p in old}
NAMES={'M4':'M4 near Antares','NGC3372':'Carina Nebula','IC342':'Hidden Galaxy','NGC6543':"Cat's Eye",'IC5146':'Cocoon Nebula','NGC2392':'Eskimo Nebula','NGC2261':'Hubble Variable','NGC3115':'Spindle Galaxy','NGC7009':'Saturn Nebula','NGC246':'Skull Nebula','NGC6822':"Barnard's Galaxy",'NGC3242':'Ghost of Jupiter','NGC4038':'Antennae','NGC4039':'Antennae (south)','NGC6302':'Bug Nebula','NGC6231':'N. Jewel Box','NGC4945':'NGC 4945','IC405':'Flaming Star','NGC7662':'Blue Snowball','NGC6826':'Blinking Planet','NGC2362':'Tau CMa Cluster','NGC1275':'Perseus A','NGC2174':'Monkey Head','IC410':'Tadpoles','IC2118':'Witch Head','NGC1977':'Running Man','IC2177':'Seagull','IC4628':'Prawn Nebula','NGC5907':'Splinter Galaxy','NGC4490':'Cocoon Galaxy','NGC3628':'Hamburger','NGC1316':'Fornax A','NGC1435':'Merope Nebula','NGC1514':'Crystal Ball','NGC884':'Double Cluster E','NGC2467':'Skull & Crossbones','NGC6334':"Cat's Paw",'NGC2359':"Thor's Helmet",'NGC7789':"Caroline's Rose",'M24':'Sagittarius Cloud','M83':'S. Pinwheel','M61':'M61 galaxy','M109':'Vacuum Cleaner','M102':'Spindle (M102)','M108':'Surfboard','M76':'Little Dumbbell','M43':"De Mairan's",'M99':'Coma Pinwheel','M100':'Mirror Galaxy','M110':'Andromeda sat.','M32':'Andromeda sat.','M40':'Winnecke 4','M73':'M73 star group','M39':'M39 cluster','M34':'Spiral Cluster','M41':'Little Beehive','M47':'M47 cluster','M55':'Summer Rose','M67':'King Cobra','M71':'Angelfish','M93':'Butterfly (M93)','M18':'Black Swan','M21':"Webb's Cross",'M25':'M25 cluster','M23':'M23 cluster','M36':'Pinwheel Cluster','M38':'Starfish','M29':'Cooling Tower','M48':'M48 cluster','M50':'Heart Cluster','M58':'M58 galaxy','M77':'Squid Galaxy','M85':'M85 galaxy','M88':'M88 galaxy','M90':'M90 galaxy','M94':"Cat's Eye Galaxy",'M95':'M95 galaxy','M96':'M96 galaxy','M105':'M105 galaxy','M98':'M98 galaxy','M66':'Leo Triplet','M84':"Markarian's",'M87':'Virgo A','M49':'M49 galaxy','M104':'Sombrero','NGC2070':'Tarantula','NGC2237':'Rosette','NGC2244':'Rosette Cluster','NGC6193':'NGC 6193','NGC6188':'Fighting Dragons','NGC6744':'Milky Way twin','NGC1097':'NGC 1097','NGC7023':'Iris Nebula','IC2391':'Omicron Velorum','NGC2477':'Termite Hole','NGC6397':'NGC 6397','NGC6752':'Pavo globular','NGC362':'NGC 362','NGC4889':'Coma B','NGC4449':'Box Galaxy','NGC40':'Bow-Tie','NGC2419':'Intergal. Wanderer','NGC663':'NGC 663','NGC559':"Ghost's Goblet",'NGC188':'Polarissima','NGC7479':'Superman Galaxy','NGC7814':'Little Sombrero','NGC2867':'NGC 2867','NGC5128':'Centaurus A','NGC1023':'NGC 1023','NGC6503':'Lost-In-Space','NGC1333':'Embryo Nebula','NGC1501':'Oyster Nebula','NGC7822':'Cosmic Question','IC1318':'Sadr region','NGC3576':'Statue of Liberty','NGC1931':'Fly Nebula','NGC3521':'Bubble Galaxy','NGC2841':"Tiger's Eye",'NGC1566':'Spanish Dancer','NGC1313':'Topsy Turvy'}
KM={'G':'G','GPair':'G','GTrpl':'G','GGroup':'G','OCl':'C','*Ass':'C','Cl+N':'N','GCl':'O','PN':'P','HII':'N','EmN':'N','Neb':'N','RfN':'N','SNR':'N','DrkN':'N','**':'S','*':'S','Other':'S','NonEx':'?','Dup':'?'}
def look(q):
    o=Dso(q);r,d=o.rad_coords;t=o._type if hasattr(o,'_type') else o.type
    return o,math.degrees(r)/15,math.degrees(d)
KIND={'Galaxy':'G','Galaxy Pair':'G','Galaxy Triplet':'G','Group of galaxies':'G','Open Cluster':'C','Association of stars':'C','Star cluster + Nebula':'N','Globular Cluster':'O','Planetary Nebula':'P','HII Ionized region':'N','Emission Nebula':'N','Nebula':'N','Reflection Nebula':'N','Supernova remnant':'N','Dark Nebula':'N','Double star':'S','Star':'S','Other classification':'S'}
rows={};
def add(key,shown,o,ra,de,kind,mag,src):
    k=o.name if o else shown
    if k in rows: rows[k][6].append(src);return
    rows[k]=[shown,ra,de,kind,mag,key,[src]]
unk=set()
def fromcat(q,shown,src,key):
    o,ra,de=look(q);kd=KIND.get(o.type)
    if kd is None: unk.add((q,o.type));kd='S'
    m=o.magnitudes;mag=m[1] if m[1] is not None else m[0]
    add(key,shown,o,ra,de,kd,mag,src);return de
for i in range(1,111): fromcat('NGC5866' if i==102 else 'M%d'%i,'M%d'%i,'M',"M%d"%i)
prev=None;order=[]
for i,c in enumerate(CAL,1):
    if c in FIX: n,ra,de,k,m=FIX[c];rows[c]=[n,ra,de,k,m,c,['C']];order.append(de)
    else:
        q=c if c.startswith('IC') else 'NGC'+c;order.append(fromcat(q,re.sub(r'(\D+)(\d)',r'\1 \2',q),'C',q))
# Caldwell numbers run from north to south, which checks the list itself
badorder=[(i+1,round(order[i],1),round(order[i+1],1)) for i in range(108) if order[i+1]>order[i]+.6]
for q in EX:
    sh={'NGC292':'SMC','ESO056-115':'LMC'}.get(q,re.sub(r'^(NGC|IC)(\d)',r'\1 \2',q));fromcat(q,sh,'X',q)
# --- then everything else in the catalog that passes plain brightness and size rules
from pyongc import ongc
have=set(rows)
for o in ongc.listObjects():
    kd=KIND.get(o.type)
    if o.name in have or kd is None or kd=='S': continue
    b,v=o.magnitudes[0],o.magnitudes[1];mag=v if v is not None else (b-.7 if b is not None else None);sz=o.dimensions[0] or 0
    q0=o.name.startswith('NGC')
    ok={'G':(mag<=11.0 and sz>=3) if mag is not None else sz>=8,'C':mag<=9 if mag is not None else (sz>=8 and q0),'O':mag<=10.5 if mag is not None else q0,'P':mag is not None and mag<=13,'N':sz>=8 or (sz>=2 and q0)}[kd]
    if not ok: continue
    ra,de=o.rad_coords;q=o.name;sh=re.sub(r'^(NGC|IC|Mel|B|Cl)0*(\d)',r'\1 \2',q)
    rows[q]=[sh,math.degrees(ra)/15,math.degrees(de),kd,mag,q,['R']];cn=[c for c in (o.identifiers[3] or []) if len(c)<=18 and all(ord(x)<127 for x in c)]
    if cn: NAMES.setdefault(re.sub(' ','',sh),cn[0])
out=[]
KW={'N':'nebula','G':'galaxy','C':'cluster','O':'globular','P':'planetary','S':'stars'}
SP={'LMC':('Large Mag. Cloud',3),'SMC':('Small Mag. Cloud',2)}
for k,(sh,ra,de,kd,mag,key,src) in rows.items():
    n,p=SP.get(sh,nm.get(re.sub(' ','',sh),(None,None)));
    n=NAMES.get(re.sub(' ','',sh)) or n or sh
    if p is None:
        lim={'G':9.5,'C':6.5,'O':7.5,'P':10.5,'N':99,'S':0}[kd];p=1 if (mag is None or mag<=lim) else 0
        if kd=='S':p=0
    if src==['R']:p=0
    if sh=='IC 1318': kd='N'  # the catalog only says "other"
    assert len(n)<=18,(n,len(n)); out.append((sh,n,round(ra,3),round(de,2),kd,p,mag))
print('targets',len(out),'M',sum('M' in r[6] for r in rows.values()),'C',sum('C' in r[6] for r in rows.values()),'extras',sum(r[6]==['X'] for r in rows.values()));print('Caldwell order breaks:',badorder);print('unknown types',unk)
from collections import Counter;print(Counter(o[4] for o in out),'south of -30:',sum(o[3]<-30 for o in out),'showpieces',sum(o[5]==3 for o in out))
with open('../main/core/dso_data.h','w') as f:
    f.write('// Made by gendso.py from OpenNGC by Mattia Verga (CC-BY-SA 4.0): all Messier and Caldwell objects plus well-known extras.\nstatic const Dso DSOS[]={\n')
    for o in sorted(out,key=lambda o:-o[5]): f.write('{"%s","%s",%g,%g,\'%s\',%d,%s},\n'%(o[0],o[1],o[2],o[3],o[4],o[5],'99' if o[6] is None else '%.1f'%o[6]))
    f.write('};\n')

HT="189,225,281,288,404,584,659,772,908,1023,1232,1291,1316,1333,1360,1365,1399,1398,1404,1501,1502,1535,1528,1545,1647,IC418,1981,1977,1999,2024,2163,2169,2175,2264,2301,2353,2440,2451,2467,2547,2539,2546,2683,2655,2841,IC2488,2903,3184,3228,3293,3344,3521,3621,3628,4214,4216,4361,4490,IC3568,4526,4605,4656,4699,4725,5102,5281,5363,5662,5746,5866,5897,5986,6210,6242,6281,6369,6400,IC4665,6445,6503,6441,6520,6544,6572,6624,6633,IC4756,6709,6712,6723,6819,6818,6866,6940,7008,7027,7380,7789,7793".split(',')
nn=lambda q:('IC%04d'%int(q[2:]) if q.startswith('IC') else 'NGC%04d'%int(q))
miss=[q for q in HT if nn(q) not in rows]
print('check list covered:',len(HT)-len(miss),'of',len(HT),'missing',miss)
print('by rule',sum(r[6]==['R'] for r in rows.values()),'max id',max(len(o[0]) for o in out))
