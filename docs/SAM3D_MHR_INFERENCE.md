# SAM 3D Body / MHR inference worker

The worker in `tools/sam3d_mhr_worker.py` is a resident newline-delimited JSON process. It accepts one encoded image frame per request and returns the official SAM 3D Body `expr_params` vector (72 coefficients) in the original signed MHR parameter domain. It does not synthesize coefficients or average multiple people.

## Upstream and licensing

- SAM 3D Body: https://github.com/facebookresearch/sam-3d-body
- MHR: https://github.com/facebookresearch/MHR
- SAM 3D Body code and weights use Meta's SAM License, not Apache-2.0. Review its terms before redistribution. The user must request access to the Hugging Face checkpoint.
- MHR itself is Apache-2.0. Keep its license and attribution when redistributing MHR materials.

## Runtime constraints

The upstream `SAM3DBodyEstimator.process_one_image` currently moves its inference batch to CUDA. This worker therefore fails closed unless PyTorch can access CUDA. CPU support is not claimed. A frame is processed independently; this is image-based HMR, not a temporal face tracker. A future low-latency camera path needs frame pacing, temporal smoothing/tracking and a measured target GPU profile.

## Setup

Follow upstream `INSTALL.md` and request checkpoint access. Install the upstream package and its pinned dependencies in a dedicated environment. Download the checkpoint and its MHR assets locally, then run:

```powershell
python tools/sam3d_mhr_worker.py --checkpoint C:\Models\sam-3d-body\model.ckpt --mhr-assets C:\Models\sam-3d-body\assets
```

The worker emits `{"ready":true,...}` after model initialization. Send newline-delimited JSON:

```json
{"command":"frame","frame_id":1,"timestamp_ms":33,"image_b64":"..."}
```

The image must be JPEG or PNG, 64..4096 pixels per dimension, and no larger than 5 MiB decoded. Frame IDs must increase strictly. If no person is detected, the worker emits `avatar.mhr.expression.cleared`.

## Important integration boundary

The worker emits raw signed MHR coefficients with `coefficient_domain=mhr_signed`. The current Unreal ingress clamps coefficients to [0,1] and the existing avatar morph writer uses unit weights. Do not connect this worker directly to that ingress until a reviewed signed-MHR-to-avatar mapping policy is implemented and tested. This is intentionally called out rather than silently discarding negative coefficients.

The worker does not capture a camera or open a WebSocket itself. The Qt/Companion host must capture frames, pass them to this worker, and forward the returned event over the authenticated Companion protocol.
