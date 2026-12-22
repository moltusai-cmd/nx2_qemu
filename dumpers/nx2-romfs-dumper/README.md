# nx2-romfs-dumper — dumper de RomFS `SystemProgram` Switch 2

Homebrew Switch 2 (`libounce`, un seul fichier source [`source/main.c`](source/main.c)) qui
résout les titres `SystemProgram` via `ncm`, obtient un stockage de données avec une identité
de programme enregistrée (`fsp-srv` cmd `201` / `200` / `9`) et écrit les images RomFS
déchiffrées. Versions : `1.4.19` = sortie sur SD (référence), `1.5.0` = sortie **TCP**
(ajoutée ; le mode SD reste sélectionnable).

```
make -C nx2-romfs-dumper                 # -> nx2-romfs-dumper.nro   (DEVKITPRO=/opt/devkitpro)
```

## Les deux modes de sortie

| Mode | Sortie | Écriture SD | Quand |
|---|---|---|---|
| `SD` (v1.4.19, comportement historique — **choisi si rien ne demande TCP**) | `sdmc:/nx2_romfs_dump/sysprog/<tid>.romfs` + `manifest.txt` + `log.txt` | oui | console sans réseau, ou PC éteint |
| `TCP` (v1.5.0) | flux TCP vers le récepteur PC | **aucune** : ni données, ni journal, ni manifeste (chemins SD bloqués par `SdPathAllowed()`, `LogOpen()` ne fait rien) | à partir de maintenant : la SD de la Switch 2 est corrompue, toute écriture SD est gelée |

Comment le mode est réellement décidé ([`source/main.c:2802-2850`](source/main.c), aucun
recompilage nécessaire pour basculer) :

1. au démarrage, `TcpMode_LoadTargetFile()` **lit** (jamais écrit) la première ligne de
   `sdmc:/nx2_romfs_dump_tcp.txt`, format `IP PORT` ; **la présence de ce fichier pose
   `g_sd_frozen`** (v1.5.1) ;
2. si ce fichier existe, la connexion TCP est tentée immédiatement ; en cas d'échec l'outil
   reste **sans écriture SD** (`SD gelee : AUCUNE ecriture SD ne sera tentee`) et attend `[R]` ;
3. **`ZL` bascule TCP ⇄ SD à tout moment**, **`R` relit le fichier de cible et retente la
   connexion TCP**, `+` quitte l'application ;
4. en mode TCP — et dès que la carte est gelée, TCP connecté ou non — toute écriture SD est
   refusée (`SdPathAllowed() = !g_tcp_mode && !g_sd_frozen`, `RequireOutput()` bloque
   `[A]`/`[X]`/`[Y]`, `SinkOpen()` refuse le `fopen("wb")`), donc le fichier de cible n'est que lu.

### Fuite d'écriture SD corrigée en v1.5.1 (13/12 — gel console au premier essiel réel)

- **Preuve de la fuite en v1.5.0 :** l'ordre de démarrage était `TcpMode_LoadTargetFile()` →
  `TcpMode_Connect()` → `LogOpen()`, et `LogOpen()` ne testait **que** `g_tcp_mode` — valeur que
  `TcpMode_Connect()` ne passe à `true` qu'**après** handshake réussi. Un échec de connexion au
  démarrage faisait donc `fopen("sdmc:/nx2_romfs_dumper.log","a")` (`LOG_PATH`,
  [`source/main.c:15`](source/main.c)) **immédiatement, sans aucune touche** : création + append
  sur la carte corrompue. Même chemin au retour `ZL` vers le mode SD.
- **Ce qui était réellement gardé en v1.5.0 :** les images (branche TCP de `SinkOpen`), le
  manifeste (`!g_tcp_mode`) et l'arbre `fs-walk` ; seul le **journal de session** échappait au gel.
