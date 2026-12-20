"""Lazy Qwen loader; optional ML dependencies are imported only for actual training."""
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
        from transformers import AutoModelForCausalLM, AutoTokenizer, BitsAndBytesConfig
        if self.use_qlora and not torch.cuda.is_available():
            raise RuntimeError("QLoRA requires CUDA; use_qlora=false for CPU training")
        kwargs = {"trust_remote_code": False, "low_cpu_mem_usage": True}
        if self.use_qlora:
            from importlib.util import find_spec
            if find_spec("bitsandbytes") is None: raise RuntimeError("bitsandbytes is required for QLoRA")
            dtype = torch.bfloat16 if torch.cuda.is_bf16_supported() else torch.float16
            kwargs["device_map"] = "auto"
            kwargs["quantization_config"] = BitsAndBytesConfig(
                load_in_4bit=True, bnb_4bit_quant_type="nf4",
                bnb_4bit_compute_dtype=dtype, bnb_4bit_use_double_quant=True)
        else:
            kwargs["torch_dtype"] = torch.bfloat16 if torch.cuda.is_available() and torch.cuda.is_bf16_supported() else torch.float32
            if torch.cuda.is_available(): kwargs["device_map"] = "auto"
        model = AutoModelForCausalLM.from_pretrained(self.model_id, **kwargs)
        if self.use_qlora:
            model.config.use_cache = False
        tokenizer = AutoTokenizer.from_pretrained(self.model_id, use_fast=True, trust_remote_code=False)
        if tokenizer.pad_token_id is None: tokenizer.pad_token = tokenizer.eos_token
        model.config.pad_token_id = tokenizer.pad_token_id
        return model, tokenizer

    def apply_lora(self, model):
        from peft import LoraConfig, TaskType, get_peft_model, prepare_model_for_kbit_training
        if self.use_qlora: model = prepare_model_for_kbit_training(model)
        config = LoraConfig(r=self.lora_r, lora_alpha=self.lora_r * 2, lora_dropout=0.05,
            bias="none", task_type=TaskType.CAUSAL_LM,
            target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"])
        return get_peft_model(model, config)
