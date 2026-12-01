---
id: overview
title: CyPhonyr
description: A standalone C++20 game audio engine for large worlds.
section: Manual
order: 0
revision: 3
---

## Choose your starting point {#start}

CyPhonyr 0.2.1 is a static C++20 library for game and engine developers. It combines events, voice management, mixing, interactive music and 3D acoustics. Render through a device or into a preallocated buffer without a sound card.

1. [Build and install](doc:installation#build) with CySkalyr, CyDSP and CyAudioCore. Coming from 0.1, read [upgrading from 0.1](doc:installation#upgrade) first.
2. [Render a first sound](doc:quickstart#first-sound) without external assets.
3. [Integrate the frame loop](doc:runtime#frame-loop).
4. Add [events](doc:events#catalog), [music](doc:music#segments), [spatial audio](doc:spatial#outputs) and [banks](doc:banks#pipeline).

## Features {#features}

Events resolve cue graphs into voices; RTPCs, switches and states adapt them to gameplay. Thousands of virtual voices share a bounded pool of physical DSP slots. The hierarchical mixer combines bus gains, snapshots, dialogue ducking, reverb and a master limiter.

CyPhonyr uses Cyngine's frame and units through CySkalyr: +X forward, +Y right, +Z up, left-handed, 1 unit = 1 cm. World positions are `cyskalyr::DVec3` values in double precision until conversion to listener-relative coordinates. Binaural HRTF, optional NeuralHRTF, higher-order ambisonics and speaker VBAP cover headphones and multichannel output. Host geometry drives occlusion, diffraction, portals and early reflections; contacts drive impacts and sliding sounds.

CyPhonyr depends on CySkalyr (with CySokl), CyDSP and, for devices/files, CyAudioCore. Cyngine, CyKive, CyFold and Cyphys are not required; the optional bridge targets remain skeletons. Read [compatibility and limits](doc:troubleshooting#limits) before integration.

## Reading and license {#manual}

Use the page tree or Ctrl+K to search. English and French share page and section addresses. The complete exported folder opens from local files. See [licenses and dependencies](doc:licenses#application).
