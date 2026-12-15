# UE 5.6 native validation run request

This marker intentionally triggers `.github/workflows/ue56-native-validation.yml` on the trusted `ci/ue56-native-validation` branch. It does not modify runtime code, assets, the MHR rig, skin weights, or production content.

The workflow validates the UE 5.6 sample build and native import of the official 126-bone Meta MHR FBX set. It does not import or anatomically classify the 40-component skull review mesh.
