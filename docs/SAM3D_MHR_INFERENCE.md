# SAM 3D Body / MHR inference worker

The resident process in `tools/sam3d_mhr_worker.py` accepts newline-delimited JSON frames and returns the model's native 72-value `expr_params` vector. It preserves signed MHR values and does not invent or average coefficients.

## Upstream and licensing

- SAM 3D Body: https://github.com/facebookresearch/sam-3d-body
- MHR: https://github.com/facebookresearch/MHR
- SAM 3D Body code and weights use Meta's SAM License. Check its terms before redistribution. Checkpoint access must be requested on Hugging Face.
- MHR itself is Apache-2.0. Preserve its license and attribution when redistributing MHR materials.

## Runtime requirements

Use the upstream `INSTALL.md` environment (Python 3.11 and its pinned dependencies). The current upstream estimator sends inference batches to CUDA, so this worker requires CUDA-enabled PyTorch and a compatible NVIDIA GPU. Real model inference is not covered by the repository's contract tests.

The upstream estimator is image-based, not a temporal face tracker. When no `bbox` is supplied, it treats the entire frame as one person crop. For a camera frame containing multiple people, pass the selected person's `bbox=[x1,y1,x2,y2]` in pixel coordinates. The worker does not claim multi-person identity tracking across frames.

## Model files and startup

Download the checkpoint and assets from the Hugging Face model repository after access is approved. The MHR argument must be the model file `assets/mhr_model.pt`, not the containing directory. The checkpoint's directory or its parent must also contain `model_config.yaml`, as expected by upstream `load_sam_3d_body`.

```powershell
python tools/sam3d_mhr_worker.py --checkpoint C:\Models\sam-3d-body-dinov3\model.ckpt --mhr-model C:\Models\sam-3d-body-dinov3\assets\mhr_model.pt
```

The first stdout line after successful initialization is a JSON ready message. Model diagnostic output is redirected to stderr so stdout remains a clean machine-readable channel.

## Frame protocol

Send one JSON object per line:

```json
{"command":"frame","frame_id":1,"timestamp_ms":33,"image_b64":"...","bbox":[100,40,600,700]}
```

`bbox` is optional; when present it must be a finite, non-empty xyxy rectangle inside the decoded frame. Images must be JPEG or PNG, 64..4096 pixels per dimension, and no larger than 5 MiB decoded. Input lines are bounded to 7 MiB, and frame IDs must increase strictly. On no detected output, the worker emits `avatar.mhr.expression.cleared`.

## Integration boundary

Output events contain raw signed coefficients with `coefficient_domain=mhr_signed`. The current Unreal ingress clamps external values to [0,1]. Do not connect this worker directly until a signed-MHR-to-avatar mapping policy is reviewed and tested. The Qt/Companion host must capture frames, manage worker lifecycle/backpressure, and forward events through the authenticated Companion protocol.

The worker does not capture a camera or open a WebSocket itself.
