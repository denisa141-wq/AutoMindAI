from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def test_android_chat_gateway_uses_separate_keystore_token():
    settings = (
        ROOT / "android/app/src/main/java/com/automindai/ai/EncryptedAiSettings.kt"
    ).read_text(encoding="utf-8")
    main = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    client = (
        ROOT / "android/app/src/main/java/com/automindai/ai/FailoverChatClient.kt"
    ).read_text(encoding="utf-8")
    policy = (
        ROOT / "android/app/src/main/java/com/automindai/ai/OpenAiChatEndpointPolicy.kt"
    ).read_text(encoding="utf-8")
    strings = (ROOT / "android/app/src/main/res/values/strings.xml").read_text(
        encoding="utf-8"
    )

    assert 'com.automindai.chat.gateway.aes.v1' in settings
    assert "saveChatGatewayToken" in settings
    assert "readChatGatewayToken" in settings
    assert "saveEncryptedSecret(CHAT_GATEWAY_TOKEN_CIPHERTEXT" in settings
    assert "chatGatewayUrl = field(" in main
    assert "chatGatewayToken.inputType" in main
    assert "settings.saveChatGatewayUrl(gatewayEndpoint)" in main
    assert "settings.saveChatGatewayToken(gatewaySecret)" in main
    # Gateway credentials remain separately stored, but the primary chat is now
    # strictly on-device and must not silently fall back to a network client.
    send_start = main.index("private fun sendToAi(")
    send_end = main.index("private fun buildMemoryContext(", send_start)
    send_method = main[send_start:send_end]
    assert "embeddedModelManager.generateOrNull(prompt)" in send_method
    assert "FailoverChatClient(" not in send_method
    assert "chatGatewayBaseUrl = gateway" not in send_method
    assert "chatGatewayToken = if (gatewayTokenInput.isNotBlank())" not in send_method
    assert '"Chat Gateway"' in client
    assert "validateGatewayBaseUrl" in client
    assert "instanceFollowRedirects = false" in client
    assert "fun validateGatewayBaseUrl" in policy
    assert "chat_gateway_url_label" in strings
    assert "chat_gateway_token_label" in strings
