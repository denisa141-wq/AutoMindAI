from training_engine.eval.evaluator import prepare_supervised_tokens


class FakeTokenizer:
    chat_template = "fake-template"
    eos_token = "</s>"

    def apply_chat_template(self, messages, tokenize, add_generation_prompt):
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
        def apply_chat_template(self, messages, tokenize, add_generation_prompt):
            return [9, 8] if len(messages) == 2 else [1, 2, 3, 4]

    with pytest.raises(ValueError, match="not a prefix"):
        prepare_supervised_tokens(BadTokenizer(), {
            "instruction": "", "input": "question", "output": "answer",
        })
