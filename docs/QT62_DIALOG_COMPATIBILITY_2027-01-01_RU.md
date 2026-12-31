# Qt 6.2 — исправление диалогов Desktop UI

Дата: 1 января 2027 года.
База исправления: 9dc41a7971c8d8d19dc0f8167d8c74f956573a7a.
Рабочая ветка: sandbox/qml-qt62-dialog-compat-main-20270101.

## Первопричина

Проект заявляет минимальную версию Qt 6.2, но Main.qml использовал
FolderDialog и MessageDialog из QtQuick.Dialogs, доступные только с Qt 6.3.
На Qt 6.2.4 QML runtime не мог создать эти типы; приложение завершало загрузку
корневого QML-компонента.

В ходе проверки обнаружен ещё один реальный Qt-version gate: свойство
AnimatedImage.loops появилось только в Qt 6.12. Его присваивание вызывало
Cannot assign to non-existent property "loops" на Qt 6.2. GIF-анимации
зацикливаются по умолчанию, поэтому свойства убраны только у AnimatedImage.
AnimatedSprite.loops сохранён.

## Исправление

- Три выбора папки перенесены в FolderDialogAdapter на базе Qt Widgets
  QFileDialog::getExistingDirectoryUrl. Adapter экспортирует в QML
  open(), title, selectedFolder, accepted, rejected и selectedFolderChanged.
  Выбранные локальные URL передаются исходным BackupController и
  ArtifactRegistryController; отмена или нелокальный URL не изменяют настройки.
- MessageDialog заменён стандартным QtQuick.Controls.Dialog с
  standardButtons: DialogButtonBox.Yes | DialogButtonBox.No.
  Исходная логика подтверждения восстановления и snapshot ID сохранена.
- Убран Qt 6.12-only AnimatedImage.loops; AnimatedSprite не менялся.
- Добавлен Qt C++/QML regression target и Python compatibility contract.

## Проверки

- Qt 6.2.4: automindai_gui собран.
- folder_dialog_adapter_qt_test: 1/1 passed. Проверены выбор локальной папки,
  повторный выбор, отмена, отклонение нелокального URL и вызов adapter через QML.
- Python compatibility contract вместе с соседними Qt contract tests: 5 passed.
- Offscreen startup smoke: приложение загружается и остаётся запущенным 10 секунд.
  Предупреждение Dialog implicitWidth после задания явной ширины исчезло.
- QML resource cache и компиляция Main.qml прошли.
- qmllint в установленном Ubuntu Qt 6.2.4 не проходит из-за неполных
  plugins.qmltypes (не описаны Dialog.standardButtons, DialogButtonBox enum,
  QUrl.toLocalFile) и многочисленных существующих Unqualified access warnings
  в Main.qml; в выводе нет QML compile error. Отдельно проверено, что QML
  runtime создаёт Controls Dialog с Yes/No buttons и GUI загружается.


## Дополнение: QML theme и speaking avatar asset

Повторный offscreen smoke текущей общей версии выявил два независимых дефекта,
которые ранее были ошибочно оставлены как предупреждения:

- AutoMindTheme.qml содержал pragma Singleton, но CMake не выставлял
  QT_QML_SINGLETON_TYPE TRUE для исходного QML файла. В итоге сгенерированный
  qmldir объявлял theme обычным типом, а обращения к свойствам темы возвращали
  undefined. Регистрация singleton добавлена; сгенерированный qmldir теперь
  содержит singleton AutoMindTheme 1.0 AutoMindTheme.qml.
- assets/assistant_portrait_speaking.jpg был повреждённым усечённым JPEG:
  декодер сообщал об отсутствующей quantization table, а частичное восстановление
  давало чёрные кадры. Спрайт пересобран из штатного assistant_portrait.jpg
  в четыре корректных кадра 80×73. Проверка Qt QImage подтверждает декодирование
  полного изображения 320×73 и отличие кадров друг от друга.

Добавлены avatar_asset_qt_test (реальный Qt image decoder) и Python contract
для singleton/resource-конфигурации. Qt 6.2.4 fresh build и offscreen startup
после исправления проходят; при smoke больше нет undefined от AutoMindTheme,
ошибок JPEG decoder и прежних ошибок загрузки QML. Осталось штатное сообщение
о необязательном hardware sensor worker, который не установлен в этом окружении.
