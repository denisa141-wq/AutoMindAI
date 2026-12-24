# ECU Binary Inspector — read-only

## Included functions

- Open a BIN/EEPROM file through Android Storage Access Framework using read permission only.
- Reject empty files and files larger than 16 MiB before analysis.
- Display file size and SHA-256.
- HEX dump (16 rows × 8 bytes) and HEX byte-pattern search.
- Compare two files and report contiguous differing ranges, including an unmatched tail.
- Search heuristic Bosch-style 10-digit ASCII identifiers for four-digit prefixes such as `0281` and `1037`.
- Extract printable ASCII strings.
- Find repeated aligned blocks while ignoring constant-fill blocks; scanning is capped at 100,000 blocks and the UI reports truncation.
- Preview unsigned 16-bit little-endian values as a raw table and display a 2D heatmap or 3D wireframe.

## Strict read-only boundary

The module has no API or UI for editing bytes, patching, saving modified images, checksumming modified images, flashing, writing EEPROM, or communicating with an ECU. It reads from a `ContentResolver` input stream and holds an immutable defensive copy in memory. The activity is `exported=false`; document selection is delegated to Android's system picker.

## Interpretation limits

- Bosch HW/SW identifier patterns are heuristic ASCII searches, not validated ECU identification.
- `UInt16 LE` is a raw preview only. It does not infer axis dimensions, signedness, factor, offset, endian variants, scaling, checksum, or calibration metadata.
- The module is not a DAMOS/A2L/WinOLS parser and must not be used to infer safe calibration changes.
- 2D/3D views visualize raw table values; they do not prove that the selected offset is a real calibration map.
- The 16 MiB cap is an intentional mobile safety limit.

## Integration

`MainActivity` routes the existing “ECU / Flash / EEPROM” navigation item to `EcuBinaryInspectorActivity`. The manifest registers the activity as non-exported. No new storage or network permission is added.
