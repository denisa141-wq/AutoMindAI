"""Supervised LoRA fine-tuning with response-only loss masking."""
from pathlib import Path
import json

def train_lora(dataset_path, output_dir, use_qlora=False, model_id="Qwen/Qwen2.5-0.5B-Instruct",
               epochs=1, lr=2e-4, lora_r=16, max_length=512, batch_size=2, grad_accum=4):
    if type(use_qlora) is not bool:
        raise ValueError("use_qlora must be a boolean")
    if type(max_length) is not int or not 16 <= max_length <= 32768:
        raise ValueError("max_length must be an integer between 16 and 32768")
    if type(epochs) is not int or not 1 <= epochs <= 10:
        raise ValueError("epochs must be an integer between 1 and 10")
    if type(batch_size) is not int or not 1 <= batch_size <= 64:
        raise ValueError("batch_size must be an integer between 1 and 64")
    if type(grad_accum) is not int or not 1 <= grad_accum <= 128:
        raise ValueError("grad_accum must be an integer between 1 and 128")
    if type(lora_r) is not int or not 1 <= lora_r <= 256:
        raise ValueError("lora_r must be an integer between 1 and 256")
    if isinstance(lr, bool) or not isinstance(lr, (int, float)) or not 0 < lr <= .01:
        raise ValueError("learning rate must be a finite number in (0, 0.01]")
    import math
    if not math.isfinite(float(lr)):
        raise ValueError("learning rate must be finite")
    from training_engine.data.builder import DatasetValidator
    from training_engine.trainers.qwen_loader import QwenLoader
    import torch
    from datasets import load_dataset
    from transformers import Trainer, TrainingArguments, DataCollatorForSeq2Seq
    DatasetValidator.validate(Path(dataset_path))
    loader = QwenLoader(model_id, use_qlora, lora_r); model, tokenizer = loader.load(); model = loader.apply_lora(model)
    before = {name: param.detach().cpu().clone() for name, param in model.named_parameters() if param.requires_grad}
    dataset = load_dataset("json", data_files=str(dataset_path), split="train")
    def tokenize(row):
        messages = [{"role":"system","content":row["instruction"]}, {"role":"user","content":row["input"]}, {"role":"assistant","content":row["output"]}]
        if getattr(tokenizer, "chat_template", None):
            prompt_ids = tokenizer.apply_chat_template(messages[:-1], tokenize=True, return_dict=False, add_generation_prompt=True)
            full_ids = tokenizer.apply_chat_template(messages, tokenize=True, return_dict=False, add_generation_prompt=False)
        else:
            prompt = f"### Instruction:\n{row['instruction']}\n### Input:\n{row['input']}\n### Response:\n"
            full = prompt + row["output"] + (tokenizer.eos_token or "")
            prompt_ids = tokenizer(prompt, add_special_tokens=True, truncation=True, max_length=max_length)["input_ids"]
            full_ids = tokenizer(full, add_special_tokens=True, truncation=True, max_length=max_length)["input_ids"]
        full_ids = full_ids[:max_length]
        if full_ids[:len(prompt_ids)] != prompt_ids[:len(full_ids)]:
            raise ValueError("prompt tokens are not a prefix of full sequence; refusing unsafe label masking")
        prompt_len = min(len(prompt_ids), len(full_ids)); labels = [-100] * prompt_len + full_ids[prompt_len:]
        if not any(token != -100 for token in labels): raise ValueError("sample has no supervised response tokens")
        return {"input_ids":full_ids, "attention_mask":[1] * len(full_ids), "labels":labels}
    tokenized = dataset.map(tokenize, remove_columns=dataset.column_names)
    if not len(tokenized): raise ValueError("tokenized dataset is empty")
    args = TrainingArguments(output_dir=str(output_dir), per_device_train_batch_size=batch_size,
        gradient_accumulation_steps=grad_accum, num_train_epochs=epochs, learning_rate=lr,
        logging_steps=5, save_strategy="epoch", report_to="none",
        fp16=bool(torch.cuda.is_available() and not torch.cuda.is_bf16_supported()),
        bf16=bool(torch.cuda.is_available() and torch.cuda.is_bf16_supported()),
        dataloader_pin_memory=bool(torch.cuda.is_available()),
        gradient_checkpointing=bool(use_qlora), remove_unused_columns=False)
    trainer = Trainer(model=model, args=args, train_dataset=tokenized,
        data_collator=DataCollatorForSeq2Seq(tokenizer=tokenizer, padding=True, label_pad_token_id=-100))
    result = trainer.train()
    loss = float(result.training_loss)
    if not torch.isfinite(torch.tensor(loss)): raise RuntimeError("training produced non-finite loss")
    changed = [name for name, param in model.named_parameters() if name in before and not torch.equal(before[name], param.detach().cpu())]
    if not changed: raise RuntimeError("training did not modify trainable parameters")
    output = Path(output_dir); output.mkdir(parents=True, exist_ok=True)
    model.save_pretrained(output, safe_serialization=True); tokenizer.save_pretrained(output)
    (output / "training_verify.json").write_text(json.dumps({
        "mode":"sft", "trainable_tensors":len(before), "changed_tensors":len(changed),
        "training_loss":loss, "dataset_rows":len(dataset), "base_model":model_id,
        "epochs":epochs, "learning_rate":lr, "max_length":max_length}, indent=2, allow_nan=False), encoding="utf-8")
    return str(output)
