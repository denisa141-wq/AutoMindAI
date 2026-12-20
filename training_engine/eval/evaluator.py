"""Response-only holdout evaluation for baseline and candidate adapters."""
def prepare_supervised_tokens(tokenizer, row: dict, max_length: int = 512) -> dict:
    """Tokenize one SFT example and mask instruction/user tokens from the loss."""
    if not isinstance(row, dict):
        raise ValueError("holdout rows must be SFT objects")
    required = ("instruction", "input", "output")
    if any(not isinstance(row.get(key), str) for key in required):
        raise ValueError("holdout rows require string instruction/input/output fields")
    if not row["output"].strip():
        raise ValueError("holdout response must not be empty")
    if not 16 <= max_length <= 32768:
        raise ValueError("max_length must be between 16 and 32768")
    messages = [
        {"role": "system", "content": row["instruction"]},
        {"role": "user", "content": row["input"]},
        {"role": "assistant", "content": row["output"]},
    ]
    if getattr(tokenizer, "chat_template", None):
        prompt_ids = tokenizer.apply_chat_template(
            messages[:-1], tokenize=True, add_generation_prompt=True
        )
        full_ids = tokenizer.apply_chat_template(
            messages, tokenize=True, add_generation_prompt=False
        )
    else:
        prompt = (
            f"### Instruction:\n{row['instruction']}\n"
            f"### Input:\n{row['input']}\n### Response:\n"
        )
        full = prompt + row["output"] + (tokenizer.eos_token or "")
        prompt_ids = tokenizer(
            prompt, add_special_tokens=True, truncation=True, max_length=max_length
        )["input_ids"]
        full_ids = tokenizer(
            full, add_special_tokens=True, truncation=True, max_length=max_length
        )["input_ids"]
    full_ids = list(full_ids[:max_length])
    prompt_ids = list(prompt_ids)
    if full_ids[:len(prompt_ids)] != prompt_ids[:len(full_ids)]:
        raise ValueError("prompt tokens are not a prefix of full sequence")
    prompt_length = min(len(prompt_ids), len(full_ids))
    labels = [-100] * prompt_length + full_ids[prompt_length:]
    if not any(token != -100 for token in labels):
        raise ValueError("holdout sample has no supervised response tokens")
    return {"input_ids": full_ids, "labels": labels}


def evaluate(base_model_id: str, adapter_path: str | None, eval_rows: list[dict],
             max_length: int = 512) -> float:
    """Return mean response-token loss; prompt tokens never contribute to the metric."""
    import torch
    from transformers import AutoModelForCausalLM, AutoTokenizer
    from peft import PeftModel
    if not eval_rows or len(eval_rows) > 10000:
        raise ValueError("holdout set must contain 1..10000 samples")
    if not 16 <= max_length <= 32768:
        raise ValueError("max_length must be between 16 and 32768")
    tokenizer = AutoTokenizer.from_pretrained(
        base_model_id, use_fast=True, trust_remote_code=False
    )
    dtype = (
        torch.bfloat16
        if torch.cuda.is_available() and torch.cuda.is_bf16_supported()
        else torch.float32
    )
    model = AutoModelForCausalLM.from_pretrained(
        base_model_id, torch_dtype=dtype, device_map="auto", trust_remote_code=False
    )
    if adapter_path:
        model = PeftModel.from_pretrained(model, adapter_path)
    model.eval()
    losses = []
    try:
        input_device = model.get_input_embeddings().weight.device
        with torch.inference_mode():
            for row in eval_rows:
                prepared = prepare_supervised_tokens(tokenizer, row, max_length)
                input_ids = torch.tensor(
                    [prepared["input_ids"]], dtype=torch.long, device=input_device
                )
                labels = torch.tensor(
                    [prepared["labels"]], dtype=torch.long, device=input_device
                )
                attention_mask = torch.ones_like(input_ids)
                output = model(
                    input_ids=input_ids, attention_mask=attention_mask, labels=labels
                )
                loss = float(output.loss.detach().cpu())
                if not torch.isfinite(torch.tensor(loss)):
                    raise RuntimeError("holdout evaluation produced a non-finite loss")
                losses.append(loss)
    finally:
        del model
        if torch.cuda.is_available():
            torch.cuda.empty_cache()
    if not losses:
        raise ValueError("holdout set contains no usable supervised responses")
    return sum(losses) / len(losses)
