"""Read-only diagnostics; never installs packages, downloads models or starts training."""
import argparse, importlib.util, json, platform, shutil, sys

def _check_dpo_api():
    """Import the actual TRL DPO entry points; find_spec alone misses broken optional imports."""
    try:
        from trl import DPOTrainer, DPOConfig  # noqa: F401
        return True, None
    except Exception as exc:
        return False, f"{type(exc).__name__}: {str(exc)[:180]}"


def collect_report(require_gpu=False):
    core_names = ("fastapi", "uvicorn", "pydantic", "filelock", "httpx")
    ml_names = ("torch", "transformers", "peft", "trl", "accelerate", "datasets", "bitsandbytes", "safetensors")
    core = {name: importlib.util.find_spec(name) is not None for name in core_names}
    ml = {name: importlib.util.find_spec(name) is not None for name in ml_names}
    cuda = False; torch_version = None; cuda_version = None
    if ml["torch"]:
        try:
            import torch
            torch_version = torch.__version__; cuda_version = torch.version.cuda; cuda = bool(torch.cuda.is_available())
        except Exception as exc:
            ml["torch"] = False; torch_version = f"import failed: {type(exc).__name__}"
    missing_core = [key for key, value in core.items() if not value]
    required_cpu = ("torch", "transformers", "peft", "accelerate", "datasets")
    missing_cpu = [key for key in required_cpu if not ml[key]]
    ready_cpu = not missing_core and not missing_cpu
    dpo_api_available, dpo_api_error = _check_dpo_api() if ml["trl"] else (False, None)
    ready_dpo = ready_cpu and ml["trl"] and dpo_api_available
    blockers = (["missing core packages: " + ", ".join(missing_core)] if missing_core else []) + \
               (["missing CPU training packages: " + ", ".join(missing_cpu)] if missing_cpu else [])
    if ready_cpu and ml["trl"] and not dpo_api_available:
        blockers.append("TRL DPO API import failed: " + str(dpo_api_error))
    if require_gpu and not cuda:
        blockers.append("CUDA GPU is required but unavailable")
    return {
        "python": sys.version.split()[0], "platform": platform.platform(),
        "core_packages": core, "ml_packages": ml, "torch_version": torch_version,
        "cuda_version": cuda_version, "cuda_available": cuda,
        "tools": {"cmake": shutil.which("cmake") is not None, "docker": shutil.which("docker") is not None},
        "dpo_api_available": dpo_api_available,
        "dpo_api_error": dpo_api_error,
        "blockers": blockers,
        "ready_for_cpu_training": ready_cpu,
        "ready_for_dpo_cpu": ready_dpo,
        "ready_for_qlora": ready_cpu and ml["bitsandbytes"] and cuda,
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true"); parser.add_argument("--require-gpu", action="store_true")
    args = parser.parse_args(); report = collect_report(args.require_gpu)
    print(json.dumps(report, ensure_ascii=False, indent=2) if args.json else
          f"CPU training: {'READY' if report['ready_for_cpu_training'] else 'NOT READY'}; CUDA: {report['cuda_available']}")
    return 1 if args.require_gpu and not report["cuda_available"] else 0

if __name__ == "__main__": raise SystemExit(main())
