# AutoMindAI Avatar Importer Sandbox

Изолированный приёмочный модуль. Не перезаписывает существующий скелет, мышцы, анатомию или Unreal/Qt runtime.

- contracts/: отдельный контракт из 18 morph-каналов, включая независимые cheekPuffLeft и cheekPuffRight.
- tools/avatar_importer.py: анализ GLB/glTF 2.0, morph targets, костей, skin, анимаций, SHA-256 и внешних ресурсов.
- tests/: регрессионные тесты парсера и маппинга.
- sources/: реестр источников и лицензий.
- fetch_sources.ps1: загрузка Ara 3D Gen и MakeHuman на Windows при доступном интернете.

Запуск:
```powershell
py -m pytest tests -q
py tools/avatar_importer.py assets/incoming/character.glb --report logs/character_report.json --copy-to assets/imported
```

Ara 3D Gen требует Git и Node.js 20+. upstream npm run setup-assets скачивает CC0 MakeHuman dataset. MakeHuman source code и graphical assets имеют разные лицензии. Некоторые Ara animation clips происходят из CMU Motion Capture Database и имеют запрет на прямую перепродажу. Проверять LICENSE/ASSETS_LICENSE каждого источника.

Модель считается пригодной только для дальнейшей проверки, а не автоматически production-ready. Нужны визуальный осмотр деформаций, skin weights, rest pose, масштаба/осей и тест в Unreal Engine. Отсутствующие morph-каналы остаются unmapped; shape keys автоматически не подменяются.