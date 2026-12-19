# SHOBEATS FX 0.8 – fiche fonctionnalités pour la page Shopify (release candidate)

Base de texte pour la boutique, à jour avec la branche `claude/dsp-parity-release`
(release candidate). Ce document ne contient **aucun prix, aucune condition de licence et aucune
politique d'activation** : ces points sont à définir par SHOBEATS.

Règles de rédaction pour la page :

- Ne pas écrire « testé dans FL Studio » ni citer un DAW comme compatible : aucun test dans un DAW
  n'a encore été fait (la liste de tests FL Studio est prête : `FL_STUDIO_TEST_CHECKLIST.md`).
- Ne pas annoncer macOS, AU ou AAX : seule la version Windows 64 bits VST3 existe.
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
| macOS, AU, AAX | **Non disponibles** |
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
6. Pas de version macOS.
