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
    assert "chatGatewayBaseUrl = gateway" in main
    assert "chatGatewayToken = if (gatewayTokenInput.isNotBlank())" in main
    assert '"Chat Gateway"' in client
    assert "validateGatewayBaseUrl" in client
    assert "instanceFollowRedirects = false" in client
    assert "fun validateGatewayBaseUrl" in policy
    assert "chat_gateway_url_label" in strings
    assert "chat_gateway_token_label" in strings
