<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel · HTML local</a><br>
      <a href="https://github.com/MrMybal/CyPhonyr">Dépôt</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CyPhonyr</strong><br><sub>Audio de jeu C++20</sub></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.2.1</strong></a><br><strong>EN DÉVELOPPEMENT</strong></p>
      <p><sub>Distribution des sources<br>Windows x64 · Linux x64 · Android arm64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyPhonyr</h1>

Moteur audio de jeu 3D autonome pour **Cyngine** et les autres applications C++20. Bibliothèques statiques destinées aux développeurs de jeux et de moteurs : événements de jeu, virtualisation des voix, mixage, musique interactive et audio spatial pour grands mondes.

> **EN DÉVELOPPEMENT · 0.2.1**
>
> Intégration depuis les sources. Les ponts optionnels CyKive, CyFold et Cyphys restent des squelettes. Consulter les [notes de version et limites](VERSION.fr.md) et le [suivi des problèmes](https://github.com/MrMybal/CyPhonyr/issues). Depuis la 0.1 : lire le [guide de migration](docs/MigrationTo0.2.md) (nouveau repère, centimètres, types CySkalyr, `.cybank` format 2).

## À propos de CyPhonyr

Décrire un son par un graphe de cues, l'exposer via un événement et piloter ses paramètres depuis le jeu. Le moteur choisit les voix audibles, les mélange via des bus et snapshots et synchronise les transitions musicales à l'échantillon près. Il produit le son sur un périphérique matériel ou du PCM hors ligne sans carte son.

CyPhonyr partage le repère, les unités et les types mathématiques de Cyngine via CySkalyr : +X avant, +Y droite, +Z haut, main gauche, 1 unité = 1 cm. Les positions mondiales sont des `cyskalyr::DVec3` en double précision jusqu'à leur conversion dans le repère de l'auditeur. Gains, atténuation, Doppler et choix des voix utilisent les fonctions exactes de CySkalyr : une même scène choisit les mêmes voix sur toutes les plateformes, et donne les mêmes bits partout sauf à travers les filtres binauraux de CyDSP. La géométrie de l'hôte fournit trajets acoustiques et pièces ; les contacts physiques pilotent impacts synthétiques et glissements. CyPhonyr fonctionne indépendamment de Cyngine, CyKive, CyFold et Cyphys.

## Fonctionnalités

- **Événements et cues** : sélection aléatoire pondérée sans répétition, séquences, switches, blends et couches ; courbes RTPC lissées ; remplacement des catalogues à chaud.
- **Voix et mixage** : nombre limité de traitements physiques, horloges virtuelles, politiques de concurrence, bus hiérarchiques, snapshots empilés, ducking, réverbération, limiteur et télémétrie.
- **Musique interactive** : pistes RAM synchronisées, cartes de tempo, transitions sur temps/mesures/cues de sortie, stingers et notifications avec trame exacte.
- **Audio spatial** : HRTF analytique, NeuralHRTF optionnel préparé sur un thread de travail, HOA jusqu'à l'ordre 7, VBAP, Doppler et absorption de l'air.
- **Acoustique et contacts** : occlusion, diffraction, portails, pièces, premières réflexions, impacts et glissements persistants.
- **Contenu** : fichiers `.cybank` natifs, contrôle CRC, déchargement différé et streaming anticipé avec rééchantillonnage, hauteur et Doppler.

- **Diagnostic optionnel** : [intégration CyInsightLib](docs/CyInsightIntegration.md) pour les durées CPU, compteurs de voix/mixer/files et captures `.cytrace` pilotées par l’application.

---

## Installation

Compiler depuis les sources avec **CMake 3.24+**, un **compilateur C++20** et **Python 3** pour les scripts. Les presets Windows ciblent Visual Studio 2022 ; ceux de Linux utilisent Ninja. Validé : Windows x64 avec MSVC et clang-cl, Linux x64 avec GCC 13 et Clang 18, chacun aussi sous AddressSanitizer (et UBSan avec Clang et GCC). Android arm64 est compilé et lié ; ses tests ne sont pas exécutés sur un appareil. macOS n'est pas compilé.

Installer d'abord les dépendances suivantes ou fournir leurs dossiers sources :

| Dépendance | Périmètre |
| --- | --- |
| CySkalyr 0.7+ · validé 0.10.0 | Requis : repère, unités et types mathématiques de Cyngine (publics) |
| CySokl 0.2+ (via CySkalyr) | Requis : nombres aléatoires reproductibles |
| [CyDSP](https://github.com/MrMybal/CyDSP) 0.4.x · développement 0.4.6 | Traitements DSP requis |
| [CyAudioCore](https://github.com/MrMybal/CyAudioCore) 0.2.x · développement 0.2.0 | Device et Files ; plugins et worker de plugins désactivés |

Ouvrir [Documentation/Documentation.html](Documentation/Documentation.html#/fr/overview) depuis le dépôt téléchargé pour lire le manuel anglais/français. Conserver son dossier `DocData/` à côté ; la lecture n'exige ni serveur ni Node.js. La vue des fichiers GitHub n'exécute pas le lecteur HTML.

## Sources, compilation et intégration

```sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
python scripts/build.py --preset windows-x64 --prefix-path /path/to/dependency-prefix --install
```

Utiliser `--preset linux-x64` sous Linux. Pour des sources de dépendances ailleurs, remplacer `--prefix-path` par `-D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore`.

<details>
<summary>Presets locaux et validation</summary>

Les presets `windows-x64-local` et `linux-x64-local` attendent CyDSP et CyAudioCore deux niveaux au-dessus de la racine de CyPhonyr, et CySokl et CySkalyr à côté de CyPhonyr. `scripts/deps.py` construit CySokl et CySkalyr depuis le dernier commit de ces dépôts dans `build/deps/`. Le preset Windows local active tests, exemples et mesures.

```sh
python scripts/build.py
python scripts/validate.py --measure
python scripts/validate.py --toolchain clang-cl --config RelWithDebInfo --asan
```

Le [guide de validation pour développeurs](docs/Validation.md) décrit les chaînes de compilation, sanitizers, suites de régression et résultats par plateforme.

</details>

Consommer le paquet installé en dirigeant `CMAKE_PREFIX_PATH` vers son préfixe :

```cmake
find_package(CyPhonyr 0.2 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
```

| Cible | Contenu |
| --- | --- |
| `CyPhonyr::Core` | Moteur complet et rendu hors ligne ; CySkalyr et CyDSP |
| `CyPhonyr::Device` | Core, sortie matérielle et fichiers audio |
| `CyPhonyr::CyPhonyr` | Core et Device si compilé |
| `CyPhonyr::CyKive` / `CyFold` / `CyphysBridge` | Squelettes de ponts optionnels, OFF par défaut |

Commencer par l'[exemple complet de premier son](Documentation/Documentation.html#/fr/quickstart/first-sound) et le [contrat d'exécution](Documentation/Documentation.html#/fr/runtime/threads). Configurer Core seul avec `CYPHONYR_BUILD_DEVICE=OFF`. Le contrôle utilise un thread de jeu et un thread audio ; préallouer les tampons avant le rendu.

---

## Licence

CyPhonyr utilise la [licence MIT](LICENSE), copyright © 2026 MrMybal CyberAlien. Conserver les notices complètes des dépendances et les [notices des composants du manuel](third_party/DocumentationNotices.md).

| Bibliothèque · sources | Licence · texte | Utilisation / périmètre |
| --- | --- | --- |
| CySkalyr, CySokl | MIT | Mathématiques, repère, unités et nombres aléatoires requis |
| [CyDSP](https://github.com/MrMybal/CyDSP) | [MIT](https://github.com/MrMybal/CyDSP/blob/main/LICENSE) et [notices tierces](https://github.com/MrMybal/CyDSP/tree/main/third_party/licenses) | DSP requis ; algorithmes adaptés et composants SOFA optionnels conservent leurs notices |
| [CyAudioCore](https://github.com/MrMybal/CyAudioCore) | [MIT](https://github.com/MrMybal/CyAudioCore/blob/main/LICENSE) et [notices tierces](https://github.com/MrMybal/CyAudioCore/tree/main/third_party/licenses) | Device/Files uniquement ; miniaudio sous MIT-0 ; codecs CHOC sous ISC, BSD-3-Clause et conditions de domaine public minimp3 |
| [CyInsightLib](https://github.com/MrMybal/CyInsightLib) 0.1.0 | [MIT](third_party/licenses/CyInsightLib.txt) | Runtime partagé optionnel avec `CYPHONYR_TRACE=ON` |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](third_party/licenses/CyDoc.txt) | Lecteur hors ligne et génération du manuel ; séparés du moteur |
| [marked](https://github.com/markedjs/marked), [PrismJS](https://github.com/PrismJS/prism), [esbuild](https://github.com/evanw/esbuild) | [Notices MIT](third_party/DocumentationNotices.md) | Génération du manuel uniquement |

## Références et liens

- [Manuel français](Documentation/Documentation.html#/fr/overview) · [English manual](Documentation/Documentation.html#/en/overview).
- [Notes de version](VERSION.fr.md) · [Contrat d'intégration](docs/ConsumerHandoff.md) · [Migration depuis la 0.1](docs/MigrationTo0.2.md) · [Architecture](docs/Architecture.md).
- [Dépôt source](https://github.com/MrMybal/CyPhonyr) · [Suivi des problèmes](https://github.com/MrMybal/CyPhonyr/issues).