- **Accès SD inévitable (documenté, pas corrigé) :** `__appInit` de libnx, exécuté **avant**
  `main`, appelle `fsInitialize` puis `fsdevMountSdmc` — vérifié dans l'ELF : `bl 32340
  <fsdevMountSdmc>` à `0x30390` dans `__appInit`. « Aucune écriture » ≠ « aucun accès SD » :
  montage de la carte, lecture du fichier de cible et scan hbmenu du NRO touchent la carte.
- **Correctif v1.5.1 :** `g_sd_frozen` posé par la présence du fichier de cible **ou** par
  `-DNX2RF_SD_FROZEN` ; `SdPathAllowed() = !g_tcp_mode && !g_sd_frozen` ; `LogOpen()` fait
  early-return sur `g_tcp_mode || g_sd_frozen` ; `RequireOutput()` refuse `[A]`/`[X]`/`[Y]` quand
  aucun exutoire n'est utilisable ; `[R]` relit la cible et retente TCP ; `SinkOpen()` refuse
  explicitement le `fopen("wb")`. Le repli « mode SD conservé » n'existe plus quand la carte est gelée.
- **Build console du 13/12 (v1.5.1) :** `make CFLAGS_EXTRA='-DNX2RF_SD_FROZEN
  -DNX2RF_TARGET_HOST=\"192.168.1.50\" -DNX2RF_TARGET_PORT=7123'` → `nx2-romfs-dumper.nro`
  **495 672 o**, SHA-256 `e60272bcfe8a6e16dca704011912c402f3a5cc27cc5c621740487790e2d8bc35`,
  **0 warning**, hôte `192.168.1.50` bien présent dans l'ELF. La connexion TCP est tentée
  **même si le marqeur SD est absent/illisible** (cible compilée), et l'absence du marqeur est
  annoncée : `Fichier cible sdmc:/nx2_romfs_dump_tcp.txt absent ou illisible : cible compilee … utilisee`.
