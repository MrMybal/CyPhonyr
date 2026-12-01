# Migrating from CyPhonyr 0.1 to 0.2

CyPhonyr 0.2 adopts Cyngine's shared frame, units and math types (CySkalyr). Nothing is
converted for you at the API: every position, length, speed and physics quantity you pass
must already be in the new frame and units. This page lists everything a dependant has to
change. The behaviour of the engine is otherwise the same as 0.1.1.

## 1. Package

```cmake
find_package(CyPhonyr 0.2 CONFIG REQUIRED)   # was 0.1; pulls CySkalyr 0.7+ and CySokl 0.2+
```

* CyPhonyr now links CySkalyr (and, through it, CySokl) **PUBLIC**: their headers appear in
  the CyPhonyr API. `CyPhonyrConfig.cmake` finds them with `find_dependency`; put their
  install prefixes on `CMAKE_PREFIX_PATH` along with CyDSP and CyAudioCore.
* One copy of CySkalyr and CySokl per process: link the same build (static or shared) that
  your other Cyngine libraries use.
* The package version is `SameMinorVersion`: a consumer asking for 0.1 does not find 0.2.

## 2. Frame and units

| | 0.1 | 0.2 |
| --- | --- | --- |
| Axes | +X forward, **+Y left**, +Z up, right-handed | +X forward, **+Y right**, +Z up, left-handed (as Unreal) |
| Length | metre | **centimetre** |
| Positive yaw (about +Z) | turns left | turns right |
| Velocity | m/s | cm/s |
| Impulse | N.s | kg.cm/s (1 N.s = 100 kg.cm/s) |
| Force | N | kg.cm/s² (1 N = 100 kg.cm/s²) |

Data coming from another Cyngine library (CyOrbe transforms, Cyphys contacts, CySkalyr
quaternions) is already in this frame: pass it through unchanged. Data from a tool that
works in metres, or in another handedness, is converted once, where it enters your
application, not at every call.

## 3. Types

| 0.1 (`cyphonyr::`) | 0.2 |
| --- | --- |
| `WorldPos` (double x, y, z, metres) | `cyskalyr::DVec3` (cm) |
| `Vec3f` | `cyskalyr::Vec3` (f32) |
| `Quatf` | `cyskalyr::Quat` (x, y, z, w) |
| `yawRotation(r)` | `cyskalyr::Quat::fromAxisAngle(cyskalyr::Vec3::up(), r)`: positive is now to the right |
| `length`, `distance`, `normalize`, `rotate` | `cyskalyr::length`, `cyskalyr::distance`, `cyskalyr::normalize`, `cyskalyr::rotate` |
| `RelativeGeometry`, `relativeTo()` | removed (internal); use `cyskalyr::toCameraRelative` if you need the same subtraction |

There are no aliases: code naming the 0.1 types no longer compiles, which is how every
call site that needs a unit change is found.

`ListenerState` and `EmitterState` list their members from the most aligned:
`orientation`, `position`, `velocity`. Use designated initialisers
(`{.position = p, .velocity = v}`); positional braces written for 0.1 no longer compile.

## 4. Renamed or rescaled members

| Member | 0.1 | 0.2 |
| --- | --- | --- |
| `Attenuation::minDistance` / `maxDistance` | 1 / 200 m | 100 / 20 000 cm |
| `SpatializerConfig::neuralDistance` / `hoaDistance` | 40 / 60 m | 4 000 / 6 000 cm |
| `SpatializerConfig::speedOfSound` | 343 m/s | 34 300 cm/s |
| `AcousticConfig::maxRayDistance` | 500 m | 50 000 cm |
| `AcousticConfig::defaultThickness` | 0.2 m | 20 cm |
| `DiffractionEdge::sourceToEdge`, `edgeToListener`, `edgeOffset`, `openingWidth` | m | cm |
| `AcousticRoomInfo::volumeCubicMetres` | m³ | **renamed** `volume`, cm³ (×10⁶) |
| `AcousticRoomInfo::surfaceSquareMetres` | m² | **renamed** `surfaceArea`, cm² (×10⁴) |
| `AcousticPortalDesc::lengthMetres` | m | **renamed** `length`, cm |
| `ContactImpactEvent::impulse` | N.s | kg.cm/s (×100) |
| `ContactImpactEvent::relativeNormalSpeed`, `tangentialSlideSpeed` | m/s | cm/s (×100) |
| `ContactImpactEvent::normalForce` | N | kg.cm/s² (×100) |
| `PhysicsMaterialDesc::roughnessSpacing` | 0.002 m | 0.2 cm |
| `PhysicsMaterialDesc::stiffness` | N/m | kg/s² (same number) |
| `ImpactSoundRule::minImpulse` / `slideThreshold` | 0.01 N.s / 0.05 m/s | 1 kg.cm/s / 5 cm/s |
| RTPC `physics_impulse` | N.s | kg.cm/s: **100 times** its former value |
| `ConcurrencyCandidate::distance` | m | cm |

Re-author RTPC curves bound to `physics_impulse` (multiply their x axis by 100) and any
attenuation, room or portal values stored in your own content.

## 5. Banks

`.cybank` files are format 2 (every distance in cm). Format 1 files are refused:
`NativeBankCodec::decode()` returns `Status::version_mismatch`, and
`NativeBankCodec::checkHeader()` reports the file version and a one-line explanation.
There is no compatibility reader: rebuild banks from their sources with 0.2 (re-import with
`importSoundFile`, convert the distances of your authoring data, `saveBankFile`).

## 6. Results that change

* `Random` cue nodes draw from `cysokl::Pcg32`: with the same `EngineConfig::randomSeed`,
  the sequence of picks differs from 0.1 (it is now the same on every platform).
* Gains, distance attenuation and Doppler use CySkalyr's exact functions: renders are the
  same bits on every platform and compiler (except the binaural path, whose filters come
  from CyDSP), and differ from 0.1 in their last bits.

## 7. Checklist

1. `find_package(CyPhonyr 0.2)`, CySkalyr and CySokl prefixes on `CMAKE_PREFIX_PATH`.
2. Replace the 0.1 types (section 3); fix every compile error by converting the value it
   points at to cm and to +Y right.
3. Convert stored content: attenuation, rooms, portals, physics thresholds, `physics_impulse`
   curves (section 4).
4. Rebuild every `.cybank`.
5. Listen to a scene with a source on the listener's right: it must come out of the right
   channel (an unconverted +Y puts it on the left).
