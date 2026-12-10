# Russian speech articulation mapping

The speech pipeline accepts provider phoneme alignment when available. It maps Russian IPA phones to tongue-specific articulation classes; the text-to-viseme fallback remains approximate and must not be treated as phonetic ground truth.

| Event | Primary gesture | Unreal controls |
|---|---|---|
| RU_DENTAL | Tongue tip approaches upper teeth/alveolar ridge | TongueTipRaise |
| RU_PALATAL | Tongue body/front raises toward hard palate | TongueFrontRaise, TongueMidRaise |
| RU_SIBILANT | Narrow central groove and anterior constriction | TongueGroove, TongueTipRaise |
| RU_POSTALVEOLAR | Raised/retracted tongue front for ш, ж, ч, щ-like phones | TongueFrontRaise, TongueMidRaise, small TongueCurl |
| RU_VELAR | Back of tongue raises toward soft palate | TongueBackRaise |
| RU_TRILL | Tongue tip is positioned for alveolar vibration | TongueTipRaise, TongueTrill |
| RU_LATERAL | Lateral airflow around a raised tongue tip | TongueTipRaise, TongueLateral |

Existing broad visemes (PP, FF, vowels, etc.) remain supported. New RU_* events are additive protocol values accepted by both the host validator and Unreal receiver.

## Coverage and limitations

The fallback maps all 33 Cyrillic letters into broad mouth/tongue classes. Ъ and Ь are modifiers, not independent sounds. Е, Ё, Ю, Я depend on word position and preceding consonant; they cannot be accurately assigned a single pose from the letter alone. Prefer TTS phoneme alignment (IPA/MFA) for timing and hard/soft distinctions.

The seven added controls are configurable suggestions, not guaranteed MetaHuman controls. The selected face rig must expose matching curves or map them in its Animation Blueprint. A control absent from the rig has no visible effect. The component produces normalized curves; it does not create missing tongue geometry or prove anatomical realism.

Use one facial output path per avatar: MetaHuman Face Animation Blueprint curves OR morph-target output, never both writers on the same face mesh.
