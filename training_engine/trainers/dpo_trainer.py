"""DPO training with strict preflight validation and runtime TRL API compatibility checks."""
from pathlib import Path
import inspect
import json
import math
import numbers

DPO_MAX_LENGTH = 1024


def _finite_positive_number(value, name, maximum=None):
    if isinstance(value, bool) or not isinstance(value, numbers.Real):
        raise ValueError(f"{name} must be a finite number")
    try:
        finite = math.isfinite(float(value))
    except (OverflowError, TypeError, ValueError):
        finite = False
    if not finite or value <= 0 or (maximum is not None and value > maximum):
        bound = f" and at most {maximum}" if maximum is not None else ""
        raise ValueError(f"{name} must be finite, positive{bound}")


def _device_precision_options(torch_module):
    """Select explicit CPU/GPU, precision and pinned-memory flags for Transformers 5."""
    cuda_available = bool(torch_module.cuda.is_available())
    bf16_available = bool(cuda_available and torch_module.cuda.is_bf16_supported())
    return {
        "use_cpu": not cuda_available,
        "fp16": bool(cuda_available and not bf16_available),
        "bf16": bf16_available,
        "dataloader_pin_memory": cuda_available,
    }


def _ensure_prompt_completion_boundary(prompt: str) -> str:
    """Keep BPE tokenization of a prompt stable when a completion is appended."""
    if not isinstance(prompt, str) or not prompt.strip():
        raise ValueError("DPO prompt must be a non-empty string")
    return prompt if prompt[-1].isspace() else prompt + "\n"


def _validate_dpo_prompt_budget(tokenizer, prompt: str, max_length: int = DPO_MAX_LENGTH):
    """Normalize and validate a prompt leaves at least one completion token."""
    if type(max_length) is not int or max_length < 2:
        raise ValueError("DPO max_length must be an integer of at least 2")
    normalized = _ensure_prompt_completion_boundary(prompt)
    prompt_ids = tokenizer(text=normalized)["input_ids"]
    if not prompt_ids:
        raise ValueError("DPO prompt tokenized to an empty sequence")
    if len(prompt_ids) >= max_length:
        raise ValueError(
            f"DPO prompt exceeds the {max_length - 1}-token budget and leaves no room for a completion"
        )
    return normalized, list(prompt_ids)


def train_dpo(dataset_path, output_dir, use_qlora=False, model_id="Qwen/Qwen3-0.6B",
              beta=0.1, epochs=1, lr=5e-5, lora_r=16):
    # Reject invalid configuration before importing heavyweight ML dependencies.
    if type(use_qlora) is not bool:
        raise ValueError("use_qlora must be a boolean")
    if not isinstance(model_id, str) or not model_id.strip():
        raise ValueError("model_id must be a non-empty model identifier or local path")
    _finite_positive_number(beta, "DPO beta")
    _finite_positive_number(lr, "DPO learning rate", maximum=0.01)
    if type(epochs) is not int or not 1 <= epochs <= 10:
        raise ValueError("DPO epochs must be an integer between 1 and 10")
    if type(lora_r) is not int or not 1 <= lora_r <= 256:
        raise ValueError("DPO LoRA rank must be an integer between 1 and 256")

    from training_engine.data.dpo_builder import DPOBuilder
    DPOBuilder.validate(Path(dataset_path))

    import torch
    from datasets import load_dataset
    from trl import DPOTrainer, DPOConfig
    from training_engine.trainers.qwen_loader import QwenLoader

    loader = QwenLoader(model_id, use_qlora, lora_r)
    model, tokenizer = loader.load()
    model = loader.apply_lora(model)
    before = {name: param.detach().cpu().clone() for name, param in model.named_parameters() if param.requires_grad}
    dataset = load_dataset("json", data_files=str(dataset_path), split="train")
    # TRL tokenizes prompt and prompt+completion separately. A prompt ending
    # directly before the first completion character can change its final BPE
    # token; the trainer then drops a token from the completion boundary.
    # Add a deterministic newline in memory without modifying the signed source
    # dataset or its provenance manifest.
    dataset = dataset.map(lambda row: {
        "prompt": _validate_dpo_prompt_budget(tokenizer, row["prompt"])[0]
    })
    parameters = inspect.signature(DPOTrainer.__init__).parameters
    tokenizer_arg = {"processing_class": tokenizer} if "processing_class" in parameters else (
        {"tokenizer": tokenizer} if "tokenizer" in parameters else None)
    if tokenizer_arg is None:
        raise RuntimeError("installed TRL DPOTrainer API is unsupported")
    # Transformers 5 requires an explicit CPU selection on CPU-only hosts.
    # Preserve mixed precision only when an actual CUDA device supports it.
    config = DPOConfig(output_dir=str(output_dir), beta=beta, per_device_train_batch_size=1,
        gradient_accumulation_steps=4, num_train_epochs=epochs, learning_rate=lr,
        logging_steps=5, save_strategy="no", report_to="none", remove_unused_columns=False,
        max_length=DPO_MAX_LENGTH, truncation_mode="keep_start",
        **_device_precision_options(torch))
    trainer = DPOTrainer(model=model, args=config, train_dataset=dataset, **tokenizer_arg)
    result = trainer.train()
    loss = float(result.training_loss)
    if not torch.isfinite(torch.tensor(loss)):
        raise RuntimeError("DPO training produced non-finite loss")
    changed = [name for name, param in trainer.model.named_parameters()
               if name in before and not torch.equal(before[name], param.detach().cpu())]
    if not changed:
        raise RuntimeError("DPO training did not modify trainable parameters")
    output = Path(output_dir)
    output.mkdir(parents=True, exist_ok=True)
    trainer.model.save_pretrained(output, safe_serialization=True)
    tokenizer.save_pretrained(output)
    (output / "training_verify.json").write_text(json.dumps({
        "mode": "dpo", "changed_tensors": len(changed), "training_loss": loss,
        "dataset_rows": len(dataset), "base_model": model_id, "beta": beta,
        "epochs": epochs, "learning_rate": lr, "lora_rank": lora_r
    }, indent=2, allow_nan=False), encoding="utf-8")
    return str(output)
