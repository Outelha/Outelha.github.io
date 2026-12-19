# SHOBEATS FX 0.8 – fiche fonctionnalités pour la page Shopify

Ce document liste uniquement ce qui est **implémenté et vérifié par les tests automatiques** de la
branche `claude/dsp-parity-release`. Il sert de base au texte de la boutique. Il ne contient
**aucun prix, aucune condition de licence et aucune politique d'activation** : ces points sont à
définir par SHOBEATS.

Règles de rédaction pour la page :

- Ne pas écrire « testé dans FL Studio » : aucun test dans FL Studio n'a encore été fait.
- Ne pas écrire « pitch shifting transparent » ou « sans artefacts » : aucun test d'écoute n'a été fait.
- Ne pas citer d'autres plugins ni de presets tiers. Les presets tiers ne sont pas fournis avec le produit.
- Les chiffres CPU ci-dessous viennent d'une machine de test (serveur cloud) ; ne pas les présenter comme une garantie.

## Format

- Plugin **VST3** pour **Windows 64 bits**. La compilation Windows est faite par GitHub Actions
  (voir le rapport de livraison pour le résultat du build).
- macOS, AU et AAX : **non disponibles** dans cette version.

## Les 8 pédales (chaîne réorganisable)

| Pédale | Ce qu'elle fait | Nouveau en 0.8 |
| --- | --- | --- |
| Saturation | Saturation douce ou dure, suréchantillonnée 4× | **Focus** : la saturation se concentre sur une bande de fréquences réglable (80 Hz – 8 kHz) |
| Resampler | Réduction de fréquence d'échantillonnage et de bits, jitter | **Drive** et **pré-filtre** anti-repliement |
| Tape | Wow, flutter, bruit, vieillissement de bande | Vitesse du wow et du flutter, **scrape**, **flux**, coupe-bas |
| Chorus | Chorus stéréo | Forme d'onde **triangle**, **saturation analogique** |
| Tremolo | Trémolo synchronisable au tempo | – |
| Reverse | Delay inversé synchronisé | **Feedback** (répétitions inversées), **filtres** coupe-bas / coupe-haut |
| Delay | Delay synchronisable, ping-pong | Caractères **Digital / Tape / Analog**, **saturation du feedback**, **modulation**, **Freeze** |
| Reverb | Réverbération | Caractères **Room / Plate / Classic**, amortissement des graves, modulation |

## Nouveaux modules globaux (page « Global / Mod »)

- **Pitch** : transposition de ±24 demi-tons et ±100 cents, avec dosage dry/wet.
  À présenter comme un effet créatif. Le traitement ajoute environ 23 ms de retard quand il est
  actif (voir « Points à connaître »).
- **EQ 3 bandes** : low shelf, bande médium paramétrique, high shelf, ±15 dB, avec **courbe de
  réponse affichée** (la courbe correspond au son mesuré à 0,5 dB près).
- **Largeur stéréo** 0 – 200 %, avec **graves en mono** réglables (20 – 500 Hz) et **corrélomètre**
  de sortie. La compatibilité mono est préservée : en dessous de 100 %, la somme mono ne change pas.

## Modulation

- **2 LFO** : sinus, triangle, carré, dent de scie montante et descendante, aléatoire par paliers,
  aléatoire lissé. Vitesse libre (0,01 – 20 Hz) ou **synchronisée au tempo** (1/1 à 1/32, pointé et
  triolet), phase, unipolaire / bipolaire, redémarrage au lancement de la lecture.
- **Suiveur d'enveloppe** (attaque, relâchement, sensibilité).
- **2 macros**.
- **Matrice de modulation à 8 emplacements** vers 39 destinations, quantité de −100 % à +100 %.
  La modulation agit sur le son sans modifier la valeur enregistrée du paramètre : l'automation et
  les presets restent intacts.

## Presets

- **60 presets d'usine** et **409 presets originaux** du Sound Lab SHOBEATS.
- **Import de presets** depuis des fichiers de l'utilisateur (TONEFLX et FFWD FX : `.fwd`, `.fmod`,
  `.zip`). La conversion est faite sur l'ordinateur de l'utilisateur, à partir de ses propres
  fichiers, et produit un rapport. Les presets convertis sont des **approximations** du son
  d'origine, pas des copies identiques. Ne pas annoncer de taux de conversion sur la page.

## Compatibilité avec les projets existants

- Les projets et presets créés avec la version 0.7 se chargent en 0.8 avec les mêmes réglages.
  Vérifié par des tests automatiques : les 469 presets intégrés et l'état par défaut donnent un
  rendu audio identique au bit près entre 0.7 et 0.8.
- Ce contrôle a été fait hors DAW. Le chargement d'un vrai projet FL Studio n'a pas encore été testé.

## Performances (indicatif)

Mesure sur une seule machine de test (processeur Intel Xeon 2,1 GHz, serveur cloud), une
instance, toutes les pédales et tous les modules actifs avec 8 modulations : environ **5 %** d'un
cœur à 44,1 / 48 kHz et environ **10 %** à 88,2 / 96 kHz. Latence déclarée à l'hôte : 6 échantillons.

## Points à connaître avant publication

1. Le module Pitch ajoute environ 23 ms de retard qui ne sont pas compensés par le DAW.
   Une décision est attendue (déclarer la latence ou raccourcir la fenêtre).
2. Les nouveaux caractères (Delay, Tape, Chorus, Reverb) et le Pitch n'ont pas encore été
   écoutés et validés à l'oreille.
3. Aucun test dans FL Studio n'a encore été fait sur la version 0.8.
4. Pas encore de signature de code ni d'installateur.
