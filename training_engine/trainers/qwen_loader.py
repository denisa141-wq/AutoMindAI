"""Lazy Qwen loader; optional ML dependencies are imported only for actual training."""
import json
from pathlib import Path


def _checkpoint_stores_embeddings_separately(model_id: str) -> bool:
    """Detect local checkpoints that contain both tied tensors explicitly."""
    root = Path(model_id).expanduser()
    if not root.is_dir():
        return False
    index_path = root / "model.safetensors.index.json"
    if index_path.is_file() and not index_path.is_symlink():
        try:
            index = json.loads(index_path.read_text(encoding="utf-8"))
            weight_map = index.get("weight_map", {}) if isinstance(index, dict) else {}
            return "model.embed_tokens.weight" in weight_map and "lm_head.weight" in weight_map
        except (OSError, UnicodeDecodeError, json.JSONDecodeError):
            return False
    checkpoint = root / "model.safetensors"
    if not checkpoint.is_file() or checkpoint.is_symlink():
        return False
    try:
        from safetensors import safe_open
        with safe_open(str(checkpoint), framework="pt", device="cpu") as handle:
            keys = set(handle.keys())
        return "model.embed_tokens.weight" in keys and "lm_head.weight" in keys
    except (OSError, RuntimeError, ValueError):
        return False


class QwenLoader:
    def __init__(self, model_id, use_qlora=False, lora_r=16):
        if not isinstance(model_id, str) or not model_id.strip():
            raise ValueError("model_id must be a non-empty model identifier or local path")
        if type(use_qlora) is not bool:
            raise ValueError("use_qlora must be a boolean")
        if type(lora_r) is not int or not 1 <= lora_r <= 256:
            raise ValueError("lora_r must be an integer between 1 and 256")
        self.model_id = model_id.strip(); self.use_qlora = use_qlora; self.lora_r = lora_r

    def load(self):
        import torch
        from transformers import AutoConfig, AutoModelForCausalLM, AutoTokenizer, BitsAndBytesConfig
        if self.use_qlora and not torch.cuda.is_available():
            raise RuntimeError("QLoRA requires CUDA; use_qlora=false for CPU training")
        config = AutoConfig.from_pretrained(self.model_id, trust_remote_code=False)
        if getattr(config, "tie_word_embeddings", False) and _checkpoint_stores_embeddings_separately(self.model_id):
            # Keep separately stored embedding and output tensors intact before
            # Transformers loads the checkpoint (avoids tying them on load).
            config.tie_word_embeddings = False
        kwargs = {"trust_remote_code": False, "low_cpu_mem_usage": True, "config": config}
        if self.use_qlora:
            from importlib.util import find_spec
            if find_spec("bitsandbytes") is None: raise RuntimeError("bitsandbytes is required for QLoRA")
            dtype = torch.bfloat16 if torch.cuda.is_bf16_supported() else torch.float16
            kwargs["device_map"] = "auto"
            kwargs["quantization_config"] = BitsAndBytesConfig(
                load_in_4bit=True, bnb_4bit_quant_type="nf4",
                bnb_4bit_compute_dtype=dtype, bnb_4bit_use_double_quant=True)
        else:
            kwargs["dtype"] = torch.bfloat16 if torch.cuda.is_available() and torch.cuda.is_bf16_supported() else torch.float32
            if torch.cuda.is_available(): kwargs["device_map"] = "auto"
        model = AutoModelForCausalLM.from_pretrained(self.model_id, **kwargs)
        # Some Qwen3 checkpoints store both embedding and lm_head tensors even
        # when the config says they are tied. Transformers deliberately keeps
        # both tensors in that case; persist the actual untied state in config.
        if getattr(model.config, "tie_word_embeddings", False):
            input_embeddings = model.get_input_embeddings()
            output_embeddings = model.get_output_embeddings()
            if (input_embeddings is not None and output_embeddings is not None and
                    input_embeddings.weight.data_ptr() != output_embeddings.weight.data_ptr()):
                model.config.tie_word_embeddings = False
        if self.use_qlora:
            model.config.use_cache = False
        tokenizer = AutoTokenizer.from_pretrained(self.model_id, use_fast=True, trust_remote_code=False)
        if tokenizer.pad_token_id is None:
            tokenizer.pad_token = tokenizer.eos_token
        for token_name in ("bos_token_id", "eos_token_id", "pad_token_id"):
            token_id = getattr(tokenizer, token_name, None)
            setattr(model.config, token_name, token_id)
            generation_config = getattr(model, "generation_config", None)
            if generation_config is not None:
                setattr(generation_config, token_name, token_id)
        return model, tokenizer

    def apply_lora(self, model):
        from peft import LoraConfig, TaskType, get_peft_model, prepare_model_for_kbit_training
        if self.use_qlora: model = prepare_model_for_kbit_training(model)
        config = LoraConfig(r=self.lora_r, lora_alpha=self.lora_r * 2, lora_dropout=0.05,
            bias="none", task_type=TaskType.CAUSAL_LM,
            target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"])
        return get_peft_model(model, config)
