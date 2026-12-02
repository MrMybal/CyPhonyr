---
id: licenses
title: Licences et dépendances
description: Comprendre les notices du moteur, des périphériques et du manuel.
section: Manuel
order: 11
sourceRevision: 2
parent: overview
---

## Application {#application}

CyPhonyr utilise la licence MIT, copyright 2026 MrMybal CyberAlien. Conserver le fichier `LICENSE` complet livré avec la bibliothèque. Les composants tiers gardent leurs conditions.

## Moteur {#engine}

| Composant | Licence | Périmètre |
| --- | --- | --- |
| CyDSP 0.4.x | MIT et notices tierces | DSP requis ; développement avec 0.4.6 |
| CyAudioCore 0.2.x | MIT et notices tierces | Devices et Files ; développement avec 0.2.0 |
| miniaudio via CyAudioCore | Alternative MIT-0 choisie | Backend matériel |
| Codecs CHOC via CyAudioCore | ISC, BSD-3-Clause et conditions de domaine public minimp3 | Fichiers audio |
| CyInsightLib 0.1.0 | MIT | Runtime partagé de traces optionnel ; session appartenant à l’application |

Conserver notices/manifestes complets des dépendances, dont algorithmes adaptés de CyDSP et composants SOFA optionnels s'ils sont activés. L'hébergement de plugins est désactivé dans le profil moteur de jeu. Ce tableau indexe les composants sans remplacer leurs textes de licence.

## Documentation {#documentation}

Le lecteur est produit avec CyDoc 0.2.0 (MIT). Marked 17.0.6, PrismJS 1.30.0 et esbuild 0.25.12 (MIT) compilent le Markdown, colorent le code et regroupent le lecteur pendant la génération. Ils sont séparés du moteur. Aucun module de médias optionnel n'est actif ; Three.js n'est pas nécessaire.

Les notices complètes accompagnent cet export sous `DocData/assets/notices/` et le dépôt source sous `third_party/licenses/`.