- **v1.5.4 + v1.5.5 (en place sur la carte, SHA-256 relu par MTP) — le transfert TCP rapporte des images réelles :**
  `nx2-romfs-dumper.nro` **495 672 o**, SHA-256 v1.5.5 `08f63f63aecbf882ecfce541258c1dc1f0fb63e489a668075419e10883abf950`.
  Le run v1.5.4 (13/12 13:49) a **stocké 5 nouvelles images sur le PC** : `100f` 199 684 o (sha `07595c62…`),
  `1013` 3 234 240 o (`e99c007b…`), `1015` 625 724 o (`0f661cef…`), `1041` 652 848 o (`d285f85e…`),
  `1042` 584 388 o (`634c66a4…`) — `STORED` + `MANIFEST_ROW` pour chacune. Le manifeste `sysprog` passe de
  **7 à 12 lignes** (48 796 356 o).
  - **Anti-sonde (demande opérateur « blacklist ceux qu'on a déjà dumpé ») :** `tools/gen_have_list.py` régénère
    `source/have_sysprog.h` depuis le manifeste PC ; `PcAlreadyHas()` écarte ces TIDs **avant tout contact FS**,
    à la fois dans la construction de l'ordre du lot `kfs[20]` (log `image deja complete sur le PC, probe FS EVITE`)
    et en tête de `DumpSingleTitle()` (`SKIP … probe FS EVITE`, compté en `skipped`). Le manifeste est l'autorité :
    seule une ligne avec SHA-256 réel (64 hex, non nul) et taille > 0 compte.
  - **Deux classes de gel :** (a) mort de FS dès le probe `p0` (`1005`, `100d`, `100e`) ; (b) mort **après l'étape
    patch** : `kfs[20]04-A patch+verify OK @0000003778fd33b8` (`1009`, v1.5.3, 13:39:39) et
    `kfs[20]12-A patch+verify OK @0000006cb3dd35f8` (`1043`, v1.5.4, 13:49:35) — dernière ligne émise, avant
    `-s session fsp-srv fraîche`, alors que `1041`/`1042` passent par le même chemin. Le gel frappe **aussi en TCP**,
    donc le « lift » TCP de la liste noire est **désactivé** (ralisable :
    `CFLAGS_EXTRA += -DNX2RF_TRY_BLACKLIST=1`). `kBlacklist` = `1005`, `100d`, `100e`, `1009`, `1043`.
  - **Récepteur :** un digest console tout-zéros sur un fichier sauté est traité comme « digest non calculé »
    (la console ne relit pas une image qu'elle saute) et non plus comme un `SHA MISMATCH` ; le `SKIP` est confirmé
    par la taille exacte + la ligne de manifeste.
  - **Boucle de reprise :** `tools/refresh_have.sh` [liste → rebuild durci → déploiement MTP → **relecture SHA-256**].
    Relancer après chaque gel/reboot : c'est ce qui fait que les titres déjà récupérés ne sont plus sondés.
  - **Reste à sonder :** `1045`, `1048`, `104b`, `104c`, `104d`, `0837`, `0843`, `085d`. **Absents et tueurs de FS :**
    `1005`, `100d`, `100e`, `1043`.
- **v1.5.3 (cause racine des 90 `NO_ACCESS`) :** `nx2-romfs-dumper.nro` **495 672 o**, SHA-256
  `999c03deac2904f4c63a458cc815c4bded6de9c3ba4c4e1ea80a9bc1c68ce96d`, **déployé sur la carte le 13/12** (SHA relu par MTP).
  Le run v1.5.2 (13/12 13:35–13:36) a bien streamé son journal sur le PC mais a fini sur
  `[X] DONE in 2 s: dumped=0 skipped=0 no_access=90 total=0.00 MB`, `RUN_END offered=0 completed=0 bytes=0`.
  **Cause :** `TryFsMemoryProbe()` ([`source/main.c:1284`](source/main.c)) portait `if (g_tcp_mode) return;`
  ajouté en v1.5.0. Or cette fonction **n'est pas un simple producteur de dumps SD** : c'est **toute la chaîne
  `kfs`** (marche mémoire du processus `fs` → entrée du registre `progid` `@0x000000037e9d33b8` → patch perms
  ACI0/NPDM `@0x000000037e3ec29b` + patchs `.data` `@…37e9d33d8`/`@…37e9d33c8`/`@…37e9d33b8` → passe par lot
  `kfs[20]` des 22 TIDs `Program` candidats) qui rend les lectures RomFS possibles — le log v1.5.0 du 13/12 le
  montre (`kfs[20]00 dump … en cours... (taille=1 062 036 o)` sur `1001`). Preuve dans le log v1.5.2 : la
  sonde atteint bien `-- fsp-pr indisponible : sonde processus FS (protocole patch ro:dmnt) --` (dernier palier
  avant `TryAcquireFsProcess()` + `TryFsMemoryProbe()`) puis **plus aucune ligne `kfs[..]`** →
  `Best SystemProgram method: NONE` → `NO_ACCESS` sur les 90 TIDs. **Correctif :** garde TCP retiré ; seuls les
  fichiers d'analyse SD (`fs_code_all.bin`, `fs_data_all.bin`, `fs_data2.bin`, `fs_heap2.bin`) sont sautés via
  `const bool sd_dump_ok = SdPathAllowed();` — tous les sites d'écriture tolèrent déjà un `FILE *` NULL
  (`fd2 != NULL`, `fh2 != NULL`, `fp != NULL`, `fdata != NULL`). La sortie du lot est **déjà** TCP-aware
  (`SinkOpen(&sink, want_tid, 0, rel_name, out_name, st_size)` avec `rel_name="sysprog/%016llx.romfs"`,
  [`source/main.c:1219-1225`](source/main.c)) et la **liste noire anti-freeze** (`1005`, `100d`, `100e`,
  « FS s'empoisonne dessus ») reste appliquée.
- **v1.5.2 (déployé sur la carte le 13/12, SHA relu par MTP) :** `nx2-romfs-dumper.nro` **495 672 o**,
  SHA-256 `97c577c9768ebdcbc6213820a8976df7c7e3df9b516788923a28046286094897`. Cause racine du faux
  message « `192.168.1.50:7123` indisponible » affiché alors que la liaison était **déjà active** :
  `Connexion TCP … ERR rc=-3929` — Horizon ne garde qu'**une seule session BSD par processus** et `[R]`
  rappellait `socketInitializeDefault()` par-dessus la session en cours. `TcpOut_Init()` repart maintenant
  d'un état propre (`g_bsd_up` + `InitFail()` qui appelle `TcpOut_Close()` sur **tous** les chemins
  d'échec — l'ancien code laissait le socket et BSD ouverts, ce qui rendait tout retry impossible), et
  `TcpMode_Connect()` answered « `Liaison TCP deja activee … : rien a faire` » si la liaison est vive.
- **Run v1.5.1 sur console (13/12 13:25–13:32), lien TCP prouvé mais campagne non lancée :** le récepteur PC a reçu
  `client ('192.168.1.51', 30328) connected` + `HELLO from 'nx2-romfs-dumper 1.5.1' (proto 1..1, chunk_max=1048576)`
  (puis un second à 13:26:07), l'écran affichait bien **`Mode de sortie : TCP (aucune ecriture sur la carte SD)`** et
  `Carte SD : GELEE (aucune ecriture possible, meme sans TCP)`, et `Exiting nx2-romfs-dumper cleanly.` a fermé la
  session : **`RUN_END offered=0 completed=0 bytes=0`** → **0 octet transféré**, l'opérateur est sorti sur `[+]` sans
  lancer de campagne. Le log du run v1.4.12 en mode SD montre que la chaîne `kfs` **lisait bien les RomFS**
  (`kfs[..] <tid> dump … en cours... (taille=NNN o)`) : ce qui échouait était uniquement le `fopen("wb")` de sortie,
  donc ces mêmes octets passeront par le socket en mode TCP.
- **Ce qu'a fait le v1.5.0 sur console (log SD retrouvé, 19 315 o) :** `Mode de sortie : SD`, puis
  campagne ALL sysprog → **5 × `ERR ouverture sortie sdmc:/nx2_romfs_dump/sysprog/<tid>.romfs`**
  (le `fopen("wb")` échoue, `sysprog/` n'existe pas sur la carte) entrecoupés de **9 ×
  `patch+verify OK @000000037e9d33b8`** (patch live du `.data` de `fs`), et le log **se termine en
  bruit binaire** → gel pendant la boucle « patch + écriture en échec », pas pendant un transfert.
  Témoin conservé : [`console_sd_log_2026-01-19.txt`](console_sd_log_2026-01-19.txt) (horloge console).
- **Fiabilité MTP sur cette carte :** le NRO v1.5.0 posé par MTP (SHA vérifié à l'écriture, **exécuté
  donc visible**) a **disparu** de `sdmc:/switch/` après le gel/reboot, alors que le marqeur `.txt`
  a survécu → une écriture MTP n'est pas garantie persistante là ; re-déployer et re-vérifier par
  re-listage après chaque redémarrage.
- **Témoin forensique : RÉCUPÉRÉ le 13/12.** Le `sdmc:/nx2_romfs_dumper.log` (19 315 o) a bien été
  retrouvé sur la carte et copié dans [`console_sd_log_2026-01-19.txt`](console_sd_log_2026-01-19.txt) ;
  il confirme que v1.5.0 a tourné **en repli SD et a écrit sur la carte** (`Mode de sortie : SD`), alors
  que le récepteur PC n'avait accepté **aucune** connexion (log = 2 lignes, aucun `.part`).

Comme poser la cible sans écrire sur la SD depuis la console : le fichier
`sdmc:/nx2_romfs_dump_tcp.txt` est écrit **depuis le PC via FTP** (kaiHEN), pas par la
console. Si vous préférez éviter même cela, compilez la cible dans le NRO :

```
DEVKITPRO=/opt/devkitpro make CFLAGS_EXTRA='-DNX2RF_TARGET_HOST=\"192.168.1.50\" -DNX2RF_TARGET_PORT=7123'
```

Défauts compilés : `NX2RF_TARGET_HOST = 192.168.1.10`, `NX2RF_TARGET_PORT = 7123`
([`source/main.c:37-43`](source/main.c)). Le NRO **ne pilote pas l'association Wi-Fi** :
la console doit déjà être jointe à un réseau joignant le PC (la phase « mise à jour locale »
utilisait le réseau `192.168.1.0/24`, console `192.168.1.51`/`192.168.1.52`).

## Protocole TCP « NX2RF » v1

La définition normative est l'en-tête partagé [`include/nx2_romfs_wire.h`](include/nx2_romfs_wire.h) (inclus
par le code invité et relu par le récepteur Python). Le récepteur
[`tools/romfs_receiver.py`](tools/romfs_receiver.py) reconstruit exactement les mêmes
structures avec `struct` et **vérifie les tailles au démarrage** : si un seul octet diverge
entre les deux côtés, le récepteur refuse de démarrer au lieu de désynchroniser le flux.

Règles communes :

- une seule connexion TCP par campagne ;
- tous les entiers sont en **boutisme petit boutien**, 64 bits quand indiqué, pas de champ de bits ;
- chaque PDU = **en-tête de trame 20 octets** + corps de `body_len` octets ;
- le corps commence par sa propre structure `Nx2rf*` (un corps `CHUNK` = en-tête 24 o +
  `len` octets de données brutes) ;
- la direction est encodée dans `flags` : un pair mal câblé est détecté sur la première
  trame, pas après 150 Mo de désynchronisation.

### En-tête de trame (`Nx2rfFrameHdr`, 20 o)

| Champ | Taille | Rôle |
|---|---|---|
| `magic` | u32 | `0x46523245` (`"E2RF"`) |
| `type` | u16 | type de trame (table ci-dessous) |
| `flags` | u16 | sens `0x1` invité→PC, `0x2` PC→invité, `0x4` dernière trame de l'émetteur |
| `version` | u32 | version de protocole de l'émetteur (`1`) |
| `body_len` | u32 | octets qui suivent l'en-tête |
| `body_crc32` | u32 | CRC32 (polynôme IEEE réfléchi, identique à zlib) du corps |

### Types de trames

| # | Type | Sens | Corps | Taille corps |
|---|---|---|---|---|
| 1 | `HELLO` | invité→PC | qui parle, version, `chunk_max`, nb de fichiers, octets annoncés | 540 |
| 2 | `HELLO_ACK` | PC→invité | version retenue, `result`, `chunk_max` accepté, bannière | 528 |
| 3 | `FILE_HDR` | invité→PC | `tid`, `version`, `size`, `resume_off`, `chunk_size`, nom du fichier | 200 |
| 4 | `FILE_HDR_ACK` | PC→invité | `action` (`DUMP`/`SKIP`/`RESUME`), `resume_off`, `size_declared`, sha attendu | 72 |
| 5 | `CHUNK` | invité→PC | en-tête 24 o (`tid`, `off`, `len`) + `len` octets | 24 + `len` |
| 6 | `FILE_END` | invité→PC | `bytes_sent`, `result`, **SHA-256 du fichier entier** | 56 |
| 7 | `FILE_ACK` | PC→invité | `bytes_stored`, `result` (`OK`/`ERR_SIZE`/`ERR_SHA`/`ERR_IO`), SHA calculé | 56 |
| 8 | `LOG` | invité→PC | une ligne lisible (progression, erreurs) + niveau | 528 |
| 9 | `NACK` | PC→invité | code d'erreur protocole/fichier, type fautif, `tid`, `offset` | 536 |
| 10 | `MANIFEST_ROW` | invité→PC | `category`, `filename`, `size`, `version`, SHA en hexadécimal | 240 |
| 11 | `RUN_END` | invité→PC | résumé de campagne (fichiers offerts/terminés, octets) | 24 |
| 12 | `RUN_END_ACK` | PC→invité | compteurs du récepteur (stockés / sautés / partiels / échoués) | 32 |

Un type inconnu est une **erreur de protocole** : le récepteur envoie `NACK
(ERR_UNSUPPORTED)` puis ferme ; l'invité marque la campagne comme échouée.

### Flux d'exemple (un fichier, du début à la fin)

Séquence complète pour `040000000000100e` (`Setting`, 8 945 664 o attendus), avec les octets
d'en-tête réels du premier `CHUNK` :

```
invité                                          PC récepteur
  | --- HELLO       (20+540)  ver=1 chunk_max=1048576 files=22 bytes=246403072
  |                                               | (lit manifest.txt : 100e absent,
  |                                               |  1000 déjà présent et identique)
  | <-- HELLO_ACK   (20+528)  ver=1 result=0 chunk_max=1048576
  | --- LOG         "Resolving 040000000000100e ..."
  | --- FILE_HDR    (20+200)  tid=0x040000000000100e ver=0x5c0077c6 size=8945664
  |                         resume_off=0 name="sysprog/040000000000100e.romfs"
  | <-- FILE_HDR_ACK(20+72)   action=DUMP resume_off=0 size_declared=0
  | --- CHUNK       (20+24+1048576) tid=..100e off=0        len=1048576
  | --- CHUNK       (20+24+1048576) tid=..100e off=1048576  len=1048576
  |   ...                       (8 trames : 8 x 1048576 = 8388608)
  | --- CHUNK       (20+24+557056)  tid=..100e off=8388608  len=557056
  | --- FILE_END    (20+56)   bytes_sent=8945664 result=0 sha256=<32 o>
  | <-- FILE_ACK    (20+56)   bytes_stored=8945664 result=0 sha256=<32 o>
  | --- MANIFEST_ROW "sysprog  040000000000100e  0x5c0077c6
  |                          sysprog/040000000000100e.romfs  8945664  <sha hex 64>"
  | <-- FILE_HDR_ACK pour le fichier suivant : action=SKIP (1000 identique, 0 o envoyé)
```

Octets du premier `CHUNK` (en-tête de trame puis en-tête de corps, 44 o) :

```
45 32 52 46 | 05 00 | 01 00 | 01 00 00 00 | 18 00 10 00 | <crc32 corps>   frame hdr
0e 10 00 00 00 00 00 04 | 00 00 00 00 00 00 00 00 | 00 00 10 00 | 00 00 00 00   chunk hdr
+ 1 048 576 octets de RomFS
```

soit `magic=0x46523245`, `type=5` (`CHUNK`), `flags=1` (invité→PC), `version=1`,
`body_len=0x00100018` = 24 + 1 048 576, `body_crc32` = CRC32 zlib du corps (en-tête de
corps + données, d'où la valeur dépendante du contenu), puis `tid=0x040000000000100e`,
`off=0`, `len=1048576`, `_pad=0`.

### Contrôle d'intégrité et reprise après coupure

Trois niveaux, du plus fin au plus large :

1. **par trame** : `body_crc32` (zlib) sur chaque corps — un segment corrompu est détecté
   avant toute écriture disque ;
2. **par fichier, à l'émission** : `FILE_END.bytes_sent` doit valoir `FILE_HDR.size` et les
   `CHUNK` doivent couvrir `[0, size)` sans trou ni recouvrement (sinon `NACK (ERR_SIZE)`
   ou `NACK (ERR_OFFSET)`) ;
3. **par fichier, sur le disque** : le récepteur a haché chaque tranche **en la relisant
   depuis le fichier écrit** ; le SHA-256 de `FILE_END` est comparé au SHA calculé et, s'il
   existe, au SHA déjà consigné dans `manifest.txt`.

Reprise :

- le récepteur écrit dans `<fichier>.part` pendant le transfert ; s'il a déjà un
  `<fichier>.part` (ou un fichier complet) pour ce `tid`, `FILE_HDR_ACK` répond
  `RESUME` avec `resume_off` = octets déjà relus et hachés, et l'invité **saute** ces
  octets côté stockage pour ne réémettre que la suite ;
- si `manifest.txt` contient une ligne pour ce titre et que le fichier pèse la bonne taille,
  la réponse est `SKIP` : **aucun octet** de données n'est réémis ;
- après toute coupure, l'invité se reconnecte, renvoie `HELLO` et les `FILE_HDR` : la reprise
  est donc décidée par le PC, pas par l'état gardé dans la console (qui n'a aucune mémoire
  persistante) ;
- les erreurs de taille ou de SHA remontent **toujours** : `FILE_ACK.result =
  ERR_SIZE`/`ERR_SHA`, la ligne `manifest.txt` n'est pas écrite, et le récepteur ne remplace
  jamais un contenu existant différent (il garde l'ancien fichier et nomme le nouveau
  `.mismatch`).

## Utilisation

```
# PC : écouter avant de démarrer la console
python3 tools/romfs_receiver.py --out ./dump/nx2_romfs_dump \
                               --port 7123 --log /tmp/nxboot/romfs_rx.log
# Console : NRO posé sur la SD via MTP (kai-mtp), dans le dossier scanné par hbmenu
cp nx2-romfs-dumper.nro \
   "/run/user/$(id -u)/gvfs/mtp:host=Nintendo_Nintendo_Switch_2_KAIMTP3000/SD Card/switch/nx2-romfs-dumper.nro"
printf '192.168.1.50 7123\n' > \
   "/run/user/$(id -u)/gvfs/mtp:host=Nintendo_Nintendo_Switch_2_KAIMTP3000/SD Card/nx2_romfs_dump_tcp.txt"
```

Déploiement par **MTP validé le 13/12** (`kai-mtp.nro` sur la console, SD montée côté PC en
`mtp://Nintendo_Nintendo_Switch_2_KAIMTP3000/`) : le NRO écrit et relu depuis la SD a le même
SHA-256 que le binaire hôte (`1a1443dbcc198db012e045727fb9dadd48da67691e71f5f2a2e627dc03362527`,
491 576 o). C'est le canal utilisé maintenant que le FTP de la console n'est plus joignable
(`192.168.1.51:1337` → `No route to host`, alors que `ping 192.168.1.51` répond) ;
le canal FTP historique reste `curl -T … ftp://anonymous:anonymous@192.168.1.51:1337/micro/`
quand il est ouvert. MTP sert aussi à **reposer `nx2_romfs_dump_tcp.txt` pendant que la console
 tourne** : `ZL` rappelle `TcpMode_LoadTargetFile()`, donc la cible change sans redémarrer.

Emplacements SD (repérés sur la console réelle, pas théoriques) : `sdmc:/hbmenu.nro`,
NRO tiers dans `sdmc:/switch/` (à plat ou dans un sous-dossier — `ounceshell/`,
`n-launcher/`, `kai-mtp/` y sont déjà listés par hbmenu).


Le récepteur écrit dans `sysprog/<tid>.romfs`, met à jour `sysprog/manifest.txt` au format
déjà utilisé par les **66 lignes** du manifeste existant (`category \t tid \t ver \t
filename \t size \t sha256` : 7 `sysprog` + 57 `sysdata` + 2 `bip`) et journalise tout
horodatage. Il **ne supprime jamais** une ligne existante et remplace un fichier complet
différent par un `*.mismatch` plutôt que d'écraser le dump valide.

Volonté du lot à rapatrier : les 9 TIDs `sysprog` absents du PC (`1001`, `1003`, `1007`,
`1008`, `100e`, `1010`, `1013`, `1024`, `1029`) ≈ **103,4 Mo**, plus `1005`
(19 415 040 o) et `100d` (3 276 800 o) déjà présents côté Switch 1 pour la complétude
Switch 2 = **126 119 072 o ≈ 120 MiB** ; les `sysdata` + `bip` (397,2 Mo) ne sont
redemandés que sur `--force`, leur SHA de manifeste servant déjà de preuve d'intégrité.

### Auto-test PC (sans console)

```
python3 tools/test_romfs_loopback.py --big     # 16 controles, fixtures reelles
```

L'émetteur Python parle le même protocole que l'invité et renvoie les deux RomFS déjà
dumpées (`100c` 5 822 080 o, `1000` 16 202 496 o) ; l'attendu est **`16/16 checks passed`**
avec fichiers reconstitués octet pour octet, `skip` à 0 octet sur le flux, reprise après
coupure à 57 % (`resume_off=1 940 693`), `ERR_SIZE`, refus de SHA, NACK d'offset, et les 66
lignes de manifeste conservées (`diff` vide). Le récepteur refuse de démarrer si le layout
Python ne correspond plus octet pour octet aux structures `Nx2rf*` de l'en-tête C.

## Ce qui reste à faire côté console

- valider sur console la campagne TCP réelle : débit Wi-Fi mesuré, reprise après une coupure
  de flux, et version CNMT réellement renvoyée par `ncm` dans `MANIFEST_ROW` (les 66 lignes
  existantes ont une version factice `0x0`/`0x1` — la table de versions est maintenant
  alimentée, sa valeur arrive jusqu'au PC) ;
- comportement face aux trois titres historiquement sur liste noire : en TCP la liste noire
  `1005`/`100d`/`100e` est **levée** (le gel venait des écritures SD), mais ils restent
  tentés en dernier pour ne pas perdre une campagne complète si l'un bloque `fsp-srv` ;
- si le débit réel ne tient pas la fenêtre console allumée, couper la campagne par `tid`
  (`--tid` côté invité n'existe pas encore : la liste d'ordre est établie au démarrage).
