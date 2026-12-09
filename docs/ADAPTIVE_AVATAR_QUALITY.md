# Adaptive avatar quality policy

## Purpose

AutoMindAI converts the existing hardware capability profile into a conservative
avatar-rendering recommendation. This first implementation is a portable C++20
policy contract; it does not directly edit Unreal Engine configuration or
change operating-system settings.

## Quality mapping

| Tier | Screen percentage | Texture pool budget | Shadows | Effects | Hair | Animation update |
|---|---:|---:|---:|---:|---|---:|
| Minimal | 60% | 512 MiB | Off | Low/off | Cards | 15 Hz |
| Balanced | 80% | 1024 MiB | Medium | Medium | Cards | 20 Hz |
| High | 100% | 2048 MiB | High | High | Strands | 60 Hz |

These are initial policy targets, not guaranteed frame-rate promises. The
Unreal adapter must translate them to project-specific Device Profiles and
Scalability settings, then measure frame time and memory before claiming the
target is achieved.

## Safety and precedence

1. An active ECU/diagnostic transaction prevents quality changes. The current
   rendering configuration remains in place and background rendering work is
   disabled by this policy.
2. Critical thermal state forces Minimal quality, even when the user requests
   High.
3. The user's manual choice may reduce quality at any time. It cannot exceed
   the hardware tier currently allowed by select_runtime_profile.
4. Battery and thermal constraints disable heavy background rendering and
   reduce animation update rate.
5. A detected graphics adapter is distinct from a supported GPU compute runtime: graphics presence can enable 3D avatar rendering, while local AI inference still requires a separate compute probe.
6. Unknown hardware data is not treated as proof of high-end capability.
7. The policy is advisory and reversible. It does not install drivers, change
   firmware, overclock, modify power plans, or alter diagnostic/ECU data.

## Unreal Engine integration contract

The Unreal companion should receive a versioned avatar.quality.recommendation
payload containing: policy version, tier, screen percentage, texture-pool
budget, shadow/effect levels, hair mode, animation update rate, and the
apply_changes/safety_limited flags.

## Current adapter status

The desktop host sends this payload after the Unreal companion authenticates.
The v1 protocol validates every required field and rejects unsupported versions,
out-of-range values, unknown tiers and unknown hair modes.

The Unreal C++ subsystem currently:
- applies screen percentage, texture-pool budget, shadow, effects and
  post-processing scalability console variables only when apply_changes is true;
- snapshots each console variable's previous value once and restores those
  values when the companion is stopped or deinitialized;
- applies the recommended update interval to the facial animation component and restores its previous tick interval on shutdown;
- caches the latest recommendation and replays it to avatar actors that bind
  after the first network event, avoiding a startup-order race;
- broadcasts the validated JSON recommendation to Blueprint through
  OnAvatarQualityReceived so the project's MetaHuman Blueprint can map hair
  cards/strands and avatar visibility to its actual groom/mesh assets;
- leaves the current rendering settings untouched when apply_changes is false;
- emits a reset event so Blueprint can restore project-specific groom/visibility settings when the companion stops.

MetaHuman-specific hair/visibility still requires project Blueprint mapping;
the repository does not yet include a real MetaHuman groom asset to switch.
Diagnostic-transaction state is supported by the policy API, but the desktop
application has not yet connected a live ECU transaction-state provider to it.
The current startup recommendation therefore uses the non-transaction-active
default. These are explicit follow-up integration items.

The adapter is not yet validated in a native Unreal Engine 5.6 build or on a
real MetaHuman asset. It also does not claim measured frame-rate improvements.
The UE editor/build and runtime rollback checks remain required before release.
