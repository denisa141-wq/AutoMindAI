"""Independent holdout loss evaluation for baseline and candidate adapters."""

def evaluate(base_model_id: str, adapter_path: str | None, eval_texts: list[str], max_length: int = 512) -> float:
    import torch
    from transformers import AutoModelForCausalLM, AutoTokenizer
    from peft import PeftModel
    if not eval_texts or len(eval_texts) > 10000:
        raise ValueError("holdout set must contain 1..10000 samples")
    if not 16 <= max_length <= 32768:
        raise ValueError("max_length must be between 16 and 32768")
    tokenizer = AutoTokenizer.from_pretrained(base_model_id, use_fast=True, trust_remote_code=False)
    dtype = torch.bfloat16 if torch.cuda.is_available() and torch.cuda.is_bf16_supported() else torch.float32
    model = AutoModelForCausalLM.from_pretrained(base_model_id, torch_dtype=dtype,
        device_map="auto", trust_remote_code=False)
    if adapter_path:
        model = PeftModel.from_pretrained(model, adapter_path)
    model.eval(); losses = []
    try:
        with torch.inference_mode():
            for text in eval_texts:
                if not isinstance(text, str) or not text.strip():
                    raise ValueError("holdout samples must be non-empty strings")
                batch = tokenizer(text, return_tensors="pt", truncation=True, max_length=max_length).to(model.device)
                if batch["input_ids"].shape[1] < 2:
                    continue
                output = model(**batch, labels=batch["input_ids"])
                loss = float(output.loss.detach().cpu())
                if not torch.isfinite(torch.tensor(loss)):
                    raise RuntimeError("holdout evaluation produced a non-finite loss")
                losses.append(loss)
    finally:
        del model
        if torch.cuda.is_available(): torch.cuda.empty_cache()
    if not losses: raise ValueError("holdout set contains no usable samples")
    return sum(losses) / len(losses)
