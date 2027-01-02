from training_engine.eval.evaluator import prepare_supervised_tokens


class FakeTokenizer:
    chat_template = "fake-template"
    eos_token = "</s>"

    def apply_chat_template(self, messages, tokenize, add_generation_prompt, **kwargs):
        assert tokenize is True
        if len(messages) == 2 and add_generation_prompt:
            return [1, 2, 3]
        return [1, 2, 3, 10, 11]


def test_holdout_loss_masks_system_and_user_tokens():
    prepared = prepare_supervised_tokens(FakeTokenizer(), {
        "instruction": "system", "input": "question", "output": "answer",
    })
    assert prepared["input_ids"] == [1, 2, 3, 10, 11]
    assert prepared["labels"] == [-100, -100, -100, 10, 11]


def test_holdout_rejects_empty_response():
    import pytest
    with pytest.raises(ValueError, match="must not be empty"):
        prepare_supervised_tokens(FakeTokenizer(), {
            "instruction": "", "input": "question", "output": " ",
        })


def test_holdout_rejects_prompt_prefix_mismatch():
    import pytest

    class BadTokenizer(FakeTokenizer):
        def apply_chat_template(self, messages, tokenize, add_generation_prompt, **kwargs):
            return [9, 8] if len(messages) == 2 else [1, 2, 3, 4]

    with pytest.raises(ValueError, match="not a prefix"):
        prepare_supervised_tokens(BadTokenizer(), {
            "instruction": "", "input": "question", "output": "answer",
        })


class PlainTokenizer:
    eos_token_id = 99
    def __call__(self, text, add_special_tokens=True):
        tokens = text.split()
        values = [1] if add_special_tokens else []
        values.extend(range(10, 10 + len(tokens)))
        return {"input_ids": values}


def test_dpo_holdout_tokens_keep_prompt_completion_boundary_and_eos():
    from training_engine.eval.evaluator import prepare_preference_tokens
    prepared = prepare_preference_tokens(PlainTokenizer(), {
        "prompt": "question", "chosen": "good answer", "rejected": "bad answer"
    })
    assert prepared["prompt_ids"] == [1, 10]
    assert prepared["chosen_ids"][-1] == 99
    assert prepared["rejected_ids"][-1] == 99
    assert len(prepared["chosen_ids"]) > 1


def test_dpo_holdout_rejects_missing_or_identical_preferences():
    import pytest
    from training_engine.eval.evaluator import prepare_preference_tokens
    with pytest.raises(ValueError, match="non-empty"):
        prepare_preference_tokens(PlainTokenizer(), {
            "prompt": "question", "chosen": "", "rejected": "bad"
        })
    with pytest.raises(ValueError, match="must differ"):
        prepare_preference_tokens(PlainTokenizer(), {
            "prompt": "question", "chosen": "same", "rejected": "same"
        })


def test_dpo_holdout_supports_prompts_longer_than_512_tokens():
    from training_engine.eval.evaluator import prepare_preference_tokens
    from training_engine.trainers.dpo_trainer import DPO_MAX_LENGTH

    prompt = " ".join(["context"] * 600)
    prepared = prepare_preference_tokens(PlainTokenizer(), {
        "prompt": prompt, "chosen": "good answer", "rejected": "bad answer",
    })

    assert DPO_MAX_LENGTH == 1024
    assert len(prepared["prompt_ids"]) > 512
    assert len(prepared["prompt_ids"]) + len(prepared["chosen_ids"]) <= DPO_MAX_LENGTH
    assert len(prepared["prompt_ids"]) + len(prepared["rejected_ids"]) <= DPO_MAX_LENGTH

def test_dpo_holdout_rejects_prompt_that_leaves_no_completion_budget():
    import pytest
    from training_engine.eval.evaluator import prepare_preference_tokens
    from training_engine.trainers.dpo_trainer import DPO_MAX_LENGTH

    prompt = " ".join(["context"] * DPO_MAX_LENGTH)
    with pytest.raises(ValueError, match="leaves no room for a completion"):
        prepare_preference_tokens(PlainTokenizer(), {
            "prompt": prompt, "chosen": "good answer", "rejected": "bad answer",
        })
