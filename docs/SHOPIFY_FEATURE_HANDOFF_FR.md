# SHOBEATS FX 0.8 – fiche fonctionnalités pour la page Shopify (release candidate)

Base de texte pour la boutique, à jour avec la branche `claude/dsp-parity-release`
(release candidate). Ce document ne contient **aucun prix, aucune condition de licence et aucune
politique d'activation** : ces points sont à définir par SHOBEATS.

Règles de rédaction pour la page :

- Ne pas écrire « testé dans FL Studio » ni citer un DAW comme compatible : aucun test dans un DAW
  n'a encore été fait (la liste de tests FL Studio est prête : `FL_STUDIO_TEST_CHECKLIST.md`).
- Ne pas annoncer macOS ni Audio Unit sur la boutique tant que la section 7 ne dit pas
  « prêt à annoncer » (signature + notarisation Apple et tests dans de vrais DAW). Pas d'AAX.
- Ne pas écrire « pitch shifting transparent », « sans artefacts » ou « zéro latence ».
- Ne pas citer d'autres plugins ni de presets tiers. Les presets tiers ne sont jamais fournis.
- Les chiffres CPU viennent d'une machine de test (serveur cloud) : à présenter comme indicatifs.

## 1. Fonctionnalités prêtes à annoncer

Ces fonctions existent, ont un réglage dans l'interface et sont vérifiées par les tests
automatiques. Leur description ci-dessous est factuelle (ce que fait le réglage), sans jugement
sur le son.

**Format et fiabilité**
- Plugin VST3 Windows 64 bits, avec installateur et version zip.
- Validé par pluginval au niveau de sévérité maximal (10), deux passes complètes à chaque build.
- Fonctionne à 44,1, 48, 88,2 et 96 kHz (tests automatiques).
- Latence déclarée à l'hôte : 6 échantillons ; avec le module Pitch actif, environ 23 ms
  supplémentaires, déclarés aussi, pour que le DAW garde les pistes alignées.
- Les projets et presets créés avec la version précédente (0.7) se chargent avec exactement les
  mêmes réglages et le même son (vérifié par un rendu audio identique au bit près sur les 469
  presets intégrés, hors DAW).

**Chaîne de 8 pédales réorganisable** : Saturation, Resampler, Tape, Chorus, Tremolo, Reverse,
Delay, Reverb. Changement d'ordre et chargement de preset sans clic (fondu automatique).

**Nouveaux réglages 0.8 (fonctionnels)**
- Reverse : **feedback** (répétitions inversées) et **filtres** coupe-bas / coupe-haut.
- Delay : **Freeze** (fige les répétitions), **modulation** du temps de delay, **saturation du feedback**.
- **EQ 3 bandes** (low shelf, médium paramétrique, high shelf, ±15 dB) avec **courbe affichée**
  (elle correspond au son mesuré à 0,5 dB près).
- **Largeur stéréo** 0–200 % avec **graves en mono** réglables (20–500 Hz) et **corrélomètre**.
  En dessous de 100 %, la somme mono ne change pas.
- **Modulation** : 2 LFO (7 formes, libres ou synchronisés au tempo), suiveur d'enveloppe,
  2 macros, **matrice de 8 emplacements** vers 39 destinations. La modulation bouge le son sans
  changer la valeur enregistrée.

## 2. Fonctionnalités qui demandent une validation à l'écoute

Elles fonctionnent et sont stables dans les tests, mais **personne ne les a encore écoutées**.
Ne pas les décrire avec des mots de son (« chaud », « analogique authentique », « lush »…)
avant validation. Les fichiers de test sont dans `audio-qa/` (voir section 5).

| Fonction | Point d'écoute |
| --- | --- |
| Pitch ±24 demi-tons | Granulaire : effet de « grain » sur les notes tenues et les attaques, plus marqué à ±12 demi-tons. À présenter comme effet créatif |
| Saturation **Focus** | Sur guitare à forte saturation, activer Focus baisse le niveau d'environ 3,4 dB : à juger |
| Caractères de Delay **Tape / Analog** | Couleur et modulation |
| Tape **scrape**, **flux**, vitesses de wow/flutter | Réalisme |
| Chorus **triangle** et **analog** | Couleur |
| Reverb **Room / Plate / Classic**, amortissement des graves, modulation | Qualité de la réverbération |
| Resampler **drive** et **pré-filtre** | Couleur |

## 3. Compatibilité vérifiée

| Élément | Statut |
| --- | --- |
| Windows 10/11 64 bits, VST3 | Compilé et validé par GitHub Actions (pluginval 10, test de cycle de vie, tests unitaires) |
| Installation / désinstallation | Testées automatiquement sur la machine de build : les presets de l'utilisateur sont conservés |
| FL Studio | **Non testé** (test manuel à faire) |
| Autres DAW | **Non testés** : ne rien annoncer |
| macOS (VST3 + AU, universel) | **Version de développement** : compilée et validée automatiquement, **pas signée, pas notarisée, aucun test dans un DAW** (voir section 7) |
| AAX | **Non disponible** |
| Projets et presets 0.7 | Chargement identique vérifié hors DAW |

## 4. Presets inclus

- **60 presets d'usine** et **409 presets Sound Lab** originaux, soit **469 presets** intégrés.
- Le dépôt ne contient pas de trace d'une validation à l'écoute de ces presets : le nombre de
  presets **approuvés** est à confirmer par SHOBEATS avant de l'annoncer.
- Les 409 presets Sound Lab sont inchangés depuis la 0.7.
- L'import de presets de l'utilisateur (TONEFLX, FFWD FX) existe ; les presets convertis sont des
  approximations. Ne pas annoncer de taux de conversion ; ne jamais fournir de presets tiers.

