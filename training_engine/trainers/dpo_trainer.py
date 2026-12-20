"""DPO training with runtime TRL API compatibility checks."""
from pathlib import Path
import inspect, json

def train_dpo(dataset_path, output_dir, use_qlora=False, model_id="Qwen/Qwen2.5-0.5B-Instruct", beta=0.1, epochs=1, lr=5e-5, lora_r=16):
    import torch
    from datasets import load_dataset
    from trl import DPOTrainer, DPOConfig
    from training_engine.data.dpo_builder import DPOBuilder
    from training_engine.trainers.qwen_loader import QwenLoader
    if not torch.isfinite(torch.tensor(float(beta))) or beta <= 0: raise ValueError("DPO beta must be finite and positive")
    if type(epochs) is not int or not 1 <= epochs <= 10: raise ValueError("DPO epochs must be between 1 and 10")
    if not torch.isfinite(torch.tensor(float(lr))) or not 0 < lr <= .01: raise ValueError("DPO learning rate is invalid")
    if type(lora_r) is not int or not 1 <= lora_r <= 256: raise ValueError("DPO LoRA rank is invalid")
    DPOBuilder.validate(Path(dataset_path))
    loader = QwenLoader(model_id, use_qlora, lora_r); model, tokenizer = loader.load(); model = loader.apply_lora(model)
    before = {name: param.detach().cpu().clone() for name, param in model.named_parameters() if param.requires_grad}
    dataset = load_dataset("json", data_files=str(dataset_path), split="train")
    parameters = inspect.signature(DPOTrainer.__init__).parameters
    tokenizer_arg = {"processing_class": tokenizer} if "processing_class" in parameters else (
        {"tokenizer": tokenizer} if "tokenizer" in parameters else None)
    if tokenizer_arg is None: raise RuntimeError("installed TRL DPOTrainer API is unsupported")
    config = DPOConfig(output_dir=str(output_dir), beta=beta, per_device_train_batch_size=1,
        gradient_accumulation_steps=4, num_train_epochs=epochs, learning_rate=lr,
        logging_steps=5, save_strategy="no", report_to="none", remove_unused_columns=False)
    trainer = DPOTrainer(model=model, args=config, train_dataset=dataset, **tokenizer_arg)
    result = trainer.train(); loss = float(result.training_loss)
    if not torch.isfinite(torch.tensor(loss)): raise RuntimeError("DPO training produced non-finite loss")
    changed = [name for name, param in trainer.model.named_parameters() if name in before and not torch.equal(before[name], param.detach().cpu())]
    if not changed: raise RuntimeError("DPO training did not modify trainable parameters")
    output = Path(output_dir); output.mkdir(parents=True, exist_ok=True)
    trainer.model.save_pretrained(output, safe_serialization=True); tokenizer.save_pretrained(output)
    (output / "training_verify.json").write_text(json.dumps({
        "mode":"dpo", "changed_tensors":len(changed), "training_loss":loss,
        "dataset_rows":len(dataset), "base_model":model_id, "beta":beta, "epochs":epochs, "learning_rate":lr, "lora_rank":lora_r}, indent=2, allow_nan=False), encoding="utf-8")
    return str(output)
