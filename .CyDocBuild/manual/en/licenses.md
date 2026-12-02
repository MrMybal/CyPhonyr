---
id: licenses
title: Licenses and dependencies
description: Understand engine, device and documentation notices.
section: Manual
order: 11
revision: 2
parent: overview
---

## Application {#application}

CyPhonyr uses the MIT license, copyright 2026 MrMybal CyberAlien. Retain the full `LICENSE` distributed with the library. Third-party components keep their own terms.

## Engine {#engine}

| Component | License | Scope |
| --- | --- | --- |
| CyDSP 0.4.x | MIT plus third-party notices | Required DSP; development uses 0.4.6 |
| CyAudioCore 0.2.x | MIT plus third-party notices | Devices and Files; development uses 0.2.0 |
| miniaudio via CyAudioCore | MIT-0 selected alternative | Hardware backend |
| CHOC codecs via CyAudioCore | ISC, BSD-3-Clause and minimp3 public-domain terms | Audio files |
| CyInsightLib 0.1.0 | MIT | Optional shared tracing runtime; application-owned session |

Preserve complete dependency notices/manifests, including adapted CyDSP algorithms and optional SOFA components when enabled. Plugin hosting is disabled in the game-engine profile. This table indexes components and does not replace their license texts.

## Documentation {#documentation}

The reader is generated with CyDoc 0.2.0 (MIT). Marked 17.0.6, PrismJS 1.30.0 and esbuild 0.25.12 (MIT) compile Markdown, highlight code and bundle the reader at build time. They are separate from the engine runtime. No optional media module is enabled; Three.js is unnecessary.

Full notices accompany this export under `DocData/assets/notices/` and the source repository under `third_party/licenses/`.
