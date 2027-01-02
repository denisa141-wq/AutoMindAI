"""Response-only holdout evaluation for baseline and candidate adapters."""

from training_engine.trainers.dpo_trainer import DPO_MAX_LENGTH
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
            messages[:-1], tokenize=True, return_dict=False, add_generation_prompt=True
        )
        full_ids = tokenizer.apply_chat_template(
            messages, tokenize=True, return_dict=False, add_generation_prompt=False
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
    from peft import PeftModel
    from training_engine.trainers.qwen_loader import QwenLoader
    if not eval_rows or len(eval_rows) > 10000:
        raise ValueError("holdout set must contain 1..10000 samples")
    if not 16 <= max_length <= 32768:
        raise ValueError("max_length must be between 16 and 32768")
    model, tokenizer = QwenLoader(base_model_id, use_qlora=False).load()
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

def prepare_preference_tokens(tokenizer, row: dict, max_length: int = DPO_MAX_LENGTH) -> dict:
    """Tokenize a DPO prompt and both responses using the trainer's boundary rule."""
    if not isinstance(row, dict):
        raise ValueError("holdout rows must be DPO objects")
    if any(not isinstance(row.get(key), str) or not row[key].strip()
           for key in ("prompt", "chosen", "rejected")):
        raise ValueError("DPO holdout rows require non-empty prompt/chosen/rejected strings")
    if row["chosen"].strip() == row["rejected"].strip():
        raise ValueError("DPO holdout chosen and rejected responses must differ")
    if type(max_length) is not int or not 16 <= max_length <= 32768:
        raise ValueError("max_length must be an integer between 16 and 32768")

    prompt_text = row["prompt"] if row["prompt"][-1].isspace() else row["prompt"] + "\n"
    prompt_ids = list(tokenizer(prompt_text, add_special_tokens=True)["input_ids"])
    if not prompt_ids:
        raise ValueError("DPO holdout prompt tokenized to an empty sequence")

    def completion_ids(text: str) -> list[int]:
        full = list(tokenizer(prompt_text + text, add_special_tokens=True)["input_ids"])
        if full[:len(prompt_ids)] != prompt_ids:
            raise ValueError("DPO prompt tokens are not a prefix of prompt plus response")
        ids = full[len(prompt_ids):max_length]
        if not ids:
            raise ValueError("DPO holdout response has no tokens after prompt truncation")
        eos = getattr(tokenizer, "eos_token_id", None)
        if eos is not None and ids[-1] != eos and len(prompt_ids) + len(ids) < max_length:
            ids.append(eos)
        return ids

    prompt = prompt_ids[:max_length - 1]
    chosen = completion_ids(row["chosen"])
    rejected = completion_ids(row["rejected"])
    return {"prompt_ids": prompt, "chosen_ids": chosen, "rejected_ids": rejected}


def evaluate_preferences(base_model_id: str, adapter_path: str | None, eval_rows: list[dict],
                         beta: float = 0.1, max_length: int = DPO_MAX_LENGTH) -> dict:
    """Measure DPO pairwise preference loss/accuracy on an independent holdout set."""
    import math
    import torch
    import torch.nn.functional as F
    from peft import PeftModel
    from training_engine.trainers.qwen_loader import QwenLoader

    if not eval_rows or len(eval_rows) > 10000:
        raise ValueError("DPO holdout set must contain 1..10000 preference pairs")
    if isinstance(beta, bool) or not isinstance(beta, (int, float)) or not math.isfinite(float(beta)) or not 0 < beta <= 2:
        raise ValueError("DPO beta must be finite and between 0 and 2")
    if type(max_length) is not int or not 16 <= max_length <= 32768:
        raise ValueError("max_length must be an integer between 16 and 32768")

    loader = QwenLoader(base_model_id, use_qlora=False)
    model, tokenizer = loader.load()
    if adapter_path:
        model = PeftModel.from_pretrained(model, adapter_path, is_trainable=False)
    model.eval()
    device = model.get_input_embeddings().weight.device
    margins, losses, accuracies = [], [], []

    def log_probability(prompt_ids: list[int], completion: list[int]) -> float:
        input_ids = torch.tensor([prompt_ids + completion], dtype=torch.long, device=device)
        attention_mask = torch.ones_like(input_ids)
        with torch.inference_mode():
            logits = model(input_ids=input_ids, attention_mask=attention_mask).logits
            # The token at position n is predicted by the logits at n-1.
            start = len(prompt_ids) - 1
            end = start + len(completion)
            targets = input_ids[0, len(prompt_ids):len(prompt_ids) + len(completion)]
            log_probs = F.log_softmax(logits[0, start:end].float(), dim=-1)
            selected = log_probs.gather(1, targets.unsqueeze(1)).squeeze(1)
            value = float(selected.sum().detach().cpu())
        if not math.isfinite(value):
            raise RuntimeError("DPO holdout evaluation produced a non-finite log probability")
        return value

    try:
        with torch.inference_mode():
            for row in eval_rows:
                prepared = prepare_preference_tokens(tokenizer, row, max_length)
                chosen_score = log_probability(prepared["prompt_ids"], prepared["chosen_ids"])
                rejected_score = log_probability(prepared["prompt_ids"], prepared["rejected_ids"])
                margin = chosen_score - rejected_score
                margins.append(margin)
                losses.append(float(F.softplus(torch.tensor(-float(beta) * margin)).item()))
                accuracies.append(1.0 if margin > 0 else 0.0)
    finally:
        del model
        if torch.cuda.is_available():
            torch.cuda.empty_cache()

    result = {
        "loss": sum(losses) / len(losses),
        "accuracy": sum(accuracies) / len(accuracies),
        "margin": sum(margins) / len(margins),
        "pairs": len(eval_rows),
        "beta": float(beta),
    }
    if not all(math.isfinite(value) for value in result.values() if isinstance(value, float)):
        raise RuntimeError("DPO holdout metrics contain non-finite values")
    return result
