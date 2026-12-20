"""Manual, holdout-gated learning cycle. Never activates a candidate model."""
import argparse, hashlib, json, math, time
from pathlib import Path
from training_engine.data.builder import validate_synthetic_manifest
from training_engine.eval.evaluator import evaluate
from training_engine.trainers.sft_trainer import train_lora
from training_engine.registry.checkpoint_manager import CheckpointManager

def run_cycle(training_file: Path, holdout_file: Path, model_id: str,
              registry: Path, output: Path, use_qlora=False, max_regression=0.05):
    training_file, holdout_file = Path(training_file), Path(holdout_file)
    if type(use_qlora) is not bool:
        raise ValueError("use_qlora must be a boolean")
    if not isinstance(model_id, str) or not model_id.strip():
        raise ValueError("model_id must be a non-empty model identifier or local path")
    if isinstance(max_regression, bool) or not isinstance(max_regression, (int, float)) or not math.isfinite(max_regression) or not 0 <= max_regression <= 1:
        raise ValueError("max_regression must be a finite number between 0 and 1")
    validate_synthetic_manifest(training_file, "sft")
    validate_synthetic_manifest(holdout_file, "sft")
    if hashlib.sha256(training_file.read_bytes()).digest() == hashlib.sha256(holdout_file.read_bytes()).digest():
        raise RuntimeError("training and holdout datasets must be independent")
    training_rows = [json.loads(line) for line in training_file.read_text(encoding="utf-8").splitlines() if line.strip()]
    holdout = [json.loads(line) for line in holdout_file.read_text(encoding="utf-8").splitlines() if line.strip()]
    if {(row["input"], row["output"]) for row in training_rows}.intersection(
            (row["input"], row["output"]) for row in holdout):
        raise RuntimeError("training and holdout contain overlapping synthetic samples")
    # Evaluator owns response-only tokenization and requires structured SFT rows.
    baseline = evaluate(model_id, None, holdout)
    adapter = train_lora(str(training_file), str(output / f"run_{int(time.time())}"), use_qlora, model_id)
    candidate = evaluate(model_id, adapter, holdout)
    if candidate > baseline + max_regression:
        raise RuntimeError(f"candidate rejected: holdout loss regressed {baseline:.5f} -> {candidate:.5f}")
    metrics = {"holdout_loss_before":baseline, "holdout_loss_after":candidate,
               "holdout_sha256":hashlib.sha256(holdout_file.read_bytes()).hexdigest()}
    return CheckpointManager(registry).register(Path(adapter), metrics, model_id)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--training", type=Path, required=True); parser.add_argument("--holdout", type=Path, required=True)
    parser.add_argument("--model", required=True); parser.add_argument("--registry", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True); parser.add_argument("--qlora", action="store_true")
    args = parser.parse_args()
    print(run_cycle(args.training, args.holdout, args.model, args.registry, args.output, args.qlora))
