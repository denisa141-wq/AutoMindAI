from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def test_android_chat_history_uses_encrypted_keystore_storage():
    settings = (
        ROOT / "android/app/src/main/java/com/automindai/ai/EncryptedAiSettings.kt"
    ).read_text(encoding="utf-8")
    main = (
        ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt"
    ).read_text(encoding="utf-8")
    codec = (
        ROOT / "android/app/src/main/java/com/automindai/ai/ConversationHistoryCodec.kt"
    ).read_text(encoding="utf-8")

    assert 'com.automindai.chat.history.aes.v1' in settings
    assert "saveEncryptedSecret(" in settings
    assert "readEncryptedSecret(" in settings
    assert "ConversationHistoryCodec.encode(turns)" in settings
    assert "ConversationHistoryCodec.decode(serialized)" in settings
    assert "conversationHistory += settings.readConversationHistory()" in main
    assert "settings.saveConversationHistory(conversationHistory)" in main
    assert "settings.clearConversationHistory()" in main
    assert "R.string.chat_clear_history_button" in main
    assert "R.string.chat_history_cleared" in main
    assert "R.string.chat_history_clear_failed" in main
    assert "MAX_HISTORY_TURNS" in codec
    assert "MAX_SERIALIZED_CHARS" in codec
