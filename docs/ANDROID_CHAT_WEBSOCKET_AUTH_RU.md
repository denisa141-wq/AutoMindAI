# Android — авторизованный WebSocket чата

## Реализовано в клиенте

- Подключение разрешено только к `wss://`; URI с user-info, fragment и некорректным host отклоняется до сетевого запроса.
- Перед WebSocket upgrade передаётся `Authorization: Bearer <token>` и `X-AutoMindAI-Protocol: 1`. Токен не помещается в URL, логи или текст ошибок.
- Токен хранится отдельно от ключей AI, Speech Gateway, Memory Gateway и avatar relay — шифрование AES-GCM ключом Android Keystore с отдельным alias.
- При временной сетевой ошибке выполняется не более пяти повторов с задержками 1, 2, 4, 8 и 16 секунд. Ручное отключение инвалидирует поколение соединения и отменяет запланированный retry; запоздавшие callbacks старого сокета игнорируются.
- HTTP 401/403 являются окончательным отказом авторизации: повторные подключения с тем же токеном не выполняются. Пользователь должен проверить или обновить токен и подключиться вручную.
- Сохраняются ограничения на размер текстового сообщения, входящего кадра и очереди исходящих PCM данных.

## Серверный контракт и ограничение

Этот клиентский этап не добавляет production identity-provider adapter и не создаёт серверный chat WebSocket endpoint. Существующий `tools/android_audio_gateway.py` — отдельный authenticated audio endpoint `/v1/android/audio`, а `tools/device_gateway.py` обслуживает федерацию устройств; ни один из них нельзя автоматически считать backend для произвольных `chat.message` кадров.

До включения подключения в production серверный chat gateway должен:

1. Проверять bearer token через реальный identity provider до `websocket.accept()`.
2. Возвращать HTTP 401/403 при невалидном или отозванном токене.
3. Проверять разрешённую схему `chat.message` и ограничивать входящие/исходящие сообщения.
4. Привязывать conversation/account к проверенной серверной identity, не доверяя `account_id` или `conversation_id` из клиентского payload.
5. Проверять expiry/revocation для долгоживущих сессий и закрывать соединение при отзыве доступа.

Не использовать тестовый или захардкоженный токен в production. Не подключать клиент к audio/device endpoint с несовместимым протоколом. Поэтому реализация Android auth/reconnect готова к проверке, но end-to-end WebSocket chat остаётся заблокированным до подтверждения серверного endpoint и выдачи токена.

## Проверки

Добавлены unit tests для формата bearer token, backoff границ и отказа от retry на 401/403. Полный Gradle test/build и Android runtime должны быть подтверждены GitHub Actions; физический Android device test остаётся отдельной проверкой.