## 5. Démos audio disponibles

- `audio-qa/` : 74 fichiers WAV (48 kHz, 24 bits) de **test**, pas de démo commerciale : six
  signaux synthétisés par l'outil (piano, guitare, synthé, mélodie, batterie, nappe) passés dans
  chaque pédale avec les réglages 0.7 et 0.8, le Pitch, l'EQ, la largeur stéréo et la modulation.
  Ces sons sont originaux (générés par le code) ; ils servent à l'écoute de contrôle.
- **Aucune démo marketing n'existe encore.** Pour la page, il faudra des démos enregistrées avec
  du matériel dont SHOBEATS détient les droits, après validation à l'écoute.

## 6. Points bloquants pour la vente

1. Validation à l'écoute des fonctions de la section 2 et des presets.
2. Test manuel dans FL Studio (liste prête), en particulier la latence du Pitch.
3. **Signature du code** : aucun certificat. Sans signature, Windows SmartScreen affiche un
   avertissement à l'installation.
4. Texte de licence (EULA), prix et activation : **non définis**.
5. Démos audio commerciales à produire.
6. macOS : signature Developer ID + notarisation Apple (identifiants Apple Developer à fournir),
   puis tests manuels dans Logic Pro, FL Studio Mac, Ableton Live et REAPER (section 7).

## 7. Version macOS (état au 19/12/2026, branche `claude/macos-0.8-universal`)

**À ne pas encore annoncer sur la boutique.** La version Mac est une **version de
développement** : elle est compilée et passe les validations automatiques, mais elle n'est ni
signée ni notarisée par Apple, et aucun test n'a été fait dans un vrai DAW.

| Élément | Statut |
| --- | --- |
| Formats | **VST3** (`ShobeatsFX.vst3`) et **Audio Unit** (`ShobeatsFX.component`, type effet) |
| Architectures | **Universel** : Apple Silicon (arm64) et Intel (x86_64) dans un seul fichier, vérifié avec `lipo` |
| macOS minimum | Compilé pour **macOS 11 (Big Sur)**. **Seul macOS 15 a été vérifié** (machines GitHub). Ne pas écrire « macOS 11 et plus » avant un test sur une version plus ancienne |
| Compilation | Réussie sur GitHub Actions (Xcode 16.4) |
| Validation automatique | Réussie sur Apple Silicon **et** sur Intel : tests unitaires, validation Apple `auval`, pluginval niveau 10 (VST3 et AU), test de création/suppression répétée avec interface ouverte, AddressSanitizer |
| Latence | Déclarée correctement à l'hôte en VST3 et en AU, à 44,1 / 48 / 88,2 / 96 kHz, Pitch actif ou non (mesuré) |
| Son | Identique à la version Windows dans les tolérances mesurées (voir `docs/MACOS_PORT_AUDIT.md`) |
| Tests dans un vrai DAW | **Aucun** (Logic Pro, FL Studio Mac, Ableton Live, REAPER : à faire avec `docs/MACOS_TEST_CHECKLIST.md`) |
| Installateur | Paquet `.pkg` et archive `.zip` créés ; installation, réinstallation et désinstallation testées automatiquement ; presets utilisateur conservés |
| Signature Apple (Developer ID) | **Non** : aucun certificat Apple n'est configuré |
| Notarisation Apple | **Non** |

**Limites connues**
- Sans signature ni notarisation, macOS bloque l'ouverture du `.pkg` (« développeur non
  identifié »). C'est acceptable pour des testeurs internes, **pas pour des clients**.
- Un projet DAW enregistré avec la VST3 ne s'ouvre pas en AU (et inversement) : les DAW les
  traitent comme deux plugins. Les presets SHOBEATS, eux, sont communs aux deux formats et à Windows.
- Pas d'AAX (Pro Tools).

**Conditions pour annoncer macOS sur la boutique**
1. Signature Developer ID et notarisation Apple réussies (le workflow les fait dès que les
   identifiants Apple sont ajoutés comme secrets GitHub).
2. Tests manuels réussis au minimum dans Logic Pro (AU) et un hôte VST3 sur Mac, sur Apple
   Silicon et sur Intel.
3. Ne citer comme compatibles que les DAW réellement testés.

**Texte d'installation pour la boutique (à utiliser seulement une fois la version signée)**

> **Installation sur Mac**
> 1. Quittez votre logiciel de musique (DAW).
> 2. Ouvrez le fichier `SHOBEATS-FX-0.8.0-macOS-Universal.pkg` et suivez les étapes.
>    SHOBEATS FX est installé en VST3 et en Audio Unit, pour les Mac Apple Silicon et Intel.
> 3. Ouvrez votre DAW. Logic Pro vérifie automatiquement les nouveaux plugins au démarrage ;
>    dans les autres logiciels, lancez une nouvelle recherche de plugins si besoin.
>
> Vos presets sont enregistrés dans *Bibliothèque > Application Support > SHOBEATS > SHOBEATS FX*
> (dans le Finder : *Aller > Aller au dossier…* puis `~/Library/Application Support/SHOBEATS/`).
> Une mise à jour ou une désinstallation ne les efface jamais. Les presets créés sur Windows
> peuvent être copiés dans le dossier `Presets`.
>
> **Désinstaller** : supprimez `ShobeatsFX.vst3` dans `/Library/Audio/Plug-Ins/VST3/` et
> `ShobeatsFX.component` dans `/Library/Audio/Plug-Ins/Components/`.
