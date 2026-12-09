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

The UE side must:
- apply the recommendation only when apply_changes is true;
- preserve a user override and save it separately from automatically selected
  quality;
- avoid synchronous shader compilation or asset streaming during ECU work;
- apply settings on the game thread and retain the previous settings for rollback;
- report measured frame time, GPU memory pressure and applied profile;
- reject unknown policy versions and out-of-range values.

This contract is not proof of a running Unreal Engine 5.6 integration. UE-side
application and MetaHuman validation remain a separate required test.
