# Windows storage and Plug-and-Play inventory

## Scope

This module performs read-only enumeration of present disk interfaces and
Plug-and-Play devices. It records storage vendor/model/firmware revision,
bus type and capacity when the Windows APIs provide them. It also records
device description, manufacturer, hardware ID, class and driver provider/version
where available.

## Privacy and safety

- Device serial numbers, unique instance IDs and volume contents are not read.
- No SMART health verdict is inferred from capacity or model information.
- No driver installation, update, rollback, registry write or firmware change
  is performed.
- Missing or denied metadata remains empty/unknown; it is not guessed.
- PnP enumeration is bounded to 1024 present devices and disk enumeration to
  256 interfaces.

## Limitations

Driver provider metadata is read from the installed device class registry key;
it is not a verified signed-package publisher identity. A future driver advisor
must correlate hardware IDs with trusted vendor/catalog sources and signature
state before recommending any update. Storage health requires a separate
vendor-neutral health probe and must not be inferred from inventory data.
